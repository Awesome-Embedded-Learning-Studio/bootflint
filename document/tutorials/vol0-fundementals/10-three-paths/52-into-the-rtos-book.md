---
title: "52 · 接 RTOS 册：对照 MCUboot 如何选镜像，FreeRTOS 和 RT-Thread 如何接手"
description: "跟着 MCUboot 从 boot_go 读到 boot_rsp，再看端口层怎么跳，然后对照 RT-Thread 与 FreeRTOS 各自走到第一个任务，读完能划出三段路并说出每段交接时给下一段留下什么。"
chapter: 10
order: 52
platform: cortex-m
difficulty: intermediate
language: c
tags:
  - mcuboot
  - rt-thread
  - freertos
  - cortex-m
---

# 接 RTOS 册：对照 MCUboot 如何选镜像，FreeRTOS 和 RT-Thread 如何接手

编九把启动的时间与内存量完了，编十换了个读法，咱们把一条链从选镜像一路读到第一个任务，一次就把它走完了，本编给这样的读法起了名字叫串读。本篇假设咱们会 C 的基本语法，命令行用过了，读过 bootflint 旅程第一章或者写过等价的 Cortex-M 最小固件，跟跳转与第一个任务直接相关的几篇咱们当作已经读过。

咱们从[怎样量首行日志时间、启动总时长和内存占用](../09-verification-and-debug/51-measuring-boot.md)的收尾接过来，那边量的是启动花的时间与占的内存，数是锚在提交上的，编十的活儿是把量过的链真的串起来读，本篇是编十的头一篇，串的是 Cortex-M 的链。

本篇读的三个工作副本咱们在这里报全。MCUboot 咱们交代一句，它是一个开源的启动程序库，管固件镜像的校验与选择，也管着换版的事，咱们读的是库的那一半，底下配的移植层后面会见到，取的提交是 `e78d55046bc3`。RT-Thread 是一个开源的实时操作系统，实时操作系统（RTOS）的叫法咱们在这里一并交代了，取的提交是 `b3e0697cd21d`。FreeRTOS 则是一个开源的实时操作系统内核，咱们取的提交是 `54c60e7cbab7`。

路咱们划成三段，划段的界线照旧是看谁把处理器交给谁。MCUboot 的核心库回答的是跳哪个，咱们从 `boot_go` 走到填出 `boot_rsp` 为止，而答案只有三个字段。端口层回答的是怎么跳，`do_boot` 把栈指针与跳转目标摆好了就跳。RTOS 的一段咱们分两条腿走，RT-Thread 的终点是用户的 `main` 在一个线程里跑起来，FreeRTOS 的终点是创建期选定的第一个任务开跑，两家进门的方式不同，RT-Thread 全程靠的是 PendSV，那是 Cortex-M 里专门用来换任务的可挂起异常，FreeRTOS 头一次用的是 SVC，系统服务调用的意思，出门倒是相同的，都是异常返回把 PC 从任务栈上取回来的。

几个工作副本的性质咱们交代在前面。它们都是浅克隆的副本，浅克隆说的是克隆的时候只带最近一层提交历史的副本，mcuboot 的子模块一个也没拉，子模块是仓库里套着的另一个仓库，得咱们单独再拉一次才有内容，咱们也没有构建过它们，所以这几个副本不是跑通的组合，证据咱们在后面专门的一节里摆全。行号咱们全部对着上面三个提交来说，本篇只看了源码，构建与运行咱们都没有做。

## `boot_go` 与它的两份本体

出处咱们报全，MCUboot 提交 `e78d55046bc3` 的 `boot/bootutil/src/loader.c`，往后咱们简称它 `loader.c`。包装函数 `boot_go` 咱们核到它在第 2756 到 2768 行，头上还有八行的注释，说的是它把镜像按需在 flash 里搬动，然后告诉你从哪个地址启动，原文咱们抄在下面：
```c
fih_ret
boot_go(struct boot_rsp *rsp)
{
    FIH_DECLARE(fih_rc, FIH_FAILURE);

    boot_state_init(&boot_data);

    FIH_CALL(context_boot_go, fih_rc, &boot_data, rsp);

    boot_state_clear(&boot_data);

    FIH_RET(fih_rc);
}
```

