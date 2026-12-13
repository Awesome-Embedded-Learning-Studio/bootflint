"""Install V1, request recovery on reset, then install and reboot V2 on the same board."""

import os
import select
import struct
import subprocess
import sys
import time
import zlib

from run import CLI, GREETING, invoke, observe, qemu, read_exact


BANNER = b'hello bootflint\r\n\0'
VERSION_TWO = b'From APP V2: hello again!\r\n'


def expect(fd, expected):
    output = read_exact(fd, len(expected))
    if output != expected:
        raise AssertionError(f'UART {output!r}, expected {expected!r}')


def after_reset(port, reset, *args):
    command = [*CLI, port, '--wait-reset', *args]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as client:
        try:
            if not select.select([client.stderr], [], [], 4)[0]:
                raise TimeoutError('client did not start listening')
            line = client.stderr.readline()
            if b'reset the device now' not in line:
                raise AssertionError(line)
            reset()
            output, errors = client.communicate(timeout=8)
            if client.returncode or b'Recovery mode acknowledged' not in errors:
                raise AssertionError((output, errors))
            return output
        finally:
            if client.poll() is None:
                client.kill()


def main():
    boot, first, second, *machine = sys.argv[1:]
    with qemu(boot, machine) as (port, reset):
        with observe(port) as fd:
            invoke(port, 'upload', first, '--version', '1', '--boot')
            expect(fd, GREETING)
            print('Installed V1:', GREETING.decode().strip(), flush=True)

            # A corrupted ENTER, an ordinary INFO, and a truncated frame must not hold boot.
            reset()
            expect(fd, BANNER)
            start = time.monotonic()
            enter = struct.pack('<BBHH', 1, 7, 0, 0)
            info = struct.pack('<BBHH', 1, 1, 0, 0)
            os.write(fd, b'noise~' + enter + bytes(4) + b'~~' + info +
                     struct.pack('<I', zlib.crc32(info)) + b'~~' + enter[:3])
            expect(fd, GREETING)
            elapsed = time.monotonic() - start
            if not 0.1 < elapsed < 2:
                raise AssertionError(f'unexpected entry window: {elapsed:.3f}s')
            print(f'Noise ignored, V1 booted after {elapsed:.3f}s', flush=True)

        # No open observer can keep the QEMU PTY connected between CLI sessions.
        if b'max_chunk=256' not in after_reset(port, reset, 'info'):
            raise AssertionError('failed to enter recovery')
        with observe(port) as fd:
            invoke(port, 'boot')
            expect(fd, GREETING)
            print('ENTER without BEGIN preserved V1', flush=True)

        result = after_reset(port, reset, 'upload', second, '--version', '2')
        if b'Verified and committed' not in result:
            raise AssertionError(result)
        with observe(port) as fd:
            invoke(port, 'boot')
            expect(fd, VERSION_TWO)
            print('Updated over UART:', VERSION_TWO.decode().strip(), flush=True)
            reset()
            expect(fd, BANNER + VERSION_TWO)
            print('Unattended reset:', VERSION_TWO.decode().strip(), flush=True)


if __name__ == '__main__':
    main()
