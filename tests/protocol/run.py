"""QEMU wire-level tests. Start with no application or preloaded metadata."""

import json
import os
from pathlib import Path
import select
import socket
import struct
import subprocess
import sys
import tempfile
import zlib


INFO, BEGIN, WRITE, END, BOOT, ABORT = range(1, 7)
OK, FRAME, CRC, UNSUPPORTED, STATE, SEQUENCE, OFFSET, SIZE, MANIFEST, STORAGE, IMAGE = range(11)


def u32(value):
    return struct.pack('<I', value)


def checked(data):
    return data + u32(zlib.crc32(data))


def packet(command, seq, data=b'', version=1, corrupt=False):
    body = checked(struct.pack('<BBHH', version, command, seq, len(data)) + data)
    if corrupt:
        body = body[:-1] + bytes([body[-1] ^ 1])
    return b'~' + body.replace(b'}', b'}]').replace(b'~', b'}^') + b'~'


def expect(proc, expected):
    received = bytearray()
    while len(received) < len(expected):
        if not select.select([proc.stdout], [], [], 3)[0]:
            raise TimeoutError(f'UART stalled: {received!r}, expected {expected!r}')
        chunk = os.read(proc.stdout.fileno(), len(expected) - len(received))
        if not chunk:
            raise RuntimeError(f'QEMU stopped: {received!r}')
        received.extend(chunk)
    if received != expected:
        raise AssertionError(f'UART {received!r}, expected {expected!r}')


def qmp(stream, command, **arguments):
    stream.write(json.dumps({'execute': command, 'arguments': arguments}).encode() + b'\n')
    stream.flush()
    while True:
        reply = json.loads(stream.readline())
        if 'error' in reply:
            raise RuntimeError(reply['error'])
        if 'return' in reply:
            return