这段包装咱们读起来短得很，咱们看到的 `boot_go` 自己不挑镜像也不跳，它用 `FIH_CALL` 与 `FIH_RET` 把真正的选择逻辑 `context_boot_go` 包了一圈，结果存进了 `fih_rc` 里带出来。FIH 咱们交代一句，它是抗故障注入的加固层，故障注入指的是从外部扰动让代码走岔路的那类攻击，`fih_ret` 是加固层用的返回类型，加固机制本身不在本篇的范围里，咱们讲到包装为止。

真正的本体 `context_boot_go` 有两份，是编译分支分出来的。`loader.c` 第 59 行的 `#if` 在 `MCUBOOT_DIRECT_XIP` 与 `MCUBOOT_RAM_LOAD` 两个宏都没定义的时候开换版模式的半边，签名的位置咱们核到第 1944 行，第 2319 行的 `#else` 换到直通与 RAM 装载的半边，签名咱们核到第 2665 行，第 2746 行的 `#endif` 收尾。直通说的是镜像留在原地直接执行，RAM 装载说的是把镜像搬进内存再跑。换版咱们也交代一句，它说的是 MCUboot 把主槽与副槽对调，让新镜像把正在跑的旧镜像换下来，本篇跟全册的主线一样，读的是换版模式的半边。

## 换版类型在这里分发

换版类型从槽尾的标志查表得来，查表的本体是讲候选从哪来的那一篇采过的，`boot/bootutil/src/bootutil_public.c` 里被调函数的头尾几行咱们当日又重核了一遍而它没变。分发的地方咱们核到 `loader.c` 第 2065 到 2088 行，在换版模式 `context_boot_go` 的体内，原文咱们抄在下面：
```c
        /* Set the previously determined swap type */
        bs.swap_type = BOOT_SWAP_TYPE(state);

        switch (BOOT_SWAP_TYPE(state)) {
        case BOOT_SWAP_TYPE_NONE:
            break;

        case BOOT_SWAP_TYPE_TEST:
            /* fallthrough */
        case BOOT_SWAP_TYPE_PERM:
            if (check_downgrade_prevention(state) != 0) {
                /* Downgrade prevented */
                BOOT_SWAP_TYPE(state) = BOOT_SWAP_TYPE_NONE;
                break;
            }
            /* fallthrough */
        case BOOT_SWAP_TYPE_REVERT:
            rc = BOOT_HOOK_CALL(boot_perform_update_hook, BOOT_HOOK_REGULAR,
                                BOOT_CURR_IMG(state), &(BOOT_IMG(state, 1).hdr),
                                BOOT_IMG_AREA(state, BOOT_SLOT_SECONDARY));
            if (rc == BOOT_HOOK_REGULAR)
            {
                rc = boot_perform_update(state, &bs);
            }
```

查表得来的类型装在 `BOOT_SWAP_TYPE(state)` 里，`switch` 咱们看它怎么分派。不换版的 `BOOT_SWAP_TYPE_NONE` 什么都不做，用的就是主槽。试新版 `BOOT_SWAP_TYPE_TEST` 与换到新版 `BOOT_SWAP_TYPE_PERM` 的处理落到一处，都要过一遍 `check_downgrade_prevention` 的防降级检查，它拦的是往更老的版本搬，不让搬就把类型改回了 NONE，让搬就顺着接到回退旧版 `BOOT_SWAP_TYPE_REVERT` 的处理上去，而三条路汇合以后调 `boot_perform_update` 去搬运。搬运的本体本篇没采，咱们讲到要搬运就进这里为止。

而剩下的两个类型不在这段里，失败 `BOOT_SWAP_TYPE_FAIL` 与副槽镜像坏了的 `BOOT_SWAP_TYPE_PANIC` 从第 2100 行起，位置咱们核到了，函数体咱们没有逐行采。

## 主槽校验过不了就留在启动程序里

