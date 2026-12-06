#!/usr/bin/env python3
"""检查 document/ 里每篇开头的 frontmatter 能不能被 YAML 解析。

VitePress 构建时遇到解析不了的 frontmatter 会直接失败,这个脚本几秒钟就能把所有文件过一遍,
报告里带文件和行号。需要系统里有 PyYAML(python3 -c "import yaml")。退出码: 有错误为 1。

用法: python3 scripts/check_frontmatter.py
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

try:
    import yaml
except ImportError:
    print("需要 PyYAML: pip install pyyaml", file=sys.stderr)
    raise SystemExit(2)

FRONTMATTER = re.compile(r"^---\r?\n(.*?)\r?\n---", re.S)


def main() -> int:
    bad = total = 0
    for file in sorted(Path("document").rglob("*.md")):
        m = FRONTMATTER.match(file.read_text(encoding="utf-8"))
        if not m:
            continue
        total += 1
        try:
            yaml.safe_load(m.group(1))
        except yaml.YAMLError as e:
            bad += 1
            mark = getattr(e, "problem_mark", None)
            line = mark.line + 1 if mark else "?"
            print(f"{file}:{line}: {e}")
    print(f"frontmatter checked {total}, bad {bad}")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
