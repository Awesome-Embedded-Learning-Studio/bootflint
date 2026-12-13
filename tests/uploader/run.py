"""Run the user-facing CLI against QEMU with real PTYs and lost acknowledgements."""

from contextlib import contextmanager
import os
from pathlib import Path
import pty
import re
import select
import subprocess
import sys
import tempfile
import tty


CLI = [sys.executable, '-m', 'tools.bootflint', '--port']
BANNER = b'hello bootflint\r\n\0'
GREETING = b'From APP: hello world!\r\n'
VERSION_TWO = b'From APP V2: hello again!\r\n'


def read_exact(fd, size):
    data = bytearray()
    while len(data) < size:
        if not select.select([fd], [], [], 4)[0]:
            raise TimeoutError(f'UART stalled after {data!r}')
        chunk = os.read(fd, size - len(data))
        if not chunk:
            raise EOFError('UART closed')
        data.extend(chunk)
    return bytes(data)


def expect(fd, expected):
    output = read_exact(fd, len(expected))
    if output != expected:
        raise AssertionError(f'UART {output!r}, expected {expected!r}')


def frame(fd):
    if read_exact(fd, 1) != b'~':
        raise AssertionError('missing frame delimiter')
    result = bytearray(b'~')
    while len(result) <= 542:
        result.extend(read_exact(fd, 1))
        if result[-1] == 0x7e:
            return bytes(result)
    raise AssertionError('oversize frame')


@contextmanager
def qemu(boot, machine):
    command = ['qemu-system-arm', *machine, '-display', 'none', '-monitor', 'stdio',
               '-serial', 'pty', '-kernel', boot]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as proc:
        def reset():
            proc.stdin.write(b'system_reset\n')
            proc.stdin.flush()

        try:
            output = b''
            while not (match := re.search(rb'char device redirected to (/dev/\S+) ', output)):
                if not select.select([proc.stdout], [], [], 4)[0]:
                    raise TimeoutError(f'QEMU did not announce a serial port: {output!r}')
                chunk = os.read(proc.stdout.fileno(), 1024)
                if not chunk:
                    raise RuntimeError(output)
                output += chunk
            yield match.group(1).decode(), reset
        finally:
            proc.terminate()


@contextmanager
def observe(path):
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
    try:
        tty.setraw(fd)
        yield fd
    finally:
        os.close(fd)


def invoke(port, *args, success=True):
    result = subprocess.run([*CLI, port, *args], capture_output=True, timeout=12, text=True)
    if (result.returncode == 0) != success or 'Traceback' in result.stderr:
        raise AssertionError(result)
    return result.stdout + result.stderr


def check_commands(port, fd, image, meta, directory):
    if 'max_chunk=256' not in invoke(port, 'info'):
        raise AssertionError('incorrect INFO reply')
    if 'invalid image' not in invoke(port, 'boot', success=False):
        raise AssertionError('empty slot did not reject BOOT')
    invoke(port, 'abort')
    result = invoke(port, 'upload', image, '--metadata', meta)
    if '100%' not in result or 'Verified and committed' not in result:
        raise AssertionError(result)
    # Neither mismatched metadata nor an oversized file may erase a committed image.
    bad = directory / 'bad.bin'
    bad.write_bytes(image.read_bytes() + b'!')
    if 'does not match' not in invoke(port, 'upload', bad, '--metadata', meta, success=False):
        raise AssertionError('mismatched manifest accepted')
    with bad.open('wb') as stream:
        stream.truncate(0x400000)
    if 'exceeds slot capacity' not in invoke(port, 'upload', bad, success=False):
        raise AssertionError('oversize upload accepted')
    invoke(port, 'boot')
    if read_exact(fd, len(GREETING)) != GREETING:
        raise AssertionError('committed application did not start')
    print('INFO, ABORT, preflight checks, upload and separate BOOT passed')


def check_retries(port, device, image, directory):
    # Wait for recovery and discard the text banner before attaching the binary relay.
    invoke(port, 'info')
    payload = directory / 'extended.bin'
    payload.write_bytes(image.read_bytes() + bytes(range(256)) * 17)
    master, slave = pty.openpty()
    try:
        tty.setraw(slave)
        command = [*CLI, os.ttyname(slave), '--timeout', '0.5', '--retries', '2',
                   'upload', payload, '--version', '42', '--boot']
        with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as client:
            try:
                dropped = set()
                while True:
                    request = frame(master)
                    opcode = request[2]
                    os.write(device, request)
                    reply = frame(device)
                    if opcode in (2, 3, 4) and opcode not in dropped:
                        dropped.add(opcode)
                        if opcode == 3:
                            # Flip the first WRITE status without updating the CRC. A client
                            # that skips CRC validation would report a storage failure.
                            os.write(master, reply[:7] + b'\x09' + reply[8:])
                        retry = frame(master)
                        if retry != request:
                            raise AssertionError('retry changed sequence or payload')
                        os.write(device, retry)
                        repeated = frame(device)
                        if repeated != reply:
                            raise AssertionError('device did not replay the same ACK')
                    os.write(master, reply)
                    if opcode == 5:
                        break
                stdout, stderr = client.communicate(timeout=5)
                if client.returncode or dropped != {2, 3, 4} or stderr.count(b'retry 1/2') != 3:
                    raise AssertionError((stdout, stderr))
                if b'BOOT acknowledged' not in stdout or read_exact(device, len(GREETING)) != GREETING:
                    raise AssertionError('application did not start after retry')
            finally:
                if client.poll() is None:
                    client.kill()
        print('Lost BEGIN/END, corrupt WRITE ACK, byte-identical retries and upload --boot passed')
        for command, attempts in [('info', 3), ('boot', 1)]:
            result = invoke(os.ttyname(slave), '--timeout', '0.1', '--retries', '2', command, success=False)
            if 'timeout' not in result:
                raise AssertionError(result)
            requests = [frame(master) for _ in range(attempts)]
            if len(set(requests)) != 1 or select.select([master], [], [], 0)[0]:
                raise AssertionError('incorrect timeout retry count')
        print('Retry limit and no BOOT replay on timeout passed')
    finally:
        os.close(master)
        os.close(slave)


def main():
    boot, image, meta, *machine = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temp:
        with qemu(boot, machine) as (port, _), observe(port) as fd:
            check_commands(port, fd, Path(image), meta, Path(temp))
        with qemu(boot, machine) as (port, _), observe(port) as fd:
            check_retries(port, fd, Path(image), Path(temp))


if __name__ == '__main__':
    main()
