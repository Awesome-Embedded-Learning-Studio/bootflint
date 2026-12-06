#!/usr/bin/env python3
"""检查 document/ 里所有相对链接指向的文件是否存在。

围栏代码块里的内容不查。只报告不改; 加 --fix 时, 对"多写或少写了一个 ../"和"同册内
按文件名能唯一对上"的链接直接改成对的路径。退出码: 有坏链为 1。

用法: python3 scripts/check_links.py [--fix]
"""

from __future__ import annotations

import os
import re
import sys
from pathlib import Path

FIX = "--fix" in sys.argv
LINK = re.compile(r"\[([^\]]*)\]\(([^)\s]+)\)")


def candidates(file: Path, path: str) -> list[str]:
    """给一个指不到文件的路径列出可能的正确写法,按把握从高到低。"""
    out: list[str] = []
    p = path
    while p.startswith("../"):  # 少一级
        p = p[3:]
        out.append(p)
    up = file.parent
    for _ in range(6):  # 多一级,直到仓库根
        up = up.parent
        out.append(os.path.relpath(up / path, file.parent))
    volume = next((a for a in file.parents if a.parent.name == "tutorials" or a.name == "journey"), file.parent)
    hits = list(volume.rglob(Path(path).name))
    if len(hits) == 1:
        out.append(os.path.relpath(hits[0], file.parent))
    return out


def main() -> int:
    ok = fixed = broken = 0
    for file in sorted(Path("document").rglob("*.md")):
        lines = file.read_text(encoding="utf-8").split("\n")
        in_fence = False
        changed = False
        for n, line in enumerate(lines):
            if re.match(r"^\s*(```|~~~)", line):
                in_fence = not in_fence
                continue
            if in_fence:
                continue

            def sub(m: re.Match[str]) -> str:
                nonlocal ok, fixed, broken
                text, href = m.group(1), m.group(2)
                if re.match(r"^(https?:|mailto:|/|#)", href):
                    return m.group(0)
                path, _sep, hash_ = href.partition("#")
                target = Path(os.path.normpath(file.parent / path))
                if path.endswith("/") and (target / "index.md").is_file():
                    ok += 1
                    return m.group(0)
                if target.is_file():
                    ok += 1
                    return m.group(0)
                for cand in candidates(file, path):
                    if Path(os.path.normpath(file.parent / cand)).is_file():
                        if FIX:
                            fixed += 1
                            return f"[{text}]({cand}{hash_})"
                        print(f"FIXABLE {file}:{n + 1}: {href} -> {cand}")
                        fixed += 1
                        return m.group(0)
                broken += 1
                print(f"BROKEN  {file}:{n + 1}: {href}")
                return m.group(0)

            new = LINK.sub(sub, line)
            if new != line:
                lines[n] = new
                changed = True
        if changed:
            file.write_text("\n".join(lines), encoding="utf-8")
    print(f"links ok={ok} fixable={fixed}{' (fixed)' if FIX else ''} broken={broken}")
    return 1 if broken else 0


if __name__ == "__main__":
    raise SystemExit(main())
