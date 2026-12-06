---
title: "RT-Thread 源码册"
description: "RT-Thread 源码册的入口。十一编 70 篇，从文档地图读到与 bootloader 的交接，最后交代 QEMU 的边界，各篇的行号都对着提交 b3e0697cd21d。"
---

# RT-Thread 源码册

本册读的是 RT-Thread，它是一个开源的实时操作系统，主线板是 Blue Pill。咱们从官方文档的地图起步，沿启动链读到板级时钟、自动初始化、设备框架、串口控制台、线程调度、内存、IPC 与定时器，IPC 说的是线程间通信。第十编核对 bootloader 把处理器交给内核那一刻的接缝，最后一编先交代 QEMU 能替这块板替到哪一步，再对照 bootflint，说清跟 MCUboot 册、FreeRTOS 册的接缝。全册十一编 70 篇，各篇写的行号都对着提交 `b3e0697cd21d`。

手边要备的东西[第一篇](01-reading-baseline/1-1.md)里说了：一份浅克隆的 RT-Thread 工作副本，浅克隆就是只拉了最近的历史，终端里能跑 `ls` 与 `grep` 就够了，不需要提前读过 RT-Thread 的任何文档。到第一篇为止咱们还没有构建过任何东西，各篇引用的都是读出来的。咱们按编顺着读是一条线，从下表挑某一编单独看也行。

<!-- gen:index:start -->
## 编一 文档地图与构建入口（`01-reading-baseline/`）

| 篇 | 标题 |
|----|------|
| 1.1 | [文档地图怎么走](01-reading-baseline/1-1.md) |
| 1.2 | [仓库地形与构建筛选](01-reading-baseline/1-2.md) |
| 1.3 | [Blue Pill 的最小集](01-reading-baseline/1-3.md) |
| 1.4 | [构建入口](01-reading-baseline/1-4.md) |
| 1.5 | [rtconfig.h 里与启动有关的开关](01-reading-baseline/1-5.md) |
| 1.6 | [固定提交与未拉的包](01-reading-baseline/1-6.md) |

## 编二 启动链（`02-startup-chain/`）

| 篇 | 标题 |
|----|------|
| 2.1 | [向量表：第一跳在哪](02-startup-chain/2-1.md) |
| 2.2 | [entry 的三个版本](02-startup-chain/2-2.md) |
| 2.3 | [rtthread_startup 的顺序](02-startup-chain/2-3.md) |
| 2.4 | [关中断为什么排在头一位](02-startup-chain/2-4.md) |
| 2.5 | [第一行字](02-startup-chain/2-5.md) |
| 2.6 | [main 线程被创建](02-startup-chain/2-6.md) |
| 2.7 | [最后一跳](02-startup-chain/2-7.md) |

## 编三 板级与时钟（`03-board-clock/`）

| 篇 | 标题 |
|----|------|
| 3.1 | [weak rt_hw_board_init 在哪](03-board-clock/3-1.md) |
| 3.2 | [board.c 只剩时钟](03-board-clock/3-2.md) |
| 3.3 | [HAL_Init 与 HAL_InitTick](03-board-clock/3-3.md) |
| 3.4 | [72MHz 怎么来的](03-board-clock/3-4.md) |
| 3.5 | [SysTick 怎么配](03-board-clock/3-5.md) |
| 3.6 | [一次 tick 做了什么](03-board-clock/3-6.md) |

## 编四 自动初始化（`04-auto-init/`）

| 篇 | 标题 |
|----|------|
| 4.1 | [INIT_EXPORT 造了什么](04-auto-init/4-1.md) |
| 4.2 | [链接脚本怎么收](04-auto-init/4-2.md) |
| 4.3 | [四个哨兵](04-auto-init/4-3.md) |
| 4.4 | [board init 循环](04-auto-init/4-4.md) |
| 4.5 | [components init 循环](04-auto-init/4-5.md) |
| 4.6 | [注释与代码的级别漂移](04-auto-init/4-6.md) |
| 4.7 | [串口初始化为什么没挂宏](04-auto-init/4-7.md) |

## 编五 设备框架（`05-device-framework/`）

