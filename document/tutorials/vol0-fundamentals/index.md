---
title: "启动原理与源码读法"
description: "总纲的入口。本册按十条链段讲启动，跟着 bootflint 与 RT-Thread 的源码走主线，U-Boot、GRUB、MCUboot 在同样的位置各走一遍，全册 54 篇。"
---

# 裸机启动与固件：从复位到第一行日志

本册按十条链段的顺序讲启动：每条链段拆成几篇，跟着两条腿的源码走——Cortex-M 上的 bootflint 与 RT-Thread 是主线，U-Boot、GRUB、MCUboot 在同样的位置各走一遍。全册 54 篇，按编读下去就是一条完整的启动链；也可以从目录挑某一编单独看。

各篇的源码行号锚定在固定的上游提交上（U-Boot、MCUboot、GRUB、RT-Thread、FreeRTOS-Kernel 的提交号在各篇 frontmatter 交底），bootflint 的工作副本停在 2026-12-01。

---

## 编一 启动总图与读法（`01-boot-map/`，beginner）

| 篇 | 标题 |
|----|------|
| 01 | [从复位到首个任务或内核入口：一条启动链怎么划段](01-boot-map/01-splitting-the-boot-chain.md) |
| 02 | [芯片固件、启动程序和应用各管什么](01-boot-map/02-who-owns-what.md) |
| 03 | [对照 Cortex-M、U-Boot 直启 Linux 与 UEFI 启动 GRUB](01-boot-map/03-three-boot-chains.md) |
| 04 | [读前怎么选定源码版本、目标机器和构建配置](01-boot-map/04-picking-source-version-and-config.md) |

## 编二 复位、取指和最早可用的内存（`02-reset-and-early-memory/`，beginner）

| 篇 | 标题 |
|----|------|
| 05 | [上电、软件复位与看门狗复位：哪些状态需要重新查](02-reset-and-early-memory/05-reset-causes.md) |
| 06 | [Cortex-M 的复位向量、入口地址和初始栈指针](02-reset-and-early-memory/06-reset-vector-and-initial-sp.md) |
| 07 | [片内启动 ROM、传统 BIOS 与 UEFI 固件怎样选下一段](02-reset-and-early-memory/07-how-firmware-picks-the-next-stage.md) |
| 08 | [看懂早期内存图：程序、栈和外设寄存器各在哪](02-reset-and-early-memory/08-early-memory-map.md) |

## 编三 从汇编入口到 C 与 C++（`03-from-asm-to-c-and-cpp/`，intermediate）

| 篇 | 标题 |
|----|------|
| 09 | [汇编怎样进第一个 C 函数：栈何时可用，调用要满足什么条件](03-from-asm-to-c-and-cpp/09-entering-the-first-c-function.md) |
| 10 | [从链接脚本找入口、装载地址和运行地址](03-from-asm-to-c-and-cpp/10-linker-script-entry-and-addresses.md) |
| 11 | [启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](03-from-asm-to-c-and-cpp/11-data-copy-and-bss-zero.md) |
| 12 | [裸机 C++ 的全局对象何时构造，需要哪些运行时支持](03-from-asm-to-c-and-cpp/12-cpp-global-constructors.md) |
| 13 | [外部内存就绪以后，栈、全局数据和程序本身什么时候要搬](03-from-asm-to-c-and-cpp/13-relocation-after-ram-ready.md) |

## 编四 硬件与驱动初始化（`04-hardware-and-driver-init/`，intermediate）

| 篇 | 标题 |
|----|------|
| 14 | [外设从不可用到可访问：电源、时钟、复位与引脚复用](04-hardware-and-driver-init/14-peripheral-becomes-accessible.md) |
| 15 | [外部 DRAM 怎么带起来：内存控制器配置与读写训练](04-hardware-and-driver-init/15-bring-up-dram.md) |
| 16 | [早期串口和计时器：第一行日志、延时与超时靠什么](04-hardware-and-driver-init/16-early-uart-and-timer.md) |
| 17 | [轮询、中断控制器和看门狗分别什么时候启用](04-hardware-and-driver-init/17-polling-nvic-watchdog.md) |
| 18 | [从总线到启动介质：跟一次 SD/eMMC 或 SPI Flash 初始化](04-hardware-and-driver-init/18-sd-emmc-spi-flash-init.md) |
| 19 | [板级代码和设备树：启动程序怎么知道板上有什么](04-hardware-and-driver-init/19-board-code-and-device-tree.md) |
| 20 | [U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备](04-hardware-and-driver-init/20-u-boot-bind-and-probe.md) |
| 21 | [哪些设备由自己初始化，哪些可以沿用固件提供的读写服务](04-hardware-and-driver-init/21-own-drivers-or-firmware-services.md) |

## 编五 从介质读镜像，再把它装到能运行的位置（`05-loading-images/`，advanced）

