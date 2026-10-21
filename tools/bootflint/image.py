"""镜像拼装与验证:payload + header + TLV(SHA256、Ed25519)→ 完整镜像文件。

签名输入区的定义(草案第 3 节):header + payload + TLV 区头 2 字节 + SHA256 段
全文。区头 2 字节取最终文件的值(TLV 区总长,不含自身),它不依赖签名内容,因此
打包与验证两侧都能确定性重组,没有循环依赖。

TLV 区的边界由区头总长决定,不用剔除 --pad 的 0xFF 尾巴(payload 尾部恰好是
0xFF 时按字节剔除会误删数据)。
"""

import struct

from . import crypto
from .format import (
    FormatError,
    Header,
    HEADER_SIZE,
    TAG_SHA256,
    TAG_SIG_ED25519,
    TLV_TOTAL_LEN_SIZE,
    parse_tlv_block,
    sha256_image,
)

SIG_LEN = 64  # Ed25519 签名固定 64 字节


def _sha_segment(digest: bytes) -> bytes:
    return bytes([TAG_SHA256]) + struct.pack("<H", len(digest)) + digest


def _tlv_bounds(image: bytes) -> tuple[int, int, dict[int, bytes]]:
    """返回 (payload 结束偏移, TLV 区结束偏移, tag 映射)。"""
    header = Header.unpack(image)
    payload_end = header.header_size + header.payload_size
    if payload_end + TLV_TOTAL_LEN_SIZE > len(image):
        raise FormatError("文件在 TLV 区头处截断")
    (tlv_total,) = struct.unpack_from("<H", image, payload_end)
    tlv_end = payload_end + TLV_TOTAL_LEN_SIZE + tlv_total
    if tlv_end > len(image):
        raise FormatError(f"TLV 区总长 {tlv_total} 超出文件剩余空间")
    tlv = parse_tlv_block(image[payload_end:tlv_end])
    return payload_end, tlv_end, tlv


def build_image(payload: bytes, private_key, ver: tuple[int, int, int],
                slot_size: int | None = None, flags: int = 0,
                header_size: int = HEADER_SIZE) -> bytes:
    """拼出完整镜像,返回的字节序即烧写序。

    slot_size 给定时补齐 0xFF 到槽大小(对应 imgtool -S 加 --pad)。
    header_size 大于 32 时,header 扩展区填 0x00,校验照常成立。
    """
    ver_major, ver_minor, ver_patch = ver
    header = Header(
        ver_major=ver_major,
        ver_minor=ver_minor,
        ver_patch=ver_patch,
        payload_size=len(payload),
        flags=flags,
        header_size=header_size,
    )
    header_bytes = header.pack()
    digest = sha256_image(header_bytes, payload)
    sha_seg = _sha_segment(digest)

    sig_seg_len = 3 + SIG_LEN
    tlv_total = len(sha_seg) + sig_seg_len
    signed_data = header_bytes + payload + struct.pack("<H", tlv_total) + sha_seg
    signature = crypto.sign(private_key, signed_data)

    tlv_block = (
        struct.pack("<H", tlv_total)
        + sha_seg
        + bytes([TAG_SIG_ED25519])
        + struct.pack("<H", SIG_LEN)
        + signature
    )
    image = header_bytes + payload + tlv_block

    if slot_size is not None:
        if len(image) > slot_size:
            raise FormatError(f"镜像 {len(image)} 字节超过槽大小 {slot_size}")
        image += b"\xFF" * (slot_size - len(image))
    return image


def verify_image(image: bytes, public_key) -> bool:
    """按 bootloader 侧顺序验证:先哈希再签名,任一道不过返回 False。"""
    payload_end, _, tlv = _tlv_bounds(image)
    if TAG_SHA256 not in tlv or TAG_SIG_ED25519 not in tlv:
        raise FormatError("TLV 区缺少 SHA256 或签名段")
    digest = tlv[TAG_SHA256]
    signature = tlv[TAG_SIG_ED25519]

    header = Header.unpack(image)
    if sha256_image(
        image[: header.header_size], image[header.header_size : payload_end]
    ) != digest:
        return False
    signed_len = payload_end + TLV_TOTAL_LEN_SIZE + len(_sha_segment(digest))
    return crypto.verify(public_key, image[:signed_len], signature)
