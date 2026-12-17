"""Bootflint v1 stop-and-wait client."""

from dataclasses import dataclass
from enum import IntEnum
import struct
import time
import zlib


class ProtocolError(Exception):
    pass


class _Command(IntEnum):
    INFO = 1
    BEGIN = 2
    WRITE = 3
    END = 4
    BOOT = 5
    ABORT = 6
    ENTER = 7


_ERRORS = {
    1: 'bad frame', 2: 'bad frame CRC', 3: 'unsupported command or version',
    4: 'invalid transfer state', 5: 'wrong sequence', 6: 'wrong offset',
    7: 'invalid size', 8: 'invalid manifest', 9: 'storage failure', 10: 'invalid image',
}


@dataclass(frozen=True)
class DeviceInfo:
    offset: int
    capacity: int
    erase_size: int
    max_chunk: int


def _encode(command, sequence, payload):
    data = struct.pack('<BBHH', 1, command, sequence, len(payload)) + payload
    data += struct.pack('<I', zlib.crc32(data))
    return b'~' + data.replace(b'}', b'}]').replace(b'~', b'}^') + b'~'


def _frames(port, deadline):
    # Discard boot messages, truncated packets and oversize replies. The maximum
    # unescaped v1 response is INFO: 6 header + 15 payload + 4 CRC bytes.
    data = bytearray()
    started = escaped = False
    while True:
        byte = port.read_byte(deadline)
        if byte == 0x7e:
            if started and not escaped and len(data) >= 15:
                if zlib.crc32(data[:-4]) == struct.unpack_from('<I', data, len(data) - 4)[0]:
                    yield data[:-4]
            data.clear()
            started, escaped = True, False
        elif started:
            if escaped:
                if byte not in (0x5d, 0x5e):
                    started = False
                    continue
                byte ^= 0x20
                escaped = False
            elif byte == 0x7d:
                escaped = True
                continue
            if len(data) == 25:
                started = False
            else:
                data.append(byte)


class Client:
    def __init__(self, port, timeout, retries, report):
        self._port = port
        self._timeout = timeout
        self._retries = retries
        self._report = report
        self._sequence = 0

    def _request(self, command, payload=b'', *, expected=None):
        sequence = self._sequence
        packet = _encode(command, sequence, payload)
        # A late ENTER or BOOT retry could reach the running application.
        retries = 0 if command in (_Command.ENTER, _Command.BOOT) else self._retries
        for attempt in range(retries + 1):
            deadline = time.monotonic() + self._timeout
            try:
                self._port.write(packet, deadline)
                for frame in _frames(self._port, deadline):
                    version, opcode, seq, length, status, offset = struct.unpack_from('<BBHHBI', frame)
                    if (version, opcode, seq) != (1, command | 0x80, sequence):
                        continue
                    if length != len(frame) - 6 or length != (15 if command == _Command.INFO and not status else 5):
                        continue
                    if status in (1, 2):
                        reason = _ERRORS[status]
                        break
                    if status:
                        reason = _ERRORS.get(status, f'unknown status {status}')
                        raise ProtocolError(f'{command.name}: {reason} (device offset {offset})')
                    if expected is not None and offset != expected:
                        raise ProtocolError(f'{command.name}: expected offset {expected}, got {offset}')
                    self._sequence = (sequence + 1) & 0xffff
                    return offset, frame[11:]
            except TimeoutError:
                reason = 'timeout waiting for a valid response'
            if attempt < retries:
                self._report(f'{command.name}: {reason}, retry {attempt + 1}/{retries}')
        if command == _Command.BOOT:
            raise ProtocolError(f'BOOT: {reason}; boot not confirmed, not resending')
        raise ProtocolError(f'{command.name}: {reason} after {retries + 1} attempt(s)')

    def wait_for_reset(self):
        # Wait passively: do not send protocol traffic to the current application.
        banner = b'hello bootflint\r\n\0'
        window = bytearray()
        deadline = time.monotonic() + 15
        self._report('Waiting for bootflint: reset the device now')
        try:
            while window != banner:
                window.append(self._port.read_byte(deadline))
                if len(window) > len(banner):
                    del window[0]
        except TimeoutError as error:
            raise ProtocolError('no bootflint banner within 15 seconds; nothing sent') from error
        self._request(_Command.ENTER, expected=0)
        self._report('Recovery mode acknowledged')

    def info(self):
        offset, data = self._request(_Command.INFO)
        info = DeviceInfo(offset, *struct.unpack('<IIH', data))
        if not (0 < info.max_chunk <= 256 and 0 < info.erase_size <= info.capacity
                and info.capacity % info.erase_size == 0 and info.offset <= info.capacity):
            raise ProtocolError('INFO: invalid device geometry')
        return info

    def abort(self):
        self._request(_Command.ABORT, expected=0)

    def boot(self):
        self._request(_Command.BOOT)

    def upload(self, image, metadata, progress):
        info = self.info()
        if not 0 < len(image) <= info.capacity:
            raise ProtocolError(f'image size {len(image)} exceeds slot capacity {info.capacity}')
        # A new upload restarts at offset zero, never resume an unidentified image.
        self.abort()
        self._request(_Command.BEGIN, metadata, expected=0)
        for start in range(0, len(image), info.max_chunk):
            chunk = image[start:start + info.max_chunk]
            end = start + len(chunk)
            self._request(_Command.WRITE, struct.pack('<I', start) + chunk, expected=end)
            progress(end, len(image))
        self._request(_Command.END, expected=len(image))
