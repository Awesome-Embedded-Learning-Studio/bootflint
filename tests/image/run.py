"""Exercise the normal boot path with valid, missing and corrupt images."""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def descriptor(data, version, *, size=None, schema=1):
    fields = struct.pack('<4sIIII', b'BFLT', schema, version,
                         len(data) if size is None else size, zlib.crc32(data))
    return fields + struct.pack('<I', zlib.crc32(fields))


def flip(data, index):
    result = bytearray(data)
    result[index] ^= 1
    return result


def run(boot, app, metadata, version, base, meta_base, machine):
    raw = Path(app).read_bytes()
    manifest = Path(metadata).read_bytes()
    if manifest != descriptor(raw, version):
        raise AssertionError('Generated manifest does not match the v1 format')
    success = 'From APP: hello world!'
    extended = raw + bytes(range(256)) * 2 + b'\x55'
    outside = bytearray(raw)
    struct.pack_into('<I', outside, 4, (base + len(raw) + 16) | 1)
    cases = [
        ('normal', raw, manifest, success),
        ('empty slot', None, None, 'No application'),
        ('no manifest', raw, None, 'Missing image metadata'),
        ('erased manifest', raw, b'\xff' * 24, 'Missing image metadata'),
        ('bad magic', raw, flip(manifest, 0), 'Invalid image magic'),
        ('bad firmware version CRC', raw, flip(manifest, 8), 'Metadata CRC mismatch'),
        ('bad schema', raw, descriptor(raw, version, schema=2), 'Unsupported image format'),
        ('zero length', raw, descriptor(raw, version, size=0), 'Invalid image size'),
        ('oversize', raw, descriptor(raw, version, size=meta_base - base + 1), 'Invalid image size'),
        ('bad payload', flip(raw, 8), manifest, 'Application CRC mismatch'),
        ('multiple chunks', extended, descriptor(extended, version), success),
        ('missing tail', extended[:-1], descriptor(extended, version), 'Application CRC mismatch'),
        ('out-of-image entry', outside, descriptor(outside, version), 'Reset vector outside image'),
        ('bad Thumb bit', flip(raw, 4), manifest, 'Missing Thumb bit'),
    ]
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for name, payload, meta, expected in cases:
            trace = root / 'trace'
            cmd = ['qemu-system-arm', *machine, '-display', 'none', '-serial', 'stdio',
                   '-monitor', 'none', '-kernel', boot, '-d', 'in_asm', '-D', str(trace)]
            for address, data in [(base, payload), (meta_base, meta)]:
                if data is not None:
                    path = root / f'{address:x}.bin'
                    path.write_bytes(data)
                    cmd += ['-device', f'loader,file={path},addr={address:#x},force-raw=on']
            try:
                result = subprocess.run(cmd, capture_output=True, stdin=subprocess.DEVNULL, timeout=0.6)
            except subprocess.TimeoutExpired as timeout:
                output = timeout.stdout or b''
            else:
                raise RuntimeError(f'{name}: QEMU exited early: {result.stderr!r}')
            entered = 'IN: bootflint_enter_app' in trace.read_text()
            if output != f'hello bootflint\r\n\0{expected}\r\n'.encode() or entered != (expected == success):
                raise AssertionError(f'{name}: output={output!r}, handoff={entered}')
            print(f'{name}: {expected}', flush=True)


if __name__ == '__main__':
    run(*sys.argv[1:4], int(sys.argv[4]), int(sys.argv[5], 0), int(sys.argv[6], 0), sys.argv[7:])
