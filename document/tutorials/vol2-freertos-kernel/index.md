---
title: "FreeRTOS-Kernel 源码册"
description: "FreeRTOS-Kernel 源码册的入口。十编 59 篇，从 kernel-only 仓库的边界读到在真实板子上验证交接清单，各篇的行号都对着提交 54c60e7cbab7。"
---

# FreeRTOS-Kernel 源码册

本册读的是 FreeRTOS 的内核仓库 FreeRTOS-Kernel。FreeRTOS 是一个开源的实时操作系统（RTOS），内核源码单独放在这个仓库里发布，带 demo 与例程的叫 FreeRTOS 全量仓。按本册的视角，咱们关心的是启动程序交接之后内核这一侧：交接的接缝、移植层、调度器怎么起来、任务怎么切，再到 tick 与延时、队列与信号量、堆、TrustZone，最后一编是调试与验证。全册十编 59 篇，各篇写的行号都对着提交 `54c60e7cbab7`。

手边要备的东西[第一篇](01-locating-baseline/1-1.md)里说了：一份 FreeRTOS-Kernel 的工作副本，加一个能跑 `ls` 与 `grep` 的终端，不需要提前读过 FreeRTOS 的任何文档。咱们按编顺着读是一条线，从下表挑某一编单独看也行。

<!-- gen:index:start -->
## 编一 仓库、版本与配置的基线（`01-locating-baseline/`）

| 篇 | 标题 |
|----|------|
| 1.1 | [kernel-only 仓库的边界](01-locating-baseline/1-1.md) |
| 1.2 | [三个对不上的版本数字](01-locating-baseline/1-2.md) |
| 1.3 | [配置是应用的责任](01-locating-baseline/1-3.md) |
| 1.4 | [模板里的时钟、tick、优先级与栈](01-locating-baseline/1-4.md) |
| 1.5 | [默认值住在 FreeRTOS.h](01-locating-baseline/1-5.md) |
| 1.6 | [构建目标与移植目录](01-locating-baseline/1-6.md) |

## 编二 与启动程序的交接（`02-handoff-seam/`）

| 篇 | 标题 |
|----|------|
| 2.1 | [向量表放在 VTOR 指的地方](02-handoff-seam/2-1.md) |
| 2.2 | [初始 MSP 不是链接脚本里的 `__initial_sp`](02-handoff-seam/2-2.md) |
| 2.3 | [`.data`、`.bss` 与内核全局](02-handoff-seam/2-3.md) |
| 2.4 | [SysTick 归谁](02-handoff-seam/2-4.md) |
| 2.5 | [中断优先级与 PRIGROUP](02-handoff-seam/2-5.md) |
| 2.6 | [临界区靠 BASEPRI，不靠 PRIMASK](02-handoff-seam/2-6.md) |
| 2.7 | [交接前的检查清单](02-handoff-seam/2-7.md) |

## 编三 移植层（`03-port-layer/`）

| 篇 | 标题 |
|----|------|
| 3.1 | [portmacro 里的栈类型与基类型](03-port-layer/3-1.md) |
| 3.2 | [`pxPortInitialiseStack()` 造出来的假栈帧](03-port-layer/3-2.md) |
| 3.3 | [任务函数返回会走到哪](03-port-layer/3-3.md) |
| 3.4 | [`vPortSVCHandler()` 第一次恢复上下文](03-port-layer/3-4.md) |
| 3.5 | [PendSV 的保存与恢复](03-port-layer/3-5.md) |
| 3.6 | [SysTick 处理与任务切换的接力](03-port-layer/3-6.md) |

## 编四 调度器启动（`04-scheduler-start/`）

| 篇 | 标题 |
|----|------|
| 4.1 | [`vTaskStartScheduler()` 的动作序列](04-scheduler-start/4-1.md) |
| 4.2 | [idle 任务什么时候建、排在哪一档](04-scheduler-start/4-2.md) |
| 4.3 | [定时器任务怎样被拉进来](04-scheduler-start/4-3.md) |
| 4.4 | [`xPortStartScheduler()` 的两段工作](04-scheduler-start/4-4.md) |
| 4.5 | [谁成为第一个任务](04-scheduler-start/4-5.md) |
| 4.6 | [调度器起不来的返回路径](04-scheduler-start/4-6.md) |

