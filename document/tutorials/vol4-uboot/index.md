---
title: "U-Boot 源码册"
description: "U-Boot 源码册的入口。十二编 82 篇，主线板是 qemu_arm64_defconfig，从第一条指令读到把控制交给内核，各篇的行号都对着提交 40bafcab3bea。"
---

# U-Boot 源码册

本册读的是 U-Boot，主线板咱们定成 `qemu_arm64_defconfig`，它对应的是 ARM64 的 QEMU virt 机器，U-Boot 从 0x0 的模拟 flash 起跑。动线从第一条指令起步，咱们沿 initcall 序列往前走，`board_init_f`、`board_init_r` 与 `main_loop` 依次铺开，中间的驱动、存储、环境变量与启动流程由后面各编接上，再往后是镜像与 FIT、交给内核的那条路、升级与救援，最后一编是 sandbox 与 pytest 的测试面，外加跟 bootflint 的对照。全册十二编 82 篇，各篇写的行号都对着提交 `40bafcab3bea`。

手边要备的东西[第一篇](01-reading-baseline/1-1.md)里说了：一份 u-boot 的工作副本，终端里能跑 `grep` 与 `read` 就够了，不需要提前读过 U-Boot 的任何文档。到第一篇为止咱们连一次构建、一次运行都没做过，配置这一侧多用 `qemu_arm64_defconfig` 生成了 `.config` 做证，下面引用的都是从源码和这份 `.config` 里读出来的。咱们按编顺着读是一条线，从下表挑某一编单独看也行。

<!-- gen:index:start -->
## 编一 主线板与读法约定（`01-reading-baseline/`）

| 篇 | 标题 |
|----|------|
| 1.1 | [主线板：QEMU virt 交给 U-Boot 的是什么](01-reading-baseline/1-1.md) |
| 1.2 | [配置逐项：有 AHCI 与 9p，没有 MMC](01-reading-baseline/1-2.md) |
| 1.3 | [文档地图：用户手册与开发手册各管什么](01-reading-baseline/1-3.md) |
| 1.4 | [仓库地形：从 _start 到 kernel 的一条线](01-reading-baseline/1-4.md) |
| 1.5 | [sandbox：没有板子时怎么读](01-reading-baseline/1-5.md) |
| 1.6 | [读法约定：提交、配置、行号](01-reading-baseline/1-6.md) |

## 编二 从复位到 SPL（`02-reset-to-proper/`）

| 篇 | 标题 |
|----|------|
| 2.1 | [第一条指令：_start 与 reset](02-reset-to-proper/2-1.md) |
| 2.2 | [_main 的七步](02-reset-to-proper/2-2.md) |
| 2.3 | [第一段栈与 gd](02-reset-to-proper/2-3.md) |
| 2.4 | [调试串口：console 之前先有输出](02-reset-to-proper/2-4.md) |
| 2.5 | [SPL 公共层：spl_init 与 boot_from_devices](02-reset-to-proper/2-5.md) |
| 2.6 | [装载样本：NOR 与 MMC，不碰主线板](02-reset-to-proper/2-6.md) |

## 编三 board_init_f（`03-board-init-f/`）

| 篇 | 标题 |
|----|------|
| 3.1 | [initcall_run_f 的清单怎么读](03-board-init-f/3-1.md) |
| 3.2 | [早期内存：dram_init 与 banksize](03-board-init-f/3-2.md) |
| 3.3 | [搬迁地址：setup_dest_addr 与 get_mem_top](03-board-init-f/3-3.md) |
| 3.4 | [从顶向下预留：reserve_uboot 到 reserve_stacks](03-board-init-f/3-4.md) |
| 3.5 | [gd 的生命周期](03-board-init-f/3-5.md) |
| 3.6 | [串口与 console 在 board_init_f 里怎么活过来](03-board-init-f/3-6.md) |
| 3.7 | [setup_reloc 与 reloc_off](03-board-init-f/3-7.md) |

## 编四 board_init_r 与 main_loop（`04-board-init-r/`）

| 篇 | 标题 |
|----|------|
| 4.1 | [initcall_run_r 的顺序](04-board-init-r/4-1.md) |
| 4.2 | [搬完之后的修复：initr_reloc 与 initr_malloc](04-board-init-r/4-2.md) |
| 4.3 | [Flash 探测：initr_flash](04-board-init-r/4-3.md) |
| 4.4 | [main_loop 的每一步](04-board-init-r/4-4.md) |
| 4.5 | [autoboot：倒计时怎么被停下](04-board-init-r/4-5.md) |
| 4.6 | [命令行兜底与 panic](04-board-init-r/4-6.md) |

## 编五 驱动模型（`05-driver-model/`）

| 篇 | 标题 |
|----|------|
| 5.1 | [dm_init：根设备从哪来](05-driver-model/5-1.md) |
| 5.2 | [dm_init_and_scan 与 dm_scan](05-driver-model/5-2.md) |
| 5.3 | [lists_bind_fdt：compatible 怎么匹配](05-driver-model/5-3.md) |
| 5.4 | [device_probe 的六道关](05-driver-model/5-4.md) |
| 5.5 | [uclass 查找与 probe](05-driver-model/5-5.md) |
| 5.6 | [设备树两种形态：flat 与 livetree](05-driver-model/5-6.md) |
| 5.7 | [调试 DM：dm tree 与 -T](05-driver-model/5-7.md) |

## 编六 存储（`06-storage/`）