| 篇 | 标题 |
|----|------|
| 22 | [裸 Flash 怎么找镜像：固定地址、分区和存放镜像的槽位](05-loading-images/22-finding-images-on-flash.md) |
| 23 | [从磁盘块到文件：设备、分区和文件系统分别做什么](05-loading-images/23-from-disk-blocks-to-files.md) |
| 24 | [镜像从串口或网络来时，怎样把传输和装载分开](05-loading-images/24-loading-over-serial-or-network.md) |
| 25 | [裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口](05-loading-images/25-binary-elf-and-pe-images.md) |
| 26 | [MCUboot 镜像头与 U-Boot FIT：怎么描述固件和附带的启动数据](05-loading-images/26-mcuboot-header-and-fit.md) |
| 27 | [原地执行、搬入内存或解压：怎样安排地址并避免覆盖](05-loading-images/27-xip-ram-load-and-decompress.md) |

## 编六 决定启动哪一份镜像（`06-choosing-an-image/`，advanced）

| 篇 | 标题 |
|----|------|
| 28 | [候选怎么来：固定槽、设备扫描与启动菜单](06-choosing-an-image/28-where-candidates-come-from.md) |
| 29 | [默认项、人工选择与备选项由谁决定](06-choosing-an-image/29-default-manual-and-fallback.md) |
| 30 | [长度、地址和平台匹配检查：什么样的镜像可以继续处理](06-choosing-an-image/30-image-sanity-checks.md) |
| 31 | [CRC、哈希和数字签名分别检查什么](06-choosing-an-image/31-crc-hash-signature.md) |
| 32 | [从信任的起点逐段验证，以及为什么还要记录实际启动的内容](06-choosing-an-image/32-chain-of-trust-and-boot-record.md) |

## 编七 交给应用或操作系统（`07-handing-over/`，advanced）

| 篇 | 标题 |
|----|------|
| 33 | [交接约定从哪里查：寄存器、执行权限、地址映射与内存归属](07-handing-over/33-handover-contracts.md) |
| 34 | [Cortex-M 怎样切换向量表和栈，再进入应用的启动代码](07-handing-over/34-cortex-m-jump-to-app.md) |
| 35 | [RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了](07-handing-over/35-rtos-first-task.md) |
| 36 | [U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](07-handing-over/36-u-boot-boots-arm64-linux.md) |
| 37 | [UEFI 怎样启动另一个加载器，固件启动服务由谁结束](07-handing-over/37-uefi-loads-another-loader.md) |
| 38 | [定时器、中断和设备的内存读写怎么停用或移交，缓存何时要处理](07-handing-over/38-stopping-timers-irq-dma-cache.md) |

## 编八 固件升级、掉电与救援（`08-update-power-loss-recovery/`，advanced）

| 篇 | 标题 |
|----|------|
| 39 | [收到镜像、写完镜像和同意启动新版为什么要分开](08-update-power-loss-recovery/39-receive-write-confirm.md) |
| 40 | [Flash 擦写的最小单位怎样影响布局和更新顺序](08-update-power-loss-recovery/40-flash-erase-units.md) |
| 41 | [单槽重刷与双槽换版各能提供什么保障](08-update-power-loss-recovery/41-single-slot-vs-dual-slot.md) |
| 42 | [更新到一半掉电，从哪里读出进度并判断下一步](08-update-power-loss-recovery/42-resuming-after-power-loss.md) |
| 43 | [试启动之后谁确认成功，新版卡住时怎么回到旧版](08-update-power-loss-recovery/43-confirm-or-roll-back.md) |
| 44 | [回到可用旧版与拒绝未经允许的降级有什么区别](08-update-power-loss-recovery/44-rollback-vs-anti-rollback.md) |
| 45 | [所有应用镜像都不可用时，还有哪一段能带设备进入救援](08-update-power-loss-recovery/45-last-resort-rescue.md) |

## 编九 核对代码、定位故障和验证结果（`09-verification-and-debug/`，intermediate）

| 篇 | 标题 |
|----|------|
| 46 | [怎样查清哪些代码真的编进了所选镜像](09-verification-and-debug/46-what-got-built-in.md) |
| 47 | [用 ELF、链接映射和反汇编核对入口与地址](09-verification-and-debug/47-elf-map-and-disassembly.md) |
| 48 | [第一行串口日志还没出来，怎样用 GDB 和异常状态定位](09-verification-and-debug/48-debug-before-first-log.md) |
| 49 | [QEMU、开发电脑上的 Flash 模型和实际开发板各能验证什么](09-verification-and-debug/49-qemu-vs-board.md) |
| 50 | [怎样用设备缺失、坏镜像和更新中断做回归用例](09-verification-and-debug/50-regression-cases.md) |
| 51 | [怎样量首行日志时间、启动总时长和内存占用](09-verification-and-debug/51-measuring-boot.md) |

## 编十 串读三条路径，接到三册源码讲解（`10-three-paths/`，intermediate）

| 篇 | 标题 |
|----|------|
| 52 | [接 RTOS 册：对照 MCUboot 如何选镜像，FreeRTOS 和 RT-Thread 如何接手](10-three-paths/52-into-the-rtos-book.md) |
| 53 | [接 U-Boot 册：从早期内存和驱动一路读到启动项被选中](10-three-paths/53-into-the-u-boot-book.md) |
| 54 | [接 GRUB 册：从 PC 固件或 U-Boot 的 bootefi 读到 Linux 入口](10-three-paths/54-into-the-grub-book.md) |
