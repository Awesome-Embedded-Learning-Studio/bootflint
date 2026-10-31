# magic 核对:BFLT 与 uClinux bFLT

> 背景:[image-format.md](image-format.md) 评审第 1 条(2026-10-21)。评审时提出
> uClinux 的 FLAT 格式 magic 与 bootflint 的大写 BFLT 只差首字节大小写,本文是
> 核对记录。

## 查到的事实

- uClinux FLAT 格式(无 MMU Linux 的可执行格式)的 magic 是四个 ASCII 字节
  "bFLT",即 0x62 0x46 0x4C 0x54,首字节小写 b。
- 该格式的头结构 `struct flat_hdr` 定义在 Linux 内核 `include/uapi/linux/flat.h`
  与 QEMU `linux-user/flat.h`;elf2flt 是产出该格式的主力工具。
- bootflint 的 magic "BFLT" 首字节 0x42,大写。四个字节里只有一个不同,但按原始
  字节比较,两个 magic 永远相等不了。
- 未检索到其他使用大写 BFLT 的主流格式(单轮检索,未做穷尽;即便真有,字节精确
  比较这一关也挡得住)。

## 为什么不构成冲突

- 字节级:magic 比较是字节精确比较,0x42 ≠ 0x62,bootflint 的 bootloader 永远
  不会认 bFLT 镜像,elf2flt 侧同理。
- 场景级:FLAT 是无 MMU Linux 的用户态可执行格式,bootflint 是 Cortex-M 固件
  镜像格式,两者不会出现在同一个解析器里。

## 决定

magic 维持 "BFLT"(42 46 4C 54)。本文件留档,固件侧 C 实现照 image-format.md
的字节表来,不因 bFLT 做任何规避。

## 出处

- uClinux flat file format(myembeddeddev,2010):
  http://myembeddeddev.blogspot.com/2010/02/uclinux-flat-file-format.html
- QEMU `linux-user/flat.h`(Bootlin Elixir):
  https://elixir.bootlin.com/qemu/v11.0.5/source/linux-user/flat.h
- elf2flt(uclinux-dev):https://github.com/uclinux-dev/elf2flt/blob/main/elf2flt.c
