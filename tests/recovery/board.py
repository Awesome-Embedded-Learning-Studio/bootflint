"""QEMU-only fault injection. GDB stops on a store, QMP verifies the resulting bytes."""

from contextlib import contextmanager
import os
from pathlib import Path
import select
import socket
import subprocess
import tempfile
import time

from tests.protocol.run import qmp
from tests.uploader.run import qemu


class Board:
    def __init__(self, port, monitor, directory, boot):
        self.port = port
        self._monitor = monitor
        self._dump = directory / 'memory.bin'
        self._debug = ['arm-none-eabi-gdb', '-nx', '-q', '-batch', boot,
                       '-ex', f'target remote {directory}/debug']

    def reset(self):
        qmp(self._monitor, 'system_reset')

    def memory(self, address, size):
        qmp(self._monitor, 'pmemsave', val=address, size=size, filename=str(self._dump))
        return self._dump.read_bytes()

    def check(self, address, expected):
        actual = self.memory(address, len(expected))
        if len(actual) != len(expected):
            raise AssertionError(f'Short memory dump at {address:#x}')
        if actual != expected:
            index = next(i for i, byte in enumerate(actual) if byte != expected[i])
            raise AssertionError(f'At {address + index:#x}: expected {expected[index]:02x}, '
                                 f'got {actual[index]:02x}')

    def flip_bit(self, address):
        value = self.memory(address, 1)[0] ^ 1
        command = self._debug + ['-ex', f'set {{unsigned char}}{address:#x}={value}', '-ex', 'detach']
        result = subprocess.run(command, capture_output=True, timeout=8)
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)
        self.check(address, bytes([value]))

    @contextmanager
    def reset_on_write(self, address):
        # Stop inside the normal RamFlash loop, before its UART acknowledgement.
        # The caller checks the exact old/new byte boundary after this reset.
        command = self._debug + [
            '-ex', f'watch -location *(unsigned char*){address:#x}',
            '-ex', r'echo WATCH_READY\n', '-ex', 'continue',
            '-ex', 'monitor system_reset', '-ex', 'detach',
        ]
        with subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT) as debugger:
            try:
                output = b''
                deadline = time.monotonic() + 6
                while b'WATCH_READY' not in output:
                    left = deadline - time.monotonic()
                    if left <= 0 or not select.select([debugger.stdout], [], [], left)[0]:
                        raise TimeoutError(f'GDB did not arm watchpoint: {output!r}')
                    chunk = os.read(debugger.stdout.fileno(), 4096)
                    if not chunk:
                        raise RuntimeError(output)
                    output += chunk
                yield
                output += debugger.communicate(timeout=8)[0]
                if debugger.returncode:
                    raise RuntimeError(output)
            finally:
                if debugger.poll() is None:
                    debugger.kill()


@contextmanager
def start(boot, machine):
    # Keep both control channels local and private to this test process.
    with tempfile.TemporaryDirectory() as temp:
        directory = Path(temp)
        args = [*machine, '-qmp', f'unix:{directory}/control,server=on,wait=off',
                '-chardev', f'socket,path={directory}/debug,server=on,wait=off,id=debug',
                '-gdb', 'chardev:debug']
        with qemu(boot, args) as (port, _), socket.socket(socket.AF_UNIX) as sock:
            sock.settimeout(5)
            sock.connect(str(directory / 'control'))
            with sock.makefile('rwb') as monitor:
                qmp(monitor, 'qmp_capabilities')
                yield Board(port, monitor, directory, boot)
