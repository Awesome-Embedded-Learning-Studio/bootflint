---
title: "GRUB 源码册"
description: "GRUB 源码册的入口。十一编 68 篇，主线平台是 arm64-efi，从手册骨架读到安全与调试，最后一编拿 bootflint 跟 GRUB 对照，各篇的行号都对着提交 b07cc37ca64f。"
---

# GRUB 源码册

本册读的是 GNU GRUB，主线平台是 arm64-efi，i386-pc 只在对照的时候出场。前十编读的都是 GRUB 自己：手册与镜像的骨架、从固件到 core 的装配线、kern 层的抽象、磁盘分区与文件系统、配置脚本、启动项选择、装载 Linux、chainloader、安全，再到调试与测试。第十一编换参照系，坐到对面来的是咱们仓库自己的 bootflint，五篇各对一处。全册十一编 68 篇，各篇写的行号都对着提交 `b07cc37ca64f`。

读这一册用不着编译过 GRUB，手边备一份固定提交的源码工作副本，能翻文件、能检索就够了，[第一篇](01-reading-baseline/1-1.md)里是这么交代的。configure 与 make 咱们都没有跑过，下面引用的一切都是读出来的，凡是要见到运行结果才可靠的地方，各篇写“需另行准备环境”。咱们按编顺着读是一条线，从下表挑某一编单独看也行。

<!-- gen:index:start -->
## 编一 手册、镜像与构建的读法（`01-reading-baseline/`）

| 篇 | 标题 |
|----|------|
| 1.1 | [手册的骨架：十六章怎么排](01-reading-baseline/1-1.md) |
| 1.2 | [开发者手册的代码地图](01-reading-baseline/1-2.md) |
| 1.3 | [镜像不是一块：boot、kernel、core 与 mod](01-reading-baseline/1-3.md) |
| 1.4 | [核心镜像的体积从哪里来](01-reading-baseline/1-4.md) |
| 1.5 | [平台清单：arm64-efi 与 i386-pc 的分岔](01-reading-baseline/1-5.md) |
| 1.6 | [构建系统：.def 文件与 gentpl.py](01-reading-baseline/1-6.md) |

## 编二 从固件到 core（`02-firmware-to-core/`）

| 篇 | 标题 |
|----|------|
| 2.1 | [arm64 的第一条指令](02-firmware-to-core/2-1.md) |
| 2.2 | [grub_main：一条固定顺序的装配线](02-firmware-to-core/2-2.md) |
| 2.3 | [grub_machine_init 与 grub_efi_init](02-firmware-to-core/2-3.md) |
| 2.4 | [mods 段：模块不是从文件系统里来的](02-firmware-to-core/2-4.md) |
| 2.5 | [ELF 模块装载的七道工序](02-firmware-to-core/2-5.md) |
| 2.6 | [落到 rescue：normal 失败之后](02-firmware-to-core/2-6.md) |

## 编三 kern 层的抽象（`03-kern-abstractions/`）

| 篇 | 标题 |
|----|------|
| 3.1 | [堆：从固件内存到 grub_malloc](03-kern-abstractions/3-1.md) |
| 3.2 | [设备与磁盘：两个 open 的分工](03-kern-abstractions/3-2.md) |
| 3.3 | [一次读扇区要过几层](03-kern-abstractions/3-3.md) |
| 3.4 | [文件打开：从名字到文件系统](03-kern-abstractions/3-4.md) |
| 3.5 | [错误模型：grub_errno 与错误栈](03-kern-abstractions/3-5.md) |
| 3.6 | [终端：注册表与取键](03-kern-abstractions/3-6.md) |

## 编四 磁盘、分区与文件系统（`04-disk-partition-fs/`）

| 篇 | 标题 |
|----|------|
| 4.1 | [efidisk 怎样把句柄变成 hd0](04-disk-partition-fs/4-1.md) |
| 4.2 | [EFI 块读写：扇区与字节的换算](04-disk-partition-fs/4-2.md) |
| 4.3 | [分区表：msdos 与 gpt 的共同接口](04-disk-partition-fs/4-3.md) |
| 4.4 | [ext2/ext4：从 superblock 到 inode](04-disk-partition-fs/4-4.md) |
| 4.5 | [FAT/exFAT：BPB 与簇链](04-disk-partition-fs/4-5.md) |
| 4.6 | [路径语法与块列表](04-disk-partition-fs/4-6.md) |

## 编五 配置脚本（`05-config-script/`）