搬完了不等于能跳，主槽里的镜像在跳以前还要过一道校验，过不了的就留在启动程序（bootloader）里。原文咱们核到 `loader.c` 第 2165 到 2174 行，外面的分支咱们抄在下面：
```c
#ifdef MCUBOOT_VALIDATE_PRIMARY_SLOT
#ifdef BOOT_BOOTSTRAP_VALIDATE_PRIMARY_ONCE
        if (BOOT_SWAP_TYPE(state) == BOOT_SWAP_TYPE_NONE &&
            state->primary_validated[BOOT_CURR_IMG(state)]) {
            FIH_SET(fih_rc, FIH_SUCCESS);
        } else
#endif
        {
            FIH_CALL(boot_validate_slot, fih_rc, state, BOOT_SLOT_PRIMARY, NULL, 0);
        }
```

外层的宏 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 开着才进这段。里头还套了一层 `BOOT_BOOTSTRAP_VALIDATE_PRIMARY_ONCE`，它也开着而类型是 NONE 且已经验过一次的时候，这一轮就免了重复的校验，其余的情况都调 `boot_validate_slot` 去验。验签与签名算法的本体本篇没采，咱们讲到主槽过校验为止。

验完还有一道三个取值的比对（第 2178 到 2182 行），任何一种不成功的取值都会把 `fih_rc` 置成失败然后 `goto out` 放弃启动。宏没开的构建走的是第 2184 行起的 `#else` 分支，只查镜像头上的魔数，魔数指的是镜像开头用来认类型的固定标记值，对不上的话同样 `goto out`，这样的路咱们放在后面走不通的一节里说。

## `boot_rsp` 的三个字段

答案末了装进 `boot_rsp` 这个结构里，定义咱们核到 `boot/bootutil/include/bootutil/bootutil.h` 第 53 到 63 行，三样咱们一个个念，`br_hdr` 装的是镜像头指针，`br_flash_dev_id` 装的是 flash 器件号，`br_image_off` 装的是镜像在 flash 里的偏移，头文件的注释写明头一个指针指的是待执行镜像的头。

填的动作在 `fill_rsp` 里，咱们看到换版模式下活动槽是定死在主槽的，直通与 RAM 装载的模式才去读探测出的活动槽，第 131 到 140 行咱们抄在下面：
```c
#if defined(MCUBOOT_DIRECT_XIP) || defined(MCUBOOT_RAM_LOAD)
    active_slot = state->slot_usage[BOOT_CURR_IMG(state)].active_slot;
#else
    active_slot = BOOT_SLOT_PRIMARY;
#endif

    rsp->br_flash_dev_id = flash_area_get_device_id(BOOT_IMG_AREA(state, active_slot));
    rsp->br_image_off = boot_img_slot_off(state, active_slot);
    rsp->br_hdr = boot_img_hdr(state, active_slot);
}
```

三个字段的写入咱们看到在第 137 到 139 行，器件号与偏移还有镜像头指针都各就各位了，跳哪的全部信息就这三样，核心库给端口层的回答到此装完了。

外面还包了一层 `fill_and_check_rsp`（第 153 到 170 行），咱们看到开了 `FIH_ENABLE_DOUBLE_VARS` 的构建它会填两份逐字节比对，防的是故障注入改写答案，普通的构建填一份就返回 0。`context_boot_go` 咱们核到它在第 2221 行调这个函数，不过就置失败 `goto out`，过了就在第 2226 行置 `fih_rc = FIH_SUCCESS` 出函数。

## 端口层把答案换成一次跳转

核心库答完了跳哪个，怎么跳归端口层管。调用点咱们核到在 `boot/zephyr/main.c`，往后咱们简称它 `main.c`，跳转的钩子不接管时第 365 行调 `boot_go` 拿回 `boot_rsp`（第 363 到 367 行），`do_boot` 咱们核到它在第 483 行被调。`do_boot` 的本体在 `boot/zephyr/arch/arm.c`，往后咱们简称它 `arm.c`，第 85 行把镜像的装载地址加上镜像头长度 `ih_hdr_size` 换算成向量表的地址，向量表咱们交代一句，它是硬件取栈指针与第一条指令地址用的表，换算的依据是向量表排在镜像头长的后面。

