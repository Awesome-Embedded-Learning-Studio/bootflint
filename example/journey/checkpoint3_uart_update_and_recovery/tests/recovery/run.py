"""Exercise single-slot recovery on AN385. No preloaded app or debugger-assisted repair."""

import os
from pathlib import Path
import shutil
import sys
import tempfile

from tests.protocol.run import BEGIN, BOOT, END, IMAGE, WRITE, packet, u32
from tests.uploader.run import BANNER, GREETING, VERSION_TWO, expect, invoke, observe
from tools.bootflint.pack_image import manifest
from .board import start


ENTER = 7
BLOCK = 4096
CHUNK = 256
EMPTY = b'No application\r\n'
MISSING = b'Missing image metadata\r\n'
BAD_META = b'Metadata CRC mismatch\r\n'


def send(fd, data):
    if os.write(fd, data) != len(data):
        raise OSError('Short write to QEMU PTY')


def exchange(fd, command, seq, data=b'', offset=0, status=0):
    send(fd, packet(command, seq, data))
    expect(fd, packet(command | 0x80, seq, bytes([status]) + u32(offset)))


class Trial:
    def __init__(self, board, fd, app, metadata, first, second):
        self.board = board
        self.app = app
        self.metadata = metadata
        self.before = first.read_bytes()
        self.image = second.read_bytes() + b'\x55' * (2 * BLOCK)
        self.header = manifest(self.image, 2)
        self.erased = b'\xff' * len(self.header)
        self.boot_region = board.memory(0, app)
        invoke(board.port, 'upload', first, '--version', '1', '--boot')
        expect(fd, GREETING)
        board.check(app, self.before)
        board.check(metadata, manifest(self.before, 1))

    def enter(self, fd):
        self.board.reset()
        expect(fd, BANNER)
        exchange(fd, ENTER, 0)

    def reject(self, fd, reason):
        # No ENTER: the device must remain available solely because validation failed.
        expect(fd, BANNER + reason)
        exchange(fd, BOOT, 0, status=IMAGE)
        self.board.check(0, self.boot_region)

    def interrupted_erase(self, fd, address, old, count, reason):
        with self.board.reset_on_write(address + count - 1):
            send(fd, packet(BEGIN, 1, self.header))
        self.reject(fd, reason)
        self.board.check(address, b'\xff' * count + old[count:])
        if address == self.metadata:
            self.board.check(self.app, self.before)
        else:
            self.board.check(self.metadata, self.erased)

    def begin(self, fd):
        exchange(fd, BEGIN, 1, self.header)
        self.board.check(self.metadata, self.erased)
        self.board.check(self.app, b'\xff' * len(self.image))

    def write(self, fd, count, *, interrupt=False):
        seq = 2
        for start in range(0, count, CHUNK):
            end = min(start + CHUNK, count)
            if interrupt and end == count:
                # Send a full chunk. Only the prefix through the watched byte may change.
                chunk = self.image[start:start + CHUNK]
                with self.board.reset_on_write(self.app + count - 1):
                    send(fd, packet(WRITE, seq, u32(start) + chunk))
            else:
                exchange(fd, WRITE, seq, u32(start) + self.image[start:end], end)
            seq += 1
        self.board.check(self.app, self.image[:count] + b'\xff' * (len(self.image) - count))
        self.board.check(self.metadata, self.erased)
        return seq

    def interrupt(self, fd, stage):
        if stage == 'metadata erase':
            self.interrupted_erase(fd, self.metadata, manifest(self.before, 1), 1,
                                   b'Invalid image magic\r\n')
            return
        if stage == 'early app erase':
            self.interrupted_erase(fd, self.app, self.before, 6, b'Invalid stack pointer\r\n')
            return
        if stage == 'second block erase':
            self.interrupted_erase(fd, self.app, self.before, BLOCK + 7, EMPTY)
            return

        self.begin(fd)
        if stage == 'after BEGIN':
            self.board.reset()
            self.reject(fd, EMPTY)
            return
        if stage == 'mid-WRITE':
            self.write(fd, BLOCK + 37, interrupt=True)
            self.reject(fd, MISSING)
            return
        if stage == 'vectors only':
            self.write(fd, 8)
        elif stage == 'truncated frame':
            seq = self.write(fd, CHUNK)
            partial = packet(WRITE, seq, u32(CHUNK) + self.image[CHUNK:2 * CHUNK])
            send(fd, partial[:80])
            # A new delimiter finishes the broken frame. Do not send a valid replacement.
            send(fd, b'~')
            expect(fd, packet(WRITE | 0x80, seq, b'\x01' + u32(CHUNK)))
            self.board.check(self.app + CHUNK, b'\xff' * CHUNK)
        elif stage == 'between blocks':
            self.write(fd, BLOCK + 5)
        elif stage == 'before END':
            self.write(fd, len(self.image))
        elif stage == 'mid-commit':
            seq = self.write(fd, len(self.image))
            with self.board.reset_on_write(self.metadata + 15):
                send(fd, packet(END, seq))
            self.reject(fd, BAD_META)
            self.board.check(self.metadata, self.header[:16] + self.erased[16:])
            return
        else:
            raise ValueError(stage)
        self.board.reset()
        self.reject(fd, MISSING)

    def committed(self, fd):
        self.begin(fd)
        seq = self.write(fd, len(self.image))
        exchange(fd, END, seq, offset=len(self.image))
        self.board.check(self.metadata, self.header)
        # A confirmed END is sufficient even if BOOT never reaches the device.
        self.board.reset()
        expect(fd, BANNER + VERSION_TWO)
        self.board.check(0, self.boot_region)

    def repeated_failures(self, fd):
        # One board, no reseeding, no ABORT or ENTER between failed attempts.
        for stage in ('after BEGIN', 'vectors only', 'mid-WRITE', 'before END', 'mid-commit'):
            self.interrupt(fd, stage)
        self.begin(fd)
        seq = self.write(fd, len(self.image))
        self.board.flip_bit(self.app + BLOCK)
        exchange(fd, END, seq, offset=len(self.image), status=IMAGE)
        self.board.check(self.metadata, self.erased)
        for _ in range(3):
            self.board.reset()
            self.reject(fd, MISSING)

    def rescue(self, fd, second):
        # Only the production CLI can repair the slot. Check both the immediate
        # handoff and a later unattended reboot, not just the upload acknowledgement.
        result = invoke(self.board.port, 'upload', second, '--version', '2', '--boot')
        if 'Verified and committed' not in result or 'BOOT acknowledged' not in result:
            raise AssertionError(result)
        expect(fd, VERSION_TWO)
        data = second.read_bytes()
        self.board.check(self.app, data)
        self.board.check(self.metadata, manifest(data, 2))
        self.board.reset()
        expect(fd, BANNER + VERSION_TWO)
        self.board.check(0, self.boot_region)