| 篇 | 标题 |
|----|------|
| 5.1 | [读 grub.cfg：逐行解析](05-config-script/5-1.md) |
| 5.2 | [menuentry：一段脚本变成一个菜单项](05-config-script/5-2.md) |
| 5.3 | [词法与语法：GRUB 脚本的边界](05-config-script/5-3.md) |
| 5.4 | [执行器：cmdline、作用域与 setparams](05-config-script/5-4.md) |
| 5.5 | [函数与变量](05-config-script/5-5.md) |
| 5.6 | [上下文：submenu 与 export](05-config-script/5-6.md) |
| 5.7 | [环境块：跨重启记下一件事](05-config-script/5-7.md) |

## 编六 启动项选择（`06-entry-selection/`）

| 篇 | 标题 |
|----|------|
| 6.1 | [default 与 chosen 的语义](06-entry-selection/6-1.md) |
| 6.2 | [从名字到序号](06-entry-selection/6-2.md) |
| 6.3 | [超时与 timeout_style](06-entry-selection/6-3.md) |
| 6.4 | [菜单绘制与按键](06-entry-selection/6-4.md) |
| 6.5 | [fallback：失败之后试下一个](06-entry-selection/6-5.md) |
| 6.6 | [saved default：不在 C 里的一段脚本](06-entry-selection/6-6.md) |

## 编七 装载 Linux（`07-linux-loading/`）

| 篇 | 标题 |
|----|------|
| 7.1 | [两条交接协议：一个模块名，两种实现](07-linux-loading/7-1.md) |
| 7.2 | [i386：验 bzImage 的头](07-linux-loading/7-2.md) |
| 7.3 | [boot_params 与内存摆放](07-linux-loading/7-3.md) |
| 7.4 | [跳进 32 位](07-linux-loading/7-4.md) |
| 7.5 | [arm64：读 PE 头，不读 bzImage](07-linux-loading/7-5.md) |
| 7.6 | [设备树：传给内核的那块内存](07-linux-loading/7-6.md) |
| 7.7 | [LoadImage 与 StartImage](07-linux-loading/7-7.md) |

## 编八 chainloader 与其他格式（`08-chainloader-formats/`）

| 篇 | 标题 |
|----|------|
| 8.1 | [chainloader：把一个 EFI 程序交给固件](08-chainloader-formats/8-1.md) |
| 8.2 | [chainloader 的启动与返回](08-chainloader-formats/8-2.md) |
| 8.3 | [multiboot 与 multiboot2](08-chainloader-formats/8-3.md) |
| 8.4 | [其他 loader：只读注册表](08-chainloader-formats/8-4.md) |
| 8.5 | [EFI application 与 shim 的接口](08-chainloader-formats/8-5.md) |

## 编九 安全（`09-security/`）

| 篇 | 标题 |
|----|------|
| 9.1 | [verifiers：文件打开时插入的一道检查](09-security/9-1.md) |
| 9.2 | [PGP：分离签名](09-security/9-2.md) |
| 9.3 | [appended signature](09-security/9-3.md) |
| 9.4 | [Secure Boot 与 shim_lock](09-security/9-4.md) |
| 9.5 | [lockdown：安全启动之后还能做什么](09-security/9-5.md) |
| 9.6 | [cryptodisk 与 LUKS](09-security/9-6.md) |
| 9.7 | [认证与 superusers](09-security/9-7.md) |

## 编十 调试与测试（`10-debug-test/`）

| 篇 | 标题 |
|----|------|
| 10.1 | [grub-emu：把 GRUB 当普通程序跑](10-debug-test/10-1.md) |
| 10.2 | [grub-shell：QEMU 里跑一段脚本](10-debug-test/10-2.md) |
| 10.3 | [脚本测试：与 bash 对照](10-debug-test/10-3.md) |
| 10.4 | [文件系统测试](10-debug-test/10-4.md) |
| 10.5 | [单元测试](10-debug-test/10-5.md) |
| 10.6 | [错误信息与 rescue](10-debug-test/10-6.md) |
| 10.7 | [gdb 与调试符号](10-debug-test/10-7.md) |

## 编十一 与 bootflint 对照（`11-bootflint-comparison/`）

| 篇 | 标题 |
|----|------|
| 11.1 | [模块边界](11-bootflint-comparison/11-1.md) |
| 11.2 | [磁盘与文件抽象](11-bootflint-comparison/11-2.md) |
| 11.3 | [配置与菜单](11-bootflint-comparison/11-3.md) |
| 11.4 | [Linux 交接](11-bootflint-comparison/11-4.md) |
| 11.5 | [验证与安全](11-bootflint-comparison/11-5.md) |
<!-- gen:index:end -->