跳转的本体咱们引两句。第 171 行的 `__set_MSP(vt->msp)` 把向量表第 0 字的值装进了 `MSP`，`MSP` 是主栈指针的意思，Cortex-M 用它管函数调用时的临时数据存放。第 226 到 227 行做的就是跳，原文咱们抄在下面：
```c
#ifdef CONFIG_CPU_CORTEX_M
	((void (*)(void))vt->reset)();
```

第 227 行咱们看到它把 `vt->reset` 当函数指针跳了过去，那是向量表第 1 字的值，也就是应用的复位处理。跳完以后 `main.c` 第 485 到 489 行的状态回调与报错还有死循环按设计到不了，把 `MSP` 与 `VTOR` 摆好再跳的完整过程是讲跳转的那一篇采过的，`VTOR` 是向量表偏移寄存器的名字，硬件找表靠的就是它，本篇就不重复了。这一层移植是给 Zephyr 的，Zephyr 咱们交代一句，它是一个开源的实时操作系统，MCUboot 专为它写的那层移植跑在它上面，构建按 Zephyr 应用的方式做，细节咱们不展开。

## RT-Thread 从向量表走到调度器启动

MCUboot 跳进来的落点在 RT-Thread 一侧核得到。启动代码咱们核到在 `bsp/airm2m/air32f103/libraries/Startup/gcc/startup_air32f10x.s`，用的提交还是 `b3e0697cd21d`。向量表的标号 `g_pfnVectors` 咱们核到从第 135 行起，咱们看到它躺在 `.isr_vector` 段里，第 0 字装的是 `_estack`，第 1 字装的是 `Reset_Handler`，与 MCUboot 摆好的两字布局对上了。有一点咱们得说清，咱们选的参考板是 `stm32f103-blue-pill`，Blue Pill 咱们交代一句，它是一块用 STM32F103 芯片的小开发板，参考板的启动文件不在工作副本里，所以 RT-Thread 腿的向量表只能引 air32f103 这块 BSP 的，讲跳转的那一篇也是这么取材的，证据咱们放在后面摆。

`Reset_Handler` 咱们核到在第 36 行，把已初始化数据从 flash 复制到 RAM 与把零初始化段清成 0 的行号是讲跳转的那一篇采过的，它做完就走到第 101 到 108 行的三个调用，原文咱们抄在下面：
```asm
/* Call the clock system intitialization function.*/
    bl  SystemInit
/* Call static constructors */
    bl __libc_init_array
/* Call the application's entry point.*/
  bl entry
  bx lr
.size Reset_Handler, .-Reset_Handler
```

三个调用咱们一个个看，它们把控制权递进了内核。`SystemInit` 配好了时钟并把 `VTOR` 写回 flash 的基址，咱们核到第 102 行调它。`__libc_init_array` 跑的是 C 的全局构造，咱们核到第 104 行。末一个 `bl entry` 进的就是 RT-Thread，咱们核到第 106 行。

`entry` 咱们核到在 `src/components.c` 第 163 到 170 行，GNU C 的分支里它只做调 `rtthread_startup()` 一件事，从它到启动调度器的整段都包在第 139 行的 `#ifdef RT_USING_USER_MAIN` 里，咱们看到第 288 行收尾。配置头用的是参考板的 `rtconfig.h`，咱们看到第 124 行开着 `RT_USING_USER_MAIN`，不开的话咱们看到这一整段都不编译，应用就得自己调 `rtthread_startup` 了，`rtconfig.h` 是 RT-Thread 每块板一份的配置头。

`rtthread_startup` 的本体在 `src/components.c` 第 239 到 287 行，前面的硬件初始化咱们不展开，尾巴上建线程与启动调度器的部分在第 270 到 283 行，原文咱们抄在下面：
```c
    /* create init_thread */
    rt_application_init();

    /* timer thread initialization */
    rt_system_timer_thread_init();

    /* idle thread initialization */
    rt_thread_idle_init();

    /* defunct thread initialization */
    rt_thread_defunct_init();

    /* start scheduler */
    rt_system_scheduler_start();
```