## 编五 任务与切换（`05-tasks-switching/`）

| 篇 | 标题 |
|----|------|
| 5.1 | [TCB 的字段顺序为什么不能随便改](05-tasks-switching/5-1.md) |
| 5.2 | [就绪表与最高优先级](05-tasks-switching/5-2.md) |
| 5.3 | [链表三件套](05-tasks-switching/5-3.md) |
| 5.4 | [判空宏与 `xListIsEmpty`](05-tasks-switching/5-4.md) |
| 5.5 | [`prvInitialiseNewTask()` 与任务栈](05-tasks-switching/5-5.md) |
| 5.6 | [`xTaskCreate()` 到入表](05-tasks-switching/5-6.md) |
| 5.7 | [`vTaskSwitchContext()` 到底换了什么](05-tasks-switching/5-7.md) |

## 编六 tick 与延时（`06-tick-delay/`）

| 篇 | 标题 |
|----|------|
| 6.1 | [SysTick 的配置寄存器](06-tick-delay/6-1.md) |
| 6.2 | [`xTaskIncrementTick()` 的主循环](06-tick-delay/6-2.md) |
| 6.3 | [两个延时表与 tick 溢出](06-tick-delay/6-3.md) |
| 6.4 | [`vTaskDelay()` 与 `xTaskDelayUntil()`](06-tick-delay/6-4.md) |
| 6.5 | [tickless idle 怎么省电](06-tick-delay/6-5.md) |
| 6.6 | [调度器挂起时的 tick 计数](06-tick-delay/6-6.md) |

## 编七 队列与信号量（`07-queue-semaphore/`）

| 篇 | 标题 |
|----|------|
| 7.1 | [`Queue_t` 的两种身份](07-queue-semaphore/7-1.md) |
| 7.2 | [创建与重置](07-queue-semaphore/7-2.md) |
| 7.3 | [`xQueueGenericSend()` 的阻塞路径](07-queue-semaphore/7-3.md) |
| 7.4 | [接收与数据拷贝](07-queue-semaphore/7-4.md) |
| 7.5 | [信号量与互斥量的差别](07-queue-semaphore/7-5.md) |
| 7.6 | [优先级继承在什么时候发生](07-queue-semaphore/7-6.md) |

## 编八 内存与堆（`08-memory-heap/`）

| 篇 | 标题 |
|----|------|
| 8.1 | [五个 heap 的分工](08-memory-heap/8-1.md) |
| 8.2 | [heap_4 的块结构与初始化](08-memory-heap/8-2.md) |
| 8.3 | [`pvPortMalloc()` 怎么切块](08-memory-heap/8-3.md) |
| 8.4 | [`vPortFree()` 与相邻块合并](08-memory-heap/8-4.md) |
| 8.5 | [静态分配与堆的归属](08-memory-heap/8-5.md) |

## 编九 TrustZone（`09-trustzone/`）

| 篇 | 标题 |
|----|------|
| 9.1 | [三种安全组合](09-trustzone/9-1.md) |
| 9.2 | [`EXC_RETURN` 的两个值](09-trustzone/9-2.md) |
| 9.3 | [`pxPortInitialiseStack()` 的两种栈帧](09-trustzone/9-3.md) |
| 9.4 | [ARM_TFM 这个移植的边界](09-trustzone/9-4.md) |
| 9.5 | [非安全侧启动后先调什么](09-trustzone/9-5.md) |

## 编十 调试与验证（`10-debug-verify/`）

| 篇 | 标题 |
|----|------|
| 10.1 | [`configASSERT` 与优先级校验](10-debug-verify/10-1.md) |
| 10.2 | [栈溢出钩子](10-debug-verify/10-2.md) |
| 10.3 | [trace 钩子与调试器可见的全局量](10-debug-verify/10-3.md) |
| 10.4 | [在模拟器里跑到第一条任务指令](10-debug-verify/10-4.md) |
| 10.5 | [在真实板子上验证交接清单](10-debug-verify/10-5.md) |
<!-- gen:index:end -->
