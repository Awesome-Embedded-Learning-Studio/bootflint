#!/usr/bin/env sh
# QEMU 冒烟自检:起 mps2-an385,看串口里有没有出现固件的那一行问候。
#
# 用法: scripts/qemu-smoke.sh build/bootflint.elf
#
# 固件打完招呼就停在死循环里,QEMU 不会自己退出,所以这里用 timeout 到点收掉它。
# 判定只看输出里有没有那一行,不看 QEMU 的退出码。

set -eu

expected='bootflint v0 · hello from QEMU mps2-an385'
elf="${1:?用法: scripts/qemu-smoke.sh <bootflint.elf 的路径>}"

log="$(mktemp)"
trap 'rm -f "$log"' EXIT

timeout 10 qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic -kernel "$elf" \
    >"$log" 2>&1 </dev/null || true

# QEMU 的串口输出可能夹带终端控制字符,所以 grep 加 -a 按文本处理
if grep -a -q -F "$expected" "$log"; then
    printf 'PASS: %s\n' "$expected"
else
    printf 'FAIL: 没等到这一行: %s\nQEMU 的输出如下:\n' "$expected" >&2
    cat "$log" >&2
    exit 1
fi
