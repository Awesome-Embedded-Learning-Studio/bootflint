---
title: "教程"
description: "六册教程的入口。一册总纲沿着启动链讲原理和读法，五册分别读 MCUboot、FreeRTOS-Kernel、RT-Thread、U-Boot 和 GRUB 的源码。"
---

# 教程

教程一共六册。总纲按十条链段讲启动的原理和读法，后面五册各读一个开源项目的源码。五册都停在一个固定的提交上，各篇开头的 platform 字写着读的是哪个提交，正文里的行号都对着它。咱们可以顺着总纲第十编的接续接到某一册，也可以直接从下表挑一册。

| 册 | 读什么 | 篇数 |
|----|--------|------|
| [启动原理与源码读法](vol0-fundamentals/) | 十条链段，从复位讲到交给应用，每一步拿 bootflint、RT-Thread、U-Boot、GRUB、MCUboot 的源码对照 | 54 |
| [MCUboot 源码册](vol1-mcuboot/) | 镜像格式、flash 分区与槽位、启动决策、校验、换版与恢复、串口救援、移植层、测试与对照 | 59 |
| [FreeRTOS-Kernel 源码册](vol2-freertos-kernel/) | 启动程序交接之后内核这一侧：移植层、调度器启动、任务切换、tick 与延时、队列与信号量、堆、TrustZone | 59 |
| [RT-Thread 源码册](vol3-rt-thread/) | Blue Pill 最小集上的启动链、板级时钟、自动初始化、设备框架、线程调度，与 bootloader 的交接，QEMU 的边界与对照 | 70 |
| [U-Boot 源码册](vol4-uboot/) | 主线板 qemu_arm64_defconfig，从第一条指令读到 main_loop、驱动模型、存储、环境变量、标准启动、镜像与 FIT，交给内核，升级与救援，测试与对照 | 82 |
| [GRUB 源码册](vol5-grub/) | 主线平台 arm64-efi，从手册骨架读到装载 Linux、安全与调试，最后一编拿 bootflint 对照 | 68 |

每册的入口页列着该册的全部篇目，按编分组。
