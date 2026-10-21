"""bootflint 命令行:keygen、sign、dump。参数表照 MCUboot imgtool 惯例。"""

import argparse
import sys
import textwrap

from cryptography.hazmat.primitives import serialization

from . import crypto, image
from .format import (
    FLAG_TEST_IMAGE,
    FormatError,
    Header,
    HEADER_SIZE,
    MAGIC,
    parse_tlv_block,
)

TAG_NAMES = {0x01: "SHA256", 0x02: "Ed25519 签名"}


def cmd_keygen(args: argparse.Namespace) -> int:
    key = crypto.keygen()
    crypto.write_private_key(key, args.key)
    pub_path = args.key.rsplit(".", 1)[0] + ".pub.pem"
    pub_pem = key.public_key().public_bytes(
        encoding=serialization.Encoding.PEM,
        format=serialization.PublicFormat.SubjectPublicKeyInfo,
    )
    with open(pub_path, "wb") as f:
        f.write(pub_pem)
    print(f"私钥写入 {args.key}")
    print(f"公钥写入 {pub_path}")
    return 0


def _parse_version(text: str) -> tuple[int, int, int]:
    parts = text.split(".")
    if len(parts) != 3 or not all(p.isdigit() for p in parts):
        raise FormatError(f"版本号格式应为 major.minor.patch,读到 {text!r}")
    major, minor, patch = (int(p) for p in parts)
    if major > 0xFFFFFFFF or minor > 0xFFFF or patch > 0xFFFF:
        raise FormatError("版本号超出字段宽度(major 32 位,minor/patch 各 16 位)")
    return major, minor, patch


def cmd_sign(args: argparse.Namespace) -> int:
    key = crypto.load_private_key(args.key)
    with open(args.infile, "rb") as f:
        payload = f.read()
    ver = _parse_version(args.version)
    flags = FLAG_TEST_IMAGE if args.test else 0
    out = image.build_image(
        payload,
        key,
        ver,
        slot_size=args.slot_size,
        flags=flags,
        header_size=args.header_size,
    )
    with open(args.outfile, "wb") as f:
        f.write(out)
    print(
        f"镜像写入 {args.outfile}:payload {len(payload)} 字节,"
        f"版本 {args.version},共 {len(out)} 字节"
    )
    return 0


def cmd_dump(args: argparse.Namespace) -> int:
    with open(args.infile, "rb") as f:
        data = f.read()
    header = Header.unpack(data)
    print(textwrap.dedent(f"""\
        镜像文件:{args.infile}
        magic:      {MAGIC!r}
        格式版本:   {data[4]}
        flags:      0x{header.flags:02X}
        header大小: {header.header_size}
        镜像版本:   {header.ver_major}.{header.ver_minor}.{header.ver_patch}
        payload:    {header.payload_size} 字节(偏移 {header.header_size} 起)"""))
    payload_end = header.header_size + header.payload_size
    if payload_end + 2 <= len(data):
        tlv = parse_tlv_block(data[payload_end:])
        print(f"TLV 区:     偏移 {payload_end} 起,共 {len(data) - payload_end} 字节可见")
        for tag, value in tlv.items():
            name = TAG_NAMES.get(tag, f"未定义 tag 0x{tag:02X}")
            print(f"  tag 0x{tag:02X} {name}: {len(value)} 字节  {value.hex()}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="bootflint", description="bootflint 主机侧镜像打包与签名工具"
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("keygen", help="生成 Ed25519 密钥对")
    p.add_argument("-t", "--type", default="ed25519", choices=["ed25519"])
    p.add_argument("-o", "--key", required=True, help="私钥输出路径(.pem)")
    p.set_defaults(func=cmd_keygen)

    p = sub.add_parser("sign", help="打 header、算哈希、签名,输出镜像")
    p.add_argument("--key", required=True, help="Ed25519 私钥(.pem)")
    p.add_argument("-v", "--version", required=True, help="镜像版本 major.minor.patch")
    p.add_argument("-H", "--header-size", type=int, default=HEADER_SIZE)
    p.add_argument("-S", "--slot-size", type=int, default=None,
                   help="槽大小,指定后补齐 0xFF 到该大小")
    p.add_argument("--pad", action="store_true", help="与 -S 搭配,兼容 imgtool 习惯")
    p.add_argument("--test", action="store_true",
                   help="打测试镜像标志(flags bit0,confirm/revert 剧情用)")
    p.add_argument("infile", help="输入裸二进制(如 .bin)")
    p.add_argument("-o", "--outfile", required=True, help="输出镜像路径")
    p.set_defaults(func=cmd_sign)

    p = sub.add_parser("dump", help="反解镜像为人读字段表")
    p.add_argument("infile", help="镜像文件")
    p.set_defaults(func=cmd_dump)
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        return args.func(args)
    except (FormatError, TypeError) as e:
        print(f"错误:{e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
