"""镜像格式 v0 的常量、header 与 TLV 编解码。

本文件是 document/image-format.md 的 Python 侧实现,固件侧 C 结构体
必须与这里的偏移逐字节对齐。多字节整数一律小端。
"""

from dataclasses import dataclass
import hashlib
import struct

MAGIC = b"BFLT"
FORMAT_VER = 1
HEADER_SIZE = 32
HEADER_RESERVED = 12  # 0x14..0x20,必须填 0x00,参与 SHA256

TAG_SHA256 = 0x01
TAG_SIG_ED25519 = 0x02

TLV_TOTAL_LEN_SIZE = 2  # TLV 区开头 2 字节小端总长,不含自身


class FormatError(ValueError):
    """镜像不符合格式规范。"""


@dataclass
class Header:
    ver_major: int
    ver_minor: int
    ver_patch: int
    payload_size: int
    flags: int = 0  # 保留,必须为 0(评审 2026-10-21:测试标志走槽尾 trailer)
    header_size: int = HEADER_SIZE

    def __post_init__(self) -> None:
        if self.flags != 0:
            raise FormatError("flags 保留,必须为 0x00")
        if self.header_size < HEADER_SIZE:
            raise FormatError(
                f"header_size 最小为 {HEADER_SIZE},当前 {self.header_size}"
            )

    def pack(self) -> bytes:
        buf = bytearray(self.header_size)  # 保留区自然为 0x00
        buf[0:4] = MAGIC
        buf[4] = FORMAT_VER
        buf[5] = self.flags
        struct.pack_into("<H", buf, 6, self.header_size)
        struct.pack_into("<I", buf, 8, self.ver_major)
        struct.pack_into("<H", buf, 12, self.ver_minor)
        struct.pack_into("<H", buf, 14, self.ver_patch)
        struct.pack_into("<I", buf, 16, self.payload_size)
        return bytes(buf)

    @classmethod
    def unpack(cls, data: bytes) -> "Header":
        if len(data) < HEADER_SIZE:
            raise FormatError(f"header 不足 {HEADER_SIZE} 字节,当前 {len(data)}")
        if data[0:4] != MAGIC:
            raise FormatError(f"magic 不符,期望 42 46 4C 54,读到 {data[0:4].hex()}")
        if data[4] != FORMAT_VER:
            raise FormatError(f"格式版本不符,期望 {FORMAT_VER},读到 {data[4]}")
        flags = data[5]
        if flags != 0:
            raise FormatError(f"flags 保留,必须为 0x00,读到 0x{flags:02X}")
        (header_size,) = struct.unpack_from("<H", data, 6)
        if header_size < HEADER_SIZE or header_size > len(data):
            raise FormatError(f"header_size 非法:{header_size}")
        ver_major = struct.unpack_from("<I", data, 8)[0]
        ver_minor = struct.unpack_from("<H", data, 12)[0]
        ver_patch = struct.unpack_from("<H", data, 14)[0]
        payload_size = struct.unpack_from("<I", data, 16)[0]
        if data[0x14:0x20].count(0) != 0x20 - 0x14:
            raise FormatError("保留区(0x14..0x20)必须填 0x00")
        if header_size > HEADER_SIZE and data[HEADER_SIZE:header_size].count(0) != header_size - HEADER_SIZE:
            raise FormatError("扩展区(0x20 之后)必须填 0x00")
        return cls(
            ver_major=ver_major,
            ver_minor=ver_minor,
            ver_patch=ver_patch,
            payload_size=payload_size,
            flags=flags,
            header_size=header_size,
        )


def signed_region(header: bytes, payload: bytes) -> bytes:
    """SHA256 的输入:header 全部 32 字节(含扩展区)+ payload。"""
    return header[:HEADER_SIZE] + payload


def sha256_image(header: bytes, payload: bytes) -> bytes:
    return hashlib.sha256(signed_region(header, payload)).digest()


def build_tlv_block(pairs: list[tuple[int, bytes]]) -> bytes:
    """按 [tag 1B][len 2B 小端][value] 紧排,区头加 2 字节小端总长。"""
    body = bytearray()
    for tag, value in pairs:
        if not 0 <= tag <= 0xFF:
            raise FormatError(f"tag 超出 1 字节:{tag}")
        if len(value) > 0xFFFF:
            raise FormatError(f"TLV 段长度超出 2 字节:{len(value)}")
        body.append(tag)
        body += struct.pack("<H", len(value))
        body += value
    return struct.pack("<H", len(body)) + bytes(body)


def parse_tlv_block(block: bytes) -> dict[int, bytes]:
    """反解 TLV 区,返回 tag 到 value 的映射。遇到未定义 tag 原样保留在结果里。"""
    if len(block) < TLV_TOTAL_LEN_SIZE:
        raise FormatError("TLV 区不足 2 字节总长头")
    (total,) = struct.unpack_from("<H", block, 0)
    if TLV_TOTAL_LEN_SIZE + total > len(block):
        raise FormatError(f"TLV 总长 {total} 超出区块实际大小 {len(block) - 2}")
    result: dict[int, bytes] = {}
    offset = TLV_TOTAL_LEN_SIZE
    end = TLV_TOTAL_LEN_SIZE + total
    while offset < end:
        tag = block[offset]
        (length,) = struct.unpack_from("<H", block, offset + 1)
        value = block[offset + 3 : offset + 3 + length]
        if len(value) != length:
            raise FormatError(f"tag {tag} 的段长 {length} 越界")
        result[tag] = value
        offset += 3 + length
    return result