main 线程是第 271 行的 `rt_application_init` 建的，它内部把用户 `main` 包进线程是讲第一个任务的那一篇采过的，参考板给 main 线程的排位数字是 10，栈的大小是 2048 字节，这两样咱们核到在 `rtconfig.h` 第 125 与 126 行。软定时器线程与 idle 线程还有 defunct 线程的建立各占一步，咱们核到在第 274 到 280 行，idle 是没事干时兜底的空闲线程，defunct 是收拾退出线程残余的回收线程。

末了咱们看到第 283 行的 `rt_system_scheduler_start()` 启动调度器，第 285 行的注释写着 “never reach here”，走到这一步就回不来了，后面的话都是调度器的了。

## 第一次切换把 main 线程换进来

调度器启动那一刻挑的是人。`rt_system_scheduler_start` 咱们核到在 `src/scheduler_up.c`，第 252 行从就绪队列挑出当时排位最靠前的线程，就绪队列咱们交代一句，它是排着队等跑的线程名单，RT-Thread 给每个线程一个排位的数字，源码里的名字是 priority，数字小的排前面，参考板的 main 线程拿到的数字是 10，所以挑中的是它，不过的话得说全，换份配置挑中的就未必是 main 线程。第 254 行咱们看到当前线程的指针指向了它，第 264 行把它的栈指针地址交给 `rt_hw_context_switch_to`，交出去就回不来了，第 259 到 267 行咱们抄在下面：
```c
    rt_sched_remove_thread(to_thread);
    RT_SCHED_CTX(to_thread).stat = RT_THREAD_RUNNING;

    /* switch to new thread */

    rt_hw_context_switch_to((rt_uintptr_t)&to_thread->sp);

    /* never come back */
}
```

切换的汇编在 `libcpu/arm/cortex-m3/context_gcc.S` 里，`rt_hw_context_switch_to` 一路走到了第 150 到 159 行，原文咱们抄在下面：
```asm
    LDR     R0, =ICSR               /* trigger the PendSV exception (causes context switch) */
    LDR     R1, =PENDSVSET_BIT
    STR     R1, [R0]

    /* restore MSP */
    LDR     r0, =SCB_VTOR
    LDR     r0, [r0]
    LDR     r0, [r0]
    NOP
    MSR     msp, r0
```

第 150 到 152 行咱们看到写 `ICSR` 挂起了 PendSV，`ICSR` 是中断控制与状态寄存器的名字，写上置位位就等于请求了一次 PendSV。趁异常还没被取走的时候，第 155 到 159 行从 `VTOR` 两重间接读出了向量表第 0 字并装回 `MSP`，与 MCUboot 的 `__set_MSP(vt->msp)` 取数的方式同源，串读到这里正好对上了。PendSV 被取走以后做的是真正的搬运，它的本体在 `context_gcc.S` 第 85 到 121 行，末两行的异常返回把 PC 从任务栈上取回来，异常返回的硬件行为咱们按 ARMv7-M 架构参考手册的说法写，手册不在本仓的范围里，本篇能核到的是返回指令与栈帧里的 pc 字段，帧与切换的全文是讲第一个任务的那一篇采过的。

落地咱们核到在 `src/components.c` 第 185 到 204 行的 `main_thread_entry`，GNU C 的分支在第 202 行调用户的 `main()`。RT-Thread 腿的终点咱们收到这里，用户的 `main` 在一个线程里跑起来了。

## FreeRTOS 从启动调度器到第一个任务

FreeRTOS 腿的向量表在仓里核不到，内核库是纯的内核，表是由应用来提供的，`portable/GCC/ARM_CM3/port.c` 第 250 行咱们核到它启动时从 `VTOR` 取数，往后咱们简称它 `port.c`，所以 FreeRTOS 腿的起点咱们从 `tasks.c` 第 3742 行的 `vTaskStartScheduler` 算起。它建了空闲任务（第 3756 行），配置开着定时器任务的时候再建一个，FreeRTOS 里的执行单元咱们跟着叫任务。任务是谁在创建期就定了的，`pxCurrentTCB` 给了当时排位最高的那个（`tasks.c` 第 2071 到 2076 行），排位数字相同时后来的顶掉早来的，启动的那一刻就不再挑人了，这与 RT-Thread 在启动那一刻扫名单挑是两家的头一处不同。

