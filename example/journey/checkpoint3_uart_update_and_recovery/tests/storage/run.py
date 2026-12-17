"""Stage the independent app in scratch RAM, never in the executable slot."""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def run(probe, app, metadata, machine):
    image = Path(app).read_bytes()
    if not 8 <= len(image) <= 0x8000:
        raise ValueError('Application does not fit the test staging buffer')
    with tempfile.TemporaryDirectory() as temp:
        stage = Path(temp) / 'stage.bin'
        stage.write_bytes(struct.pack('<I', len(image)) + image + Path(metadata).read_bytes())
        command = ['qemu-system-arm', *machine, '-display', 'none', '-monitor', 'none',
                   '-serial', 'stdio', '-kernel', probe, '-device',
                   f'loader,file={stage},addr=0x20001000,force-raw=on']
        try:
            result = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True, timeout=2)
        except subprocess.TimeoutExpired as timeout:
            output = timeout.stdout or b''
        else:
            raise RuntimeError(f'QEMU exited early: {result.stdout!r} {result.stderr!r}')
    expected = (b'Partition checks passed\r\nFlash checks passed\r\n'
                b'Application verified\r\nFrom APP: hello world!\r\n')
    if output != expected:
        raise AssertionError(f'Unexpected UART output: {output!r}')
    print(output.decode(), end='')


if __name__ == '__main__':
    run(sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:])
