#!/usr/bin/env python3
"""重写 document/tutorials/<册>/index.md 里的篇目表格。

各册 index.md 的说明文字是手写的,只有两个标记之间的部分归这个脚本管:
    <!-- gen:index:start -->
    <!-- gen:index:end -->
脚本按编目录的顺序,给每一编写一行 "## 编X 名称(`目录/`)" 标题和一张表,
篇的标题从各篇 frontmatter 的 title 里取。编的名字写在下面的 PART_NAMES,
新加一编时在这里补一行。用法: python3 scripts/gen_volume_index.py [册目录名 ...]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TUTORIALS = ROOT / "document" / "tutorials"
START = "<!-- gen:index:start -->"
END = "<!-- gen:index:end -->"
CN_DIGITS = "零一二三四五六七八九十"

PART_NAMES: dict[str, dict[str, str]] = {
    "vol1-mcuboot": {
        "01-reading-basics": "读法基础",
        "02-image-format": "镜像格式",
        "03-flash-map-and-slots": "flash 分区与槽位",
        "04-boot-decision": "启动决策",
        "05-validation": "镜像校验",
        "06-swap-and-recovery": "交换与恢复",
        "07-other-upgrade-modes": "其他升级模式",
        "08-serial-recovery-and-porting": "串口恢复与移植",
        "09-testing-and-comparison": "测试与对照",
    },
    "vol2-freertos-kernel": {
        "01-locating-baseline": "仓库、版本与配置的基线",
        "02-handoff-seam": "与启动程序的交接",
        "03-port-layer": "移植层",
        "04-scheduler-start": "调度器启动",
        "05-tasks-switching": "任务与切换",
        "06-tick-delay": "tick 与延时",
        "07-queue-semaphore": "队列与信号量",
        "08-memory-heap": "内存与堆",
        "09-trustzone": "TrustZone",
        "10-debug-verify": "调试与验证",
    },
    "vol3-rt-thread": {
        "01-reading-baseline": "文档地图与构建入口",
        "02-startup-chain": "启动链",
        "03-board-clock": "板级与时钟",
        "04-auto-init": "自动初始化",
        "05-device-framework": "设备框架",
        "06-serial-console": "串口与控制台",
        "07-thread-sched": "线程与调度",
        "08-memory": "内存",
        "09-ipc-timer": "定时器与 IPC",
        "10-handoff": "与 bootloader 的交接",
        "11-qemu-boundary": "QEMU 的边界与对照",
    },
    "vol4-uboot": {
        "01-reading-baseline": "主线板与读法约定",
        "02-reset-to-proper": "从复位到 SPL",
        "03-board-init-f": "board_init_f",
        "04-board-init-r": "board_init_r 与 main_loop",
        "05-driver-model": "驱动模型",
        "06-storage": "存储",
        "07-env": "环境变量",
        "08-standard-boot": "标准启动",
        "09-image": "镜像与 FIT",
        "10-handoff": "交给内核",
        "11-update-rescue": "升级与救援",
        "12-test-compare": "测试与对照",
    },
    "vol5-grub": {
        "01-reading-baseline": "手册、镜像与构建的读法",
        "02-firmware-to-core": "从固件到 core",
        "03-kern-abstractions": "kern 层的抽象",
        "04-disk-partition-fs": "磁盘、分区与文件系统",
        "05-config-script": "配置脚本",
        "06-entry-selection": "启动项选择",
        "07-linux-loading": "装载 Linux",
        "08-chainloader-formats": "chainloader 与其他格式",
        "09-security": "安全",
        "10-debug-test": "调试与测试",
        "11-bootflint-comparison": "与 bootflint 对照",
    },
}


def cn_number(n: int) -> str:
    if n <= 10:
        return CN_DIGITS[n]
    if n < 20:
        return "十" + CN_DIGITS[n - 10]
    return CN_DIGITS[n // 10] + "十" + (CN_DIGITS[n % 10] if n % 10 else "")


def frontmatter(path: Path) -> dict[str, str]:
    text = path.read_text(encoding="utf-8")
    m = re.match(r"^---\r?\n(.*?)\r?\n---", text, re.S)
    out: dict[str, str] = {}
    if not m:
        return out
    for line in m.group(1).splitlines():
        kv = re.match(r"^([A-Za-z_][\w-]*):\s*(.*)$", line)
        if kv:
            out[kv.group(1)] = kv.group(2).strip()
    return out


def unquote(s: str) -> str:
    m = re.match(r"""^(["'])(.*)\1$""", s)
    return m.group(2) if m else s


def chapter_title(path: Path) -> tuple[str, str]:
    """返回 (篇号, 标题)。篇号是 title 里 "1.1 · " 那一段,没有就留空。"""
    fm = frontmatter(path)
    title = unquote(fm.get("title", ""))
    if not title:
        h1 = re.search(r"^#\s+(.+)$", path.read_text(encoding="utf-8"), re.M)
        title = h1.group(1).strip() if h1 else path.stem
    m = re.match(r"^(\d+(?:\.\d+)?)\s*·\s*(.*)$", title)
    return (m.group(1), m.group(2)) if m else ("", title)


def chapter_order(path: Path) -> tuple[float, str]:
    order = frontmatter(path).get("order", "")
    try:
        return (float(order), path.name)
    except ValueError:
        return (float("inf"), path.name)


def tables_for(volume: Path, names: dict[str, str]) -> str:
    parts = sorted(d for d in volume.iterdir() if d.is_dir() and not d.name.startswith("."))
    missing = [p.name for p in parts if p.name not in names]
    if missing:
        print(f"警告: {volume.name} 的这些编在 PART_NAMES 里没有名字,先用目录名: {missing}", file=sys.stderr)

    blocks: list[str] = []
    for i, part in enumerate(parts, 1):
        rows = []
        chapters = sorted((f for f in part.glob("*.md") if f.name != "index.md"), key=chapter_order)
        for f in chapters:
            num, title = chapter_title(f)
            rows.append(f"| {num} | [{title.replace('|', '\\|')}]({part.name}/{f.name}) |")
        blocks.append(
            f"## 编{cn_number(i)} {names.get(part.name, part.name)}（`{part.name}/`）\n\n"
            "| 篇 | 标题 |\n|----|------|\n" + "\n".join(rows)
        )
    return "\n\n".join(blocks) + "\n"


def main(argv: list[str]) -> int:
    volumes = argv or sorted(PART_NAMES)
    status = 0
    for name in volumes:
        index = TUTORIALS / name / "index.md"
        if not index.exists():
            print(f"跳过: {index} 不存在", file=sys.stderr)
            status = 1
            continue
        text = index.read_text(encoding="utf-8")
        body = tables_for(TUTORIALS / name, PART_NAMES.get(name, {}))
        if START in text and END in text:
            head, rest = text.split(START, 1)
            _, tail = rest.split(END, 1)
            new = f"{head}{START}\n{body}{END}{tail}"
        else:
            new = f"{text.rstrip()}\n\n{START}\n{body}{END}\n"
        if new != text:
            index.write_text(new, encoding="utf-8")
            print(f"已更新 {index.relative_to(ROOT)}")
        else:
            print(f"无变化 {index.relative_to(ROOT)}")
    return status


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
