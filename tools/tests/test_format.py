"""镜像格式的单元测试,覆盖定稿评审点与 bootloader 侧校验顺序。"""

import hashlib
import struct

import pytest
from cryptography.hazmat.primitives.serialization import (
    Encoding,
    NoEncryption,
    PrivateFormat,
)

from bootflint import crypto, image
from bootflint.format import (
    FormatError,
    Header,
    HEADER_SIZE,
    MAGIC,
    TAG_SHA256,
    TAG_SIG_ED25519,
    build_tlv_block,
    parse_tlv_block,
)


@pytest.fixture()
def keypair():
    key = crypto.keygen()
    pub = key.public_key()
    return key, pub


def payload_of(size: int = 64) -> bytes:
    return bytes(range(size))


class TestHeader:
    def test_magic_bytes(self):
        data = Header(1, 0, 0, 64).pack()
        assert data[0:4] == b"BFLT"
        assert data[0:4] == bytes([0x42, 0x46, 0x4C, 0x54])

    def test_layout_offsets(self):
        data = Header(0x11223344, 0x5566, 0x7788, 96).pack()
        assert len(data) == HEADER_SIZE
        assert data[4] == 1  # format_ver
        assert struct.unpack_from("<H", data, 6)[0] == HEADER_SIZE
        assert struct.unpack_from("<I", data, 8)[0] == 0x11223344
        assert struct.unpack_from("<H", data, 12)[0] == 0x5566
        assert struct.unpack_from("<H", data, 14)[0] == 0x7788
        assert struct.unpack_from("<I", data, 16)[0] == 96
        assert data[0x14:0x20] == b"\x00" * 12  # 保留区为 0

    def test_roundtrip(self):
        h = Header(1, 2, 3, 64)
        assert Header.unpack(h.pack()) == h

    def test_bad_magic_rejected(self):
        data = bytearray(Header(1, 0, 0, 64).pack())
        data[0] = 0x00
        with pytest.raises(FormatError, match="magic"):
            Header.unpack(bytes(data))

    def test_reserved_must_be_zero(self):
        data = bytearray(Header(1, 0, 0, 64).pack())
        data[0x14] = 0xFF
        with pytest.raises(FormatError, match="0x00"):
            Header.unpack(bytes(data))

    def test_flags_must_be_zero(self):
        # 评审定案:测试标志走槽尾 trailer,header flags 全部保留为 0
        data = bytearray(Header(1, 0, 0, 64).pack())
        data[5] = 0x01
        with pytest.raises(FormatError, match="flags"):
            Header.unpack(bytes(data))
        with pytest.raises(FormatError, match="flags"):
            Header(1, 0, 0, 64, flags=0x01)


class TestTlv:
    def test_build_parse_roundtrip(self):
        block = build_tlv_block([(0x01, b"\x11" * 32), (0x02, b"\x22" * 64)])
        (total,) = struct.unpack("<H", block[:2])
        assert total == len(block) - 2
        assert parse_tlv_block(block) == {0x01: b"\x11" * 32, 0x02: b"\x22" * 64}

    def test_unknown_tag_preserved(self):
        block = build_tlv_block([(0x7F, b"\xAA\xBB")])
        assert parse_tlv_block(block) == {0x7F: b"\xAA\xBB"}

    def test_truncated_rejected(self):
        with pytest.raises(FormatError):
            parse_tlv_block(b"\x10\x00\x01\x00")


class TestImage:
    def test_sha256_scope_is_header_plus_payload(self, keypair):
        key, _ = keypair
        payload = payload_of(64)
        img = image.build_image(payload, key, (1, 0, 0))
        expect = hashlib.sha256(img[:HEADER_SIZE] + payload).digest()
        from bootflint.format import parse_tlv_block
        tlv = parse_tlv_block(img[HEADER_SIZE + len(payload):])
        assert tlv[TAG_SHA256] == expect

    def test_signed_region_ends_at_sha_tlv(self, keypair):
        key, _ = keypair
        payload = payload_of(64)
        img = image.build_image(payload, key, (1, 0, 0))
        tlv = parse_tlv_block(img[HEADER_SIZE + len(payload):])
        sha_seg = bytes([TAG_SHA256]) + struct.pack("<H", 32) + tlv[TAG_SHA256]
        # 签名输入 = header + payload + TLV 区头 2B + SHA 段,其余字节(签名段)不参与
        signed_len = HEADER_SIZE + len(payload) + 2 + len(sha_seg)
        assert len(img) - signed_len == 3 + 64  # 剩下的恰是签名段
        crypto.verify(keypair[1], img[:signed_len], tlv[TAG_SIG_ED25519])

    def test_verify_accepts_good_image(self, keypair):
        key, pub = keypair
        img = image.build_image(payload_of(64), key, (2, 3, 4))
        assert image.verify_image(img, pub)

    def test_tampered_payload_fails_hash(self, keypair):
        key, pub = keypair
        img = bytearray(image.build_image(payload_of(64), key, (1, 0, 0)))
        img[HEADER_SIZE + 5] ^= 0xFF  # 篡改 payload 一个字节
        assert not image.verify_image(bytes(img), pub)

    def test_tampered_signature_fails_verify(self, keypair):
        # 只篡改签名段:哈希道照常通过,签名道单独拦截
        key, pub = keypair
        img = bytearray(image.build_image(payload_of(64), key, (1, 0, 0)))
        img[-1] ^= 0xFF
        assert not image.verify_image(bytes(img), pub)

    def test_corrupted_magic_rejected_early(self, keypair):
        key, pub = keypair
        img = bytearray(image.build_image(payload_of(64), key, (1, 0, 0)))
        img[3] ^= 0x01
        with pytest.raises(FormatError, match="magic"):
            image.verify_image(bytes(img), pub)

    def test_pad_to_slot_size(self, keypair):
        key, _ = keypair
        img = image.build_image(payload_of(64), key, (1, 0, 0), slot_size=65536)
        assert len(img) == 65536
        assert img[-1] == 0xFF

    def test_oversize_rejected(self, keypair):
        key, _ = keypair
        with pytest.raises(FormatError, match="槽大小"):
            image.build_image(b"\x00" * 200, key, (1, 0, 0), slot_size=100)

    def test_payload_ending_with_ff_survives_verify(self, keypair):
        # payload 尾部恰是 0xFF 时,按总长切界不能误删
        key, pub = keypair
        payload = b"\x01\x02\x03\xFF"
        img = image.build_image(payload, key, (1, 0, 0))
        assert image.verify_image(img, pub)


class TestKeygenPersistence:
    def test_pem_roundtrip(self, tmp_path):
        key = crypto.keygen()
        priv_path = str(tmp_path / "k.pem")
        crypto.write_private_key(key, priv_path)
        loaded = crypto.load_private_key(priv_path)
        data = b"anything"
        assert crypto.verify(loaded.public_key(), data, loaded.sign(data))
        pem = key.private_bytes(
            Encoding.PEM, PrivateFormat.PKCS8, NoEncryption()
        )
        assert open(priv_path, "rb").read() == pem
