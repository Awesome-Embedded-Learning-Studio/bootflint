"""Query and update a bootflint device in serial recovery mode."""

import argparse
import math
from pathlib import Path
import struct
import sys
import termios

from ._protocol import Client, ProtocolError
from ._serial import open_port
from .pack_image import manifest


def _arguments():
    parser = argparse.ArgumentParser(prog='python3 -m tools.bootflint', description=__doc__)
    parser.add_argument('-p', '--port', required=True, help='serial device, e.g. /dev/ttyUSB0 or /dev/pts/4')
    parser.add_argument('--baud', type=int, default=115200, help='baud rate (default: 115200, 8N1)')
    parser.add_argument('--timeout', type=float, default=3, help='seconds per request (default: 3)')
    parser.add_argument('--retries', type=int, default=3, help='extra attempts except ENTER and BOOT (default: 3)')
    parser.add_argument('--wait-reset', action='store_true',
                        help='listen up to 15 seconds for a reset and enter recovery before the command')
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('info', help='query the device and transfer offset')
    commands.add_parser('boot', help='validate and start the committed application')
    commands.add_parser('abort', help='cancel a pending transfer; does not restore erased bytes')
    upload = commands.add_parser('upload', help='erase and replace the application from offset zero')
    upload.add_argument('image', type=Path, help='raw application binary, not an ELF file')
    source = upload.add_mutually_exclusive_group()
    source.add_argument('--metadata', type=Path, help='verify and use a prebuilt v1 manifest')
    source.add_argument('--version', type=int, default=1, help='firmware version for a new manifest (default: 1)')
    upload.add_argument('--boot', action='store_true', help='boot after a successful commit')
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or not 0 < args.timeout <= 3600 or args.retries < 0:
        parser.error('timeout must be in (0, 3600] and retries must be nonnegative')
    return args


def _load(args):
    image = args.image.read_bytes()
    if not image or image.startswith(b'\x7fELF'):
        raise ValueError('expected a nonempty raw binary, not an ELF file')
    if args.metadata is None:
        return image, manifest(image, args.version)
    metadata = args.metadata.read_bytes()
    if len(metadata) != 24 or metadata != manifest(image, struct.unpack_from('<I', metadata, 8)[0]):
        raise ValueError('manifest is invalid or does not match the image; nothing sent')
    return image, metadata


def _report(message):
    print(message, file=sys.stderr, flush=True)


def main():
    args = _arguments()
    if args.command == 'upload':
        image, metadata = _load(args)
    with open_port(args.port, args.baud, wait_reset=args.wait_reset) as port:
        client = Client(port, args.timeout, args.retries, _report)
        if args.wait_reset:
            client.wait_for_reset()
        if args.command == 'info':
            info = client.info()
            print(f'Bootflint v1: capacity={info.capacity} erase_size={info.erase_size} '
                  f'max_chunk={info.max_chunk} next_offset={info.offset}')
            return
        if args.command == 'abort':
            client.abort()
            print('Transfer cancelled')
            return
        if args.command == 'upload':
            last = -1

            def progress(sent, total):
                nonlocal last
                percent = sent * 100 // total
                if percent != last:
                    _report(f'Written {sent}/{total} bytes ({percent}%)')
                    last = percent

            client.upload(image, metadata, progress)
            print(f'Verified and committed {len(image)} bytes', flush=True)
            if not args.boot:
                return
        client.boot()
        print('BOOT acknowledged')


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        sys.exit('Interrupted; use abort or restart the upload')
    except (OSError, termios.error, ValueError, ProtocolError) as error:
        sys.exit(f'bootflint: {error}')