def exercise(proc, app, meta, base, meta_base, monitor, dump):
    def check_memory(address, expected):
        qmp(monitor, 'pmemsave', val=address, size=len(expected), filename=str(dump))
        if dump.read_bytes() != expected:
            raise AssertionError(f'Unexpected partition contents at {address:#x}')

    erased = b'\xff' * len(meta)

    def exchange(command, seq, data=b'', status=OK, offset=0, **options):
        proc.stdin.write(packet(command, seq, data, **options))
        proc.stdin.flush()
        response = bytes([status]) + u32(offset)
        if command == INFO and status == OK:
            response += struct.pack('<IIH', meta_base - base, 4096, 256)
        expect(proc, packet(command | 0x80, seq, response))

    proc.stdin.write(b'noise~\x01\x02\x03')
    exchange(INFO, 0x7e7d)
    exchange(INFO, 0, version=2, status=UNSUPPORTED)
    exchange(0x70, 0, status=UNSUPPORTED)
    exchange(WRITE, 0, u32(0) + b'A', STATE)
    exchange(BOOT, 0, status=IMAGE)
    exchange(BEGIN, 1, meta, CRC, corrupt=True)
    exchange(BEGIN, 1, meta[:-1], SIZE)
    exchange(BEGIN, 1, meta + b'\0', SIZE)
    exchange(BEGIN, 1, bytes(len(meta)), MANIFEST)
    exchange(BEGIN, 1, checked(b'TLFB' + meta[4:20]), MANIFEST)
    exchange(BEGIN, 1, checked(meta[:4] + u32(2) + meta[8:20]), MANIFEST)
    exchange(BEGIN, 1, meta[:-1] + bytes([meta[-1] ^ 1]), MANIFEST)
    exchange(BEGIN, 1, checked(meta[:12] + u32(0) + meta[16:20]), SIZE)
    exchange(BEGIN, 1, checked(meta[:12] + u32(0xffffffff) + meta[16:20]), SIZE)
    check_memory(base, bytes(len(app)))
    check_memory(meta_base, bytes(len(meta)))
    exchange(BEGIN, 1, meta)
    exchange(BEGIN, 1, meta)
    exchange(WRITE, 2, u32(0) + bytes(257), FRAME)
    exchange(WRITE, 3, u32(0) + app[:8], SEQUENCE)
    exchange(WRITE, 2, u32(0xffffffff) + b'A', OFFSET)
    exchange(WRITE, 2, u32(0), SIZE)
    exchange(WRITE, 2, u32(0) + app[:8], CRC, corrupt=True)
    exchange(WRITE, 2, u32(0) + app[:8], offset=8)
    exchange(WRITE, 2, u32(0) + app[:8], offset=8)
    exchange(WRITE, 2, u32(0) + bytes(8), SEQUENCE, 8)
    exchange(END, 3, status=STATE, offset=8)
    exchange(BOOT, 3, status=STATE, offset=8)
    check_memory(base, app[:8] + b'\xff' * 8)
    check_memory(meta_base, erased)
    qmp(monitor, 'system_reset')
    expect(proc, b'hello bootflint\r\n\0Missing image metadata\r\n')
    exchange(BOOT, 3, status=IMAGE)
    exchange(ABORT, 4)
    exchange(BOOT, 5, status=IMAGE)
    print('Framing, replay, bounds and interrupted transfer passed')

    for valid_crc in (False, True):
        damaged = bytearray(app)
        damaged[4 if valid_crc else 8] ^= 1
        header = checked(meta[:16] + u32(zlib.crc32(damaged))) if valid_crc else meta
        exchange(BEGIN, 10, header)
        seq = 11
        for start in range(0, len(damaged), 256):
            chunk = damaged[start:start + 256]
            exchange(WRITE, seq, u32(start) + chunk, offset=start + len(chunk))
            seq += 1
        exchange(END, seq, status=IMAGE, offset=len(app))
        check_memory(meta_base, erased)
        exchange(ABORT, seq + 1)
        exchange(BOOT, seq + 2, status=IMAGE)
    print('Payload CRC and invalid vector rejected before commit')

    payload = app + bytes(range(256)) * 17
    header = checked(meta[:12] + u32(len(payload)) + u32(zlib.crc32(payload)))
    exchange(BEGIN, 0xffff, header)
    for seq, start in enumerate(range(0, len(payload), 256)):
        chunk = payload[start:start + 256]
        exchange(WRITE, seq, u32(start) + chunk, offset=start + len(chunk))
    exchange(WRITE, seq + 1, u32(len(payload)) + b'A', SIZE, len(payload))
    check_memory(base, payload)
    check_memory(meta_base, erased)
    exchange(END, seq + 1, offset=len(payload))
    exchange(END, seq + 1, offset=len(payload))
    check_memory(meta_base, header)
    exchange(INFO, seq + 2, offset=len(payload))
    exchange(BOOT, seq + 3, offset=len(payload))
    expect(proc, b'From APP: hello world!\r\n')
    print(f'{len(payload)} bytes transferred over UART, verified and booted')


def main():
    boot, app, meta, base, meta_base, *machine = sys.argv[1:]
    with tempfile.TemporaryDirectory() as directory:
        path = str(Path(directory) / 'qmp')
        command = ['qemu-system-arm', *machine, '-display', 'none', '-monitor', 'none',
                   '-serial', 'stdio', '-kernel', boot, '-qmp', f'unix:{path},server=on,wait=off']
        with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
            try:
                expect(proc, b'hello bootflint\r\n\0No application\r\n')
                with socket.socket(socket.AF_UNIX) as sock:
                    sock.settimeout(3)
                    sock.connect(path)
                    with sock.makefile('rwb') as monitor:
                        qmp(monitor, 'qmp_capabilities')
                        exercise(proc, Path(app).read_bytes(), Path(meta).read_bytes(),
                                 int(base, 0), int(meta_base, 0), monitor, Path(directory) / 'dump')
            finally:
                proc.terminate()


if __name__ == '__main__':
    main()