| 篇 | 标题 |
|----|------|
| 6.1 | [块设备 uclass：blk_desc 与 blk_get_device](06-storage/6-1.md) |
| 6.2 | [AHCI 探测：PCI BAR 到 SCSI 设备](06-storage/6-2.md) |
| 6.3 | [SCSI 扫描与每块盘一个 bootdev](06-storage/6-3.md) |
| 6.4 | [virtio-blk：另一条 PCI 存储路径](06-storage/6-4.md) |
| 6.5 | [分区：part_init 怎样猜表](06-storage/6-5.md) |
| 6.6 | [FAT：从分区读一个文件](06-storage/6-6.md) |
| 6.7 | [ext4 与 fs 分发层](06-storage/6-7.md) |
| 6.8 | [9p：没有块设备也能读文件](06-storage/6-8.md) |

## 编七 环境变量（`07-env/`）

| 篇 | 标题 |
|----|------|
| 7.1 | [env 的三层：驱动、后端、位置](07-env/7-1.md) |
| 7.2 | [flash 后端在 qemu 的落点](07-env/7-2.md) |
| 7.3 | [坏 CRC 与默认环境](07-env/7-3.md) |
| 7.4 | [env 命令与启动变量](07-env/7-4.md) |
| 7.5 | [qemu-arm.env：默认变量从哪编进来](07-env/7-5.md) |
| 7.6 | [环境变量在启动链里的作用清单](07-env/7-6.md) |

## 编八 标准启动（`08-standard-boot/`）

| 篇 | 标题 |
|----|------|
| 8.1 | [bootstd 设备与 bootmeth 设备从哪来](08-standard-boot/8-1.md) |
| 8.2 | [bootflow 扫描的三层循环](08-standard-boot/8-2.md) |
| 8.3 | [bootdev：每块盘一个 hunter](08-standard-boot/8-3.md) |
| 8.4 | [bootdev_find_in_blk：分区、文件系统、文件](08-standard-boot/8-4.md) |
| 8.5 | [bootmeth 调度：顺序与全局方法](08-standard-boot/8-5.md) |
| 8.6 | [extlinux：解析、选择、启动](08-standard-boot/8-6.md) |
| 8.7 | [script 与 BLS：两条旁路](08-standard-boot/8-7.md) |
| 8.8 | [EFI bootmeth：找到 .efi 并交给 loader](08-standard-boot/8-8.md) |

## 编九 镜像与 FIT（`09-image/`）

| 篇 | 标题 |
|----|------|
| 9.1 | [先认头：genimg_get_format 与 boot_get_kernel](09-image/9-1.md) |
| 9.2 | [FIT 结构：images 与 configurations](09-image/9-2.md) |
| 9.3 | [选配置：fit_conf_get_node 与 best match](09-image/9-3.md) |
| 9.4 | [装载子图：fit_image_load](09-image/9-4.md) |
| 9.5 | [验签：配置签名与子图验签](09-image/9-5.md) |
| 9.6 | [公钥放在哪：控制 FDT 的 /signature](09-image/9-6.md) |
| 9.7 | [失败路径：坏 FIT、坏哈希、配置不符](09-image/9-7.md) |

## 编十 交给内核（`10-handoff/`）

| 篇 | 标题 |
|----|------|
| 10.1 | [booti 的全流程](10-handoff/10-1.md) |
| 10.2 | [bootm 状态机](10-handoff/10-2.md) |
| 10.3 | [boot_get_kernel：三种格式怎么分流](10-handoff/10-3.md) |
| 10.4 | [装载与解压：bootm_load_os](10-handoff/10-4.md) |
| 10.5 | [FDT 搬迁与 fixup](10-handoff/10-5.md) |
| 10.6 | [ARM64 最后一条指令](10-handoff/10-6.md) |
| 10.7 | [bootefi：从命令到 EFI 入口](10-handoff/10-7.md) |
| 10.8 | [GRUB 接手前的状态：ExitBootServices 与 StartImage](10-handoff/10-8.md) |

## 编十一 升级与救援（`11-update-rescue/`）

| 篇 | 标题 |
|----|------|
| 11.1 | [DFU 的配置模型](11-update-rescue/11-1.md) |
| 11.2 | [DFU 写入路径](11-update-rescue/11-2.md) |
| 11.3 | [capsule-on-disk：目录、扫描、顺序](11-update-rescue/11-3.md) |
| 11.4 | [FWU：bank、metadata、trial state](11-update-rescue/11-4.md) |
| 11.5 | [FWU 与 capsule 的接口](11-update-rescue/11-5.md) |
| 11.6 | [更新失败时怎么保命](11-update-rescue/11-6.md) |

## 编十二 测试与对照（`12-test-compare/`）

| 篇 | 标题 |
|----|------|
| 12.1 | [sandbox 的 main 与 board_init_f/r](12-test-compare/12-1.md) |
| 12.2 | [ut bootstd 的测试组织](12-test-compare/12-2.md) |
| 12.3 | [pytest 怎么调 C 单测](12-test-compare/12-3.md) |
| 12.4 | [SPL 测试与 sandbox_spl](12-test-compare/12-4.md) |
| 12.5 | [FIT 与 EFI 的 pytest 面](12-test-compare/12-5.md) |
| 12.6 | [与 bootflint 的对照：哪一层能借](12-test-compare/12-6.md) |
| 12.7 | [读完之后的自检清单](12-test-compare/12-7.md) |
<!-- gen:index:end -->
