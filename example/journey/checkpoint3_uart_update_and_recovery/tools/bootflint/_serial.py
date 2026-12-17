"""Deadline-based POSIX serial I/O, including QEMU pseudo-terminals."""

from contextlib import contextmanager
import fcntl
import os
import select
import termios
import time
import tty


def _wait(fd, deadline, *, writing=False):
    remaining = deadline - time.monotonic()
    if remaining <= 0:
        raise TimeoutError('serial deadline expired')
    readable, writable, _ = select.select([] if writing else [fd], [fd] if writing else [], [], remaining)
    if not readable and not writable:
        raise TimeoutError('serial deadline expired')


class _Port:
    def __init__(self, fd):
        self.fd = fd

    def write(self, data, deadline):
        while data:
            _wait(self.fd, deadline, writing=True)
            try:
                count = os.write(self.fd, data)
            except BlockingIOError:
                continue
            if not count:
                raise OSError('serial port disconnected')
            data = data[count:]

    def read_byte(self, deadline):
        # Do not consume application output following the BOOT acknowledgement.
        while True:
            _wait(self.fd, deadline)
            try:
                data = os.read(self.fd, 1)
            except BlockingIOError:
                continue
            if not data:
                raise OSError('serial port disconnected')
            return data[0]


@contextmanager
def open_port(path, baud, *, wait_reset=False):
    speed = getattr(termios, f'B{baud}', None)
    if speed is None or baud <= 0:
        raise ValueError(f'unsupported baud rate: {baud}')
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        if not os.isatty(fd):
            raise ValueError(f'{path} is not a serial terminal')
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        saved = termios.tcgetattr(fd)
        try:
            tty.setraw(fd, termios.TCSANOW)
            attrs = termios.tcgetattr(fd)
            attrs[2] &= ~(termios.CSTOPB | getattr(termios, 'CRTSCTS', 0))
            attrs[2] |= termios.CLOCAL | termios.CREAD
            attrs[4] = attrs[5] = speed
            termios.tcsetattr(fd, termios.TCSANOW, attrs)
            if wait_reset and os.path.realpath(path).startswith('/dev/pts/'):
                # QEMU can take one second to resume reading after its last PTY
                # client closes. Settle before prompting, not in the boot window.
                time.sleep(1.1)
            termios.tcflush(fd, termios.TCIFLUSH)
            yield _Port(fd)
        finally:
            termios.tcsetattr(fd, termios.TCSANOW, saved)
    finally:
        os.close(fd)