第 3816 到 3818 行咱们看到调了 `xPortStartScheduler`，返回值按注释的意思弃掉。生效的配置在应用侧的 `FreeRTOSConfig.h` 里，咱们看到内核的工作副本全树只有两份示例配置，没有给具体应用的，取值咱们不背书，证据咱们放在后面摆。查表的一步包在 `configCHECK_HANDLER_INSTALLATION` 里（第 282 到 302 行），咱们看到 SVCall 的槽必须是 `vPortSVCHandler`，PendSV 的槽必须是 `xPortPendSVHandler`（第 299 到 300 行），槽号 11 与 14 咱们核到在第 61 到 62 行，断言关掉的构建抓不到接错的表。

把 PendSV 与 SysTick 的中断排位摆到最低咱们核到在第 390 到 391 行，SysTick 咱们交代一句，它是内核自带的定时器，打出的 tick 是周期性的定时中断，调度器算时间片靠的就是它，起了产生 tick 的定时器咱们核到在第 396 行，走到第 402 行的 `prvPortStartFirstTask`。它的内联汇编咱们核到在第 249 到 261 行，第 250 到 253 行咱们看到从 `0xE000ED08` 也就是 `VTOR` 两重间接读出了向量表第 0 字并装回 `MSP`，第 254 到 257 行开了中断加上数据与指令的屏障，第 258 行 `svc 0` 进的是 SVCall 异常，这一步只在启动的时候走一次，往后换任务全靠的是 PendSV 与 SysTick。

SVC 的处理器 `vPortSVCHandler` 在第 228 到 244 行，咱们把后半段抄在下面：
```c
        "   msr basepri, r0                 \n"
        "   orr r14, #0xd                   \n"
        "   bx r14                          \n"
        "                                   \n"
        "   .ltorg                          \n"
        );
}
```

第 231 到 233 行取的是 `pxCurrentTCB` 指着的任务栈顶，它是内核记着当前任务的那根指针，第 234 到 235 行咱们看到弹了寄存器并把任务栈装进了 `PSP`，任务用 `PSP` 当自己的栈指针，与 `MSP` 是分开的，第 239 行改的是 `r14`，那是异常返回要用的返回值，末行的 `bx r14` 做的是异常返回，第一个任务的 PC 从创建时摆好的假异常帧上出来，假异常帧说的是把栈提前摆成了刚进异常时那样的帧。FreeRTOS 腿的终点咱们收到 `bx r14` 那一行，控制权落进了创建期选定的那个任务里，确认的手段与 RT-Thread 腿一样，看任务函数里的代码跑没跑，运行这件事本篇是没有做过的。

## 几个工作副本不是跑通的组合

开头交代过这几个副本不是跑通的组合，证据咱们在下面摆全，都是只读命令的现跑记录。

- 三个仓库对 `git rev-parse --is-shallow-repository` 都答了 true，浅克隆是真的。
- mcuboot 的 `.gitmodules` 在而子模块一个没拉，`git submodule status` 每行开头的前缀 `-` 表示未初始化。
- FreeRTOS-Kernel 是纯内核库，全树 `find` 找 `FreeRTOSConfig.h` 只有两份示例配置，`portable/GCC/ARM_CM3` 目录下只有 `port.c` 与 `portmacro.h`，没有启动代码也没有向量表文件。
- rt-thread 应用侧没有 MCUboot 镜像头的概念，`grep` 找 `IMAGE_MAGIC` 与 `image_header` 在 `src` 与 `libcpu` 还有 `bsp/airm2m` 三个目录零命中，全树其余部分咱们没有扫，而 MCUboot 那边要求主槽镜像以镜像头开头且向量表排在头长之后（`arm.c` 第 85 行），air32f103 镜像的开头按源码里的段定义是 `.isr_vector` 段的 `_estack`，两边在源码层面没有一处对接的代码。
- 给 Zephyr 端口配的 `zephyr-v4.4.2/` 目录只有头文件与 `flash_map` 一组源码，没有 Kconfig 与构建系统，工作副本里没有能撑起按 Zephyr 应用构建的东西，目录为什么只有这些咱们核不到，用途就不引了。
- 参考板的启动文件不在仓，`find` 找汇编启动文件与 `system_stm32` 开头的文件都零命中，所以 RT-Thread 腿的向量表只能引 air32f103 的。