| 篇 | 标题 |
|----|------|
| 5.1 | [设备也是内核对象](05-device-framework/5-1.md) |
| 5.2 | [注册与查找](05-device-framework/5-2.md) |
| 5.3 | [惰性初始化](05-device-framework/5-3.md) |
| 5.4 | [open 才真正配置硬件](05-device-framework/5-4.md) |
| 5.5 | [串口框架层补了什么](05-device-framework/5-5.md) |
| 5.6 | [STM32 驱动接进来](05-device-framework/5-6.md) |
| 5.7 | [serial_tty 为什么不在这块板上](05-device-framework/5-7.md) |

## 编六 串口与控制台（`06-serial-console/`）

| 篇 | 标题 |
|----|------|
| 6.1 | [注册循环](06-serial-console/6-1.md) |
| 6.2 | [静态表](06-serial-console/6-2.md) |
| 6.3 | [从 open 到 configure](06-serial-console/6-3.md) |
| 6.4 | [一次 write 的路径](06-serial-console/6-4.md) |
| 6.5 | [console 绑定](06-serial-console/6-5.md) |
| 6.6 | [第一个字符出去之前](06-serial-console/6-6.md) |

## 编七 线程与调度（`07-thread-sched/`）

| 篇 | 标题 |
|----|------|
| 7.1 | [线程控制块](07-thread-sched/7-1.md) |
| 7.2 | [线程初始化](07-thread-sched/7-2.md) |
| 7.3 | [第一帧](07-thread-sched/7-3.md) |
| 7.4 | [启动一个线程](07-thread-sched/7-4.md) |
| 7.5 | [选第一个](07-thread-sched/7-5.md) |
| 7.6 | [PendSV 搬运](07-thread-sched/7-6.md) |
| 7.7 | [为什么用 PendSV](07-thread-sched/7-7.md) |

## 编八 内存（`08-memory/`）

| 篇 | 标题 |
|----|------|
| 8.1 | [堆的边界](08-memory/8-1.md) |
| 8.2 | [堆用哪种算法](08-memory/8-2.md) |
| 8.3 | [小内存算法只是源码阅读](08-memory/8-3.md) |
| 8.4 | [mempool 在这块板上有没有用](08-memory/8-4.md) |
| 8.5 | [slab 没开](08-memory/8-5.md) |
| 8.6 | [main 线程的栈](08-memory/8-6.md) |

## 编九 定时器与 IPC（`09-ipc-timer/`）

| 篇 | 标题 |
|----|------|
| 9.1 | [定时器系统的空表](09-ipc-timer/9-1.md) |
| 9.2 | [每个线程自带一个定时器](09-ipc-timer/9-2.md) |
| 9.3 | [tick 里检查定时器](09-ipc-timer/9-3.md) |
| 9.4 | [软定时器线程](09-ipc-timer/9-4.md) |
| 9.5 | [IPC 在启动路径里出现了几次](09-ipc-timer/9-5.md) |

## 编十 与 bootloader 的交接（`10-handoff/`）

| 篇 | 标题 |
|----|------|
| 10.1 | [内存布局](10-handoff/10-1.md) |
| 10.2 | [入口符号](10-handoff/10-2.md) |
| 10.3 | [系统栈](10-handoff/10-3.md) |
| 10.4 | [MSP 到 PSP](10-handoff/10-4.md) |
| 10.5 | [bootloader 兼容](10-handoff/10-5.md) |
| 10.6 | [entry 与 bl main 补丁](10-handoff/10-6.md) |
| 10.7 | [HardFault 的两份](10-handoff/10-7.md) |

## 编十一 QEMU 的边界与对照（`11-qemu-boundary/`）

| 篇 | 标题 |
|----|------|
| 11.1 | [QEMU 能不能替这块板](11-qemu-boundary/11-1.md) |
| 11.2 | [最小可观测实验](11-qemu-boundary/11-2.md) |
| 11.3 | [与 bootflint 对照怎么读](11-qemu-boundary/11-3.md) |
| 11.4 | [与 MCUboot 那本的接缝](11-qemu-boundary/11-4.md) |
| 11.5 | [与 FreeRTOS 那本的分工](11-qemu-boundary/11-5.md) |
| 11.6 | [还差哪几块](11-qemu-boundary/11-6.md) |
<!-- gen:index:end -->