def main():
    if not shutil.which('arm-none-eabi-gdb'):
        sys.exit('test_recovery requires arm-none-eabi-gdb with hardware watchpoint support')
    boot, first, second, app, metadata, *machine = sys.argv[1:]
    app, metadata = int(app, 0), int(metadata, 0)
    second = Path(second)
    with tempfile.TemporaryDirectory() as temp:
        # Known non-erased contents make a cut in the second block observable.
        seed = Path(temp) / 'v1.bin'
        seed.write_bytes(Path(first).read_bytes() + b'\x33' * (2 * BLOCK))
        corruptions = {
            'payload bit flip': (app + 8, b'Application CRC mismatch\r\n'),
            'version bit flip': (metadata + 8, BAD_META),
            'reset vector bit flip': (app + 4, b'Missing Thumb bit\r\n'),
        }
        stages = ['metadata erase', 'early app erase', 'second block erase', 'after BEGIN',
                  'vectors only', 'truncated frame', 'between blocks', 'mid-WRITE', 'before END',
                  'mid-commit', *corruptions, 'after END']
        for stage in stages:
            print(f'{stage}: ', end='', flush=True)
            with start(boot, machine) as board:
                with observe(board.port) as fd:
                    trial = Trial(board, fd, app, metadata, seed, second)
                    if stage in corruptions:
                        address, reason = corruptions[stage]
                        board.flip_bit(address)
                        board.reset()
                        trial.reject(fd, reason)
                    else:
                        trial.enter(fd)
                        if stage == 'after END':
                            trial.committed(fd)
                            print('committed V2 booted without BOOT', flush=True)
                            continue
                        trial.interrupt(fd, stage)
                    trial.rescue(fd, second)
                print('BOOT rejected, reflashed V2, rebooted V2', flush=True)

        print('6 consecutive failures: ', end='', flush=True)
        with start(boot, machine) as board:
            with observe(board.port) as fd:
                trial = Trial(board, fd, app, metadata, seed, second)
                trial.enter(fd)
                trial.repeated_failures(fd)
            # Exercise reopening the PTY without an observer keeping the link alive.
            if 'next_offset=0' not in invoke(board.port, 'info'):
                raise AssertionError('stale transfer offset after reset')
            with observe(board.port) as fd:
                trial.rescue(fd, second)
        print('reconnected, reflashed V2, rebooted V2')
        print(f'{len(stages) + 1} recovery scenarios passed, boot region unchanged')


if __name__ == '__main__':
    main()