合起来咱们把说法收短，五个工作副本都是只读的浅克隆，子模块是一个也没拉的，内核与应用在仓里是对不上号的，咱们也没有构建过它们，所以本篇不说任何一边能跑起来的话。

## 走不通的时候

搬运没做完的路咱们摆在头里。换版类型是试新版与换到新版还有回退旧版而 `boot_perform_update` 返回了非零的时候，`loader.c` 第 2089 到 2097 行咱们看到把 `fih_rc` 置成了失败然后 `goto out`，注释说的是搬运没做完就不启动，升级在下一次复位的时候接着做或者重试。Zephyr 端口在 `main.c` 第 430 到 434 行接住了这个失败，打出的字样是 “Unable to find bootable image”，串口恢复与 USB DFU 的分支都没开的时候落在第 450 行的 `FIH_PANIC`，起来的就轮不到应用了。

宏没开的构建里还有魔数的一关等着，主槽镜像头的魔数不是 `IMAGE_MAGIC` 的话就放弃（`loader.c` 第 2189 到 2196 行），打出的字样是 “Bad image magic”，后面走的与搬运失败是相同的尾路。魔数的取值咱们没核到定义文件，咱们说到魔数为止，普通的 RTOS 应用镜像没有 MCUboot 要的镜像头，过不了的是这一关，前面的证据里正好有一条补它。

静默的路咱们在 RT-Thread 侧也找到了一条，咱们把它摆上。应用向量表第 151 行的表项被填成没有切换体的空函数的时候，写 `ICSR` 触发的 PendSV 落进了那个空函数，调度器启动的那一刻就停住了，main 线程就永远没有跑起来的机会，查表的断言在 RT-Thread 里是没有的，air32f103 的启动文件把没实现的处理器弱别名到了 `Default_Handler` 的死循环，弱别名说的是没写实现时替上的默认符号。

FreeRTOS 侧的路在堆上，咱们看到堆不够的时候建空闲任务会失败，`tasks.c` 第 3832 行的断言拦住了，调度器就是起不来的，`vTaskStartScheduler` 返回到应用的 `main()`，注释写明起不来只可能是空闲任务或定时器任务的堆不够。

## 终点与交接

三段路的终点咱们并排列一回，MCUboot 侧停在 `loader.c` 第 2221 行填出的 `boot_rsp`，端口层接过去在 `arm.c` 第 227 行跳进了应用，RT-Thread 腿停在 `components.c` 第 202 行的用户 `main()`，FreeRTOS 腿停在 `port.c` 第 240 行的 `bx r14`。交接约定咱们各用一句说全，MCUboot 交给端口层的是三字段的结构，端口层交给应用的是装好的栈指针与向量表第 1 字指的复位处理，RTOS 腿交给应用的是线程或任务环境里的 `main` 与任务函数。

证据等级咱们照实报，本篇只看了源码，三个工作副本都是浅克隆这一点咱们交代过了，构建咱们没有做，QEMU 或开发板上的运行也没有，复用的那几篇的位置咱们当日又逐处核了一遍，重核是不升级证据等级的。“第一个任务真的执行了”在本册的范围里只有机制与确认手段，真实执行的记录是一次也没有的。

篇名里的 RTOS 册是专题册的名字，它接手的问题是板型与配置还有驱动的变体怎样把这几个仓库配成真实组合，总纲的活儿到交接约定为止。下一篇咱们换一条链走，细节在[接 U-Boot 册：从早期内存和驱动一路读到启动项被选中](53-into-the-u-boot-book.md)的那一篇里，那边复用的是前面几编核过的位置，与本篇是不重叠的。
