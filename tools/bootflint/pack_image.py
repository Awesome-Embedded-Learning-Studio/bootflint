"""Create the little-endian bootflint v1 manifest without modifying the payload."""

import argparse
from pathlib import Path
import struct
import zlib


def manifest(payload, version):
    if not 0 < len(payload) <= 0xFFFFFFFF or not 0 <= version <= 0xFFFFFFFF:
        raise ValueError('Invalid payload size or firmware version')
    fields = struct.pack('<4sIIII', b'BFLT', 1, version, len(payload), zlib.crc32(payload))
    return fields + struct.pack('<I', zlib.crc32(fields))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('metadata', type=Path)
    parser.add_argument('--version', type=int, default=1)
    parser.add_argument('--capacity', type=lambda value: int(value, 0), required=True)
    args = parser.parse_args()
    if args.metadata.exists() and args.image.samefile(args.metadata):
        parser.error('Metadata must be a separate file')
    data = args.image.read_bytes()
    if not 0 < len(data) <= args.capacity:
        parser.error('Image is empty or exceeds the application partition')
    if not 0 <= args.version <= 0xFFFFFFFF:
        parser.error('Firmware version must fit in 32 bits')
    args.metadata.write_bytes(manifest(data, args.version))


if __name__ == '__main__':
    main()
