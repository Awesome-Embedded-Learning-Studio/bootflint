---
title: "35 · RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了"
description: "跟着 RT-Thread 从 rtthread_startup() 走到用户 main() 所在线程开跑，再对照 FreeRTOS 的 vTaskStartScheduler 到 SVC 进第一个任务，读完能说出内核接手时备了什么、第一个任务怎么选出来、怎么在源码里确认它真的跑了。"
chapter: 5
order: 35
platform: rt-thread
difficulty: advanced
language: c
tags:
  - rt-thread
  - freertos
  - scheduler
  - pendsv
---

# RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了

[交接约定从哪里查：寄存器、执行权限、地址映射与内存归属](33-handover-contracts.md)的那一篇收在跳转的本体上，Cortex-M 怎样切换向量表和栈的细节咱们留在了[Cortex-M 怎样切换向量表和栈，再进入应用的启动代码](34-cortex-m-jump-to-app.md)的那一篇里，那一篇的终点是 `entry` 把 `rtthread_startup()` 调了起来（这是 RT-Thread 的提交 `b3e0697cd21d`，位置在 `src/components.c` 的第 165、167 行），本篇就从这一行的下一层接起。本篇假设咱们会 C 的基本语法，读汇编的时候跟得上取数与跳转，前面从复位到交接的几篇都走下来了，不要求咱们写过任何一个内核的移植层。

本篇要读的是两个内核。RT-Thread 是一个开源的实时操作系统，咱们取的提交是 `b3e0697cd21d`，主路径从 `rtthread_startup()` 的内部走到用户 `main()` 所在线程开跑为止。FreeRTOS 是一个开源的实时操作系统内核，咱们取的提交是 `54c60e7cbab7`，它那段路从 `vTaskStartScheduler()` 走到 `svc 0`、进的是第一个任务。实时操作系统（RTOS）这个词咱们借手里的源码来看，行号全部对着两份工作副本各自的提交，本篇只看了源码，构建与运行的活都没有做过。

路线分成了前后两半，前半咱们跟着 RT-Thread 把线程建出来、把第一个线程挑出来、再用两段汇编把控制权送进 main 线程，后半咱们拿 FreeRTOS 并排对照。两家的目的地是相同的，进第一次切换的入口不同，RT-Thread 全程用的都是 PendSV，FreeRTOS 第一次用的就是 SVC。PendSV 是 Cortex-M 上专门做上下文切换的异常，SVC 的全称是系统服务调用，是一条让程序主动发起异常的指令，两个名字咱们在后文一直用。

## 调度器开跑以前，内核把要用的东西备齐

`rtthread_startup()` 的本体在 `src/components.c` 第 239 到 287 行，整段包在第 139 行的 `#ifdef RT_USING_USER_MAIN` 里，参考板（一块用 STM32F103 芯片的小开发板）`bsp/stm32/stm32f103-blue-pill/` 的 `rtconfig.h` 第 124 行开着这个宏，咱们把单核实际走的顺序从头数了一遍。关中断的动作在第 244 行，板级初始化的位置在第 249 行，函数前的注释自己写着堆要在板级初始化里建（第 246 到 248 行），版本横幅是在第 252 行打出来的，定时器系统与调度器系统的初始化跟在后面（第 255、258 行）。

备齐的活儿到第 258 行告了一段落，接下来的是建线程，main 线程的位置在第 271 行（放到下一节展开），软定时器线程的建立排在第 274 行，idle 线程（内核自己建的空闲线程）的位置在第 277 行，回收用的 defunct 初始化在第 280 行，最后的第 283 行 `rt_system_scheduler_start()` 把调度器启动了起来。参考板的配置里没有 `RT_USING_TIMER_SOFT`，软定时器线程整个是不编译的，第 274 行的那一步对它是空转，`RT_USING_SMP` 与 `RT_USING_SIGNALS` 的两个块同样不编译（咱们 grep 过参考板的 `rtconfig.h`，两个宏的定义都找不到），单核真正走的就是第 244 到 258 行加第 271 到 283 行。第 285 行的注释写着 “never reach here”，调度器一进第一次切换就不回头了，这行以后的 `rtthread_startup()` 里的代码再也不会执行，版本横幅的打印更是在调度器启动以前，这一点咱们在收尾的时候还要用。

## main 在 RT-Thread 里是一个线程的函数体

main 线程的栈与调度等级有默认值，咱们在 `src/components.c` 的第 25 到 30 行能翻到，栈的大小默认是 2048，等级的默认值是 `RT_THREAD_PRIORITY_MAX / 3`（源码里把这个概念叫 priority，数字小的等级高）。参考板没有沿用默认的数，它自己的 `rtconfig.h` 里就给了数，第 125 行的 `RT_MAIN_THREAD_STACK_SIZE` 是 2048，第 126 行的 `RT_MAIN_THREAD_PRIORITY` 是 10，第 70 行的 `RT_THREAD_PRIORITY_MAX` 是 32，所以实际的等级是 10，这是参考板自己定的数。

建线程的活儿在 `rt_application_init`（第 210 到 231 行）里，有堆的板子走 `rt_thread_create`（第 215 到 216 行，参考板开着的正是 `RT_USING_HEAP`，咱们 grep 到了），没堆的板子拿静态对象与静态栈走 `rt_thread_init`（第 222 到 223 行），两条路最后都把 `rt_thread_startup(tid)` 调了下去（第 230 行），线程从这里进了就绪队列，而就绪队列就是调度器挑人的候选名单。

这个线程的名字就叫 “main”，它的入口是 `main_thread_entry`（第 185 到 204 行），入口函数把组件初始化跑完了（第 192 行，`RT_USING_COMPONENTS_INIT` 的门）以后，在第 202 行调到了用户的 `main()`，GNUC 的编译走的是这个分支。点题的话咱们放在这里说，RT-Thread 里的 `main()` 不是复位以后直接跑的函数，它是一个线程的函数体，在谁的栈上跑、什么时候轮到它，全由内核安排好了，轮不到咱们做主，咱们确认第一个任务有没有执行，看的其实就是 `main()` 里的代码跑没跑。

## 第一个跑谁，调度器在启动那一刻才挑

挑人的代码住在调度器里，咱们要找的 `src/scheduler.c` 在这个提交里已经没有了，调度器在 2023 年拆成了三份，单核的实名是 `src/scheduler_up.c`，拆分的记录写在文件头的第 31 行，咱们按实名来引。就绪位图是同文件第 47 行的一个 32 位全局（第 46 行放着的等级表数组按等级各挂一条线程队列，位图就在第 47 行它的旁边），每一位代表某个等级上有没有人就绪的状态，`rt_system_scheduler_start` 的本体在第 247 到 267 行，咱们把它整段贴出来。

```c
void rt_system_scheduler_start(void)
{
    struct rt_thread *to_thread;
    rt_ubase_t highest_ready_priority;

    to_thread = _scheduler_get_highest_priority_thread(&highest_ready_priority);

    rt_cpu_self()->current_thread = to_thread;

    /* flush critical switch flag */
    CLR_CRITICAL_SWITCH_FLAG();

    rt_sched_remove_thread(to_thread);
    RT_SCHED_CTX(to_thread).stat = RT_THREAD_RUNNING;

    /* switch to new thread */

    rt_hw_context_switch_to((rt_uintptr_t)&to_thread->sp);

    /* never come back */
}
```

挑选的本体 `_scheduler_get_highest_priority_thread` 在同文件第 104 到 124 行，咱们对着它看，参考板 32 级的配置走的是第 114 到 115 行的 `#else` 分支，核心动作其实就一句，`__rt_ffs` 在 32 位的就绪位图里找出最高的置位比特，找出来的编号就是最高的等级，再到等级表（源码里的 `rt_thread_priority_table`）的链表头取第一个就绪的线程。256 级的配置走上面的另一支（第 109 到 113 行），本篇就不展开了。

咱们回到 `rt_system_scheduler_start`，它把挑中的线程记成了当前线程（第 254 行），从就绪队列摘出来、把状态改成了 RUNNING（第 259 到 260 行），然后第 264 行一句 `rt_hw_context_switch_to(&to_thread->sp)` 交出了控制权，第 266 行的注释写着 “never come back”，这行往后启动代码就不回来了。就参考板的配置而言，调度器启动那一刻的就绪队列里只有 main 线程与 idle 线程，main 的等级是 10，idle 拿的 `RT_THREAD_PRIORITY_MAX - 1` 算下来是 31（`src/idle.c` 第 190 行），正好垫了底，所以第一个跑的就是 main 线程。挑法本身咱们要留一句分寸，它认的是等级，数字小的排前头，main 并不是靠名字拿到的特权。

## 线程还没跑，栈里已经摆好一张假的异常帧

摆帧的时机咱们要对准，这一步在建线程的时候就做了，不是启动调度器那一刻才补的。调用点在 `src/thread.c` 的第 219 到 221 行，走的是栈向下生长的分支，`rt_hw_stack_init` 的函数体在 `libcpu/arm/cortex-m3/cpuport.c` 第 62 到 94 行，它拿到的栈地址是栈顶减过 4 字节、再按 8 字节对齐的结果（同文件第 71 到 73 行），咱们把函数整段贴出来。

```c
rt_uint8_t *rt_hw_stack_init(void       *tentry,
                             void       *parameter,
                             rt_uint8_t *stack_addr,
                             void       *texit)
{
    struct stack_frame *stack_frame;
    rt_uint8_t         *stk;
    unsigned long       i;

    stk  = stack_addr + sizeof(rt_uint32_t);
    stk  = (rt_uint8_t *)RT_ALIGN_DOWN((rt_uint32_t)stk, 8);
    stk -= sizeof(struct stack_frame);

    stack_frame = (struct stack_frame *)stk;

    /* init all register */
    for (i = 0; i < sizeof(struct stack_frame) / sizeof(rt_uint32_t); i ++)
    {
        ((rt_uint32_t *)stack_frame)[i] = 0xdeadbeef;
    }

    stack_frame->exception_stack_frame.r0  = (unsigned long)parameter; /* r0 : argument */
    stack_frame->exception_stack_frame.r1  = 0;                        /* r1 */
    stack_frame->exception_stack_frame.r2  = 0;                        /* r2 */
    stack_frame->exception_stack_frame.r3  = 0;                        /* r3 */
    stack_frame->exception_stack_frame.r12 = 0;                        /* r12 */
    stack_frame->exception_stack_frame.lr  = (unsigned long)texit;     /* lr */
    stack_frame->exception_stack_frame.pc  = (unsigned long)tentry;    /* entry point, pc */
    stack_frame->exception_stack_frame.psr = 0x01000000L;              /* PSR */

    /* return task's current stack address */
    return stk;
}
```

帧里的字咱们一个个看。开头的一个循环把整个帧填成了 `0xdeadbeef`（第 78 到 81 行），调试的时候一眼就能认出哪些寄存器没有被恢复过，四个关键字段各管各的事，`r0` 放的是线程参数（第 83 行，所以 `main_thread_entry` 手里的 `parameter` 是从栈上来的），`lr` 放的是退出兜底 `_thread_exit`（第 88 行，它的本体在 `src/thread.c` 第 119 行起，咱们只记位置），`pc` 放的是线程入口（第 89 行），`psr` 放的是 `0x01000000`（第 90 行）。`0x01000000` 按架构手册的说法是置起 Thumb 位，手册不在咱们的工作副本里，这一层咱们按推定写。

帧的形状是两层的，`r4` 到 `r11` 八个字加上 `exception_stack_frame` 的八个字（同文件第 19 到 44 行的结构定义），前者是以后 PendSV 手工保存的部分，后者是硬件进异常时自动压栈的部分，所谓的异常帧，就是处理器进异常时压到栈上的八个字，内核在这里照着样子提前摆了一份。栈本身在建线程的时候还整段填满了 `#`（`src/thread.c` 第 210 行），`list_thread` 命令能报栈用量靠的就是它，这里咱们只记这一句，至于栈向上生长的分支（`src/thread.c` 第 214 到 217 行），Cortex-M 是走不到的，咱们也就不写了。

## 从挑完到开跑，中间隔着两段汇编

两段汇编里的第一段是 `rt_hw_context_switch_to`，它住在 `libcpu/arm/cortex-m3/context_gcc.S` 的第 129 到 169 行（GCC 版的汇编，IAR 与 Keil 各有自己的一份），`rt_system_scheduler_start` 把 to 线程的 `sp` 字段地址从 R0 递了进来，下面的几行是第一次切换的全部前置，咱们分两块贴。

```asm
rt_hw_context_switch_to:
    LDR     R1, =rt_interrupt_to_thread
    STR     R0, [R1]

    /* set from thread to 0 */
    LDR     R1, =rt_interrupt_from_thread
    MOV     R0, #0
    STR     R0, [R1]

    /* set interrupt flag to 1 */
    LDR     R1, =rt_thread_switch_interrupt_flag
    MOV     R0, #1
    STR     R0, [R1]

    /* set the PendSV and SysTick exception priority */
    LDR     R0, =SHPR3
    LDR     R1, =PENDSV_PRI_LOWEST
    LDR.W   R2, [R0,#0]             /* read */
    ORR     R1, R1, R2              /* modify */
    STR     R1, [R0]                /* write-back */

    LDR     R0, =ICSR               /* trigger the PendSV exception (causes context switch) */
    LDR     R1, =PENDSVSET_BIT
    STR     R1, [R0]
```

头四步咱们按着行数数下来，to 的指针记进了全局（第 130 到 131 行），from 清成了 0（第 134 到 136 行，PendSV 靠它跳过保存旧上下文的动作，这是第一次切换的钥匙），切换标志置成了 1（第 139 到 141 行），PendSV 与 SysTick 的等级摆到了最低（第 144 到 148 行，用的是 `SHPR3` 的高 16 位，`PENDSV_PRI_LOWEST` 的值是 `0xFFFF0000`，定义在同文件的第 27 行），以后的任务切换就只在别的中断都让路之后发生。第 150 到 152 行往 `ICSR` 写了挂起位，`ICSR` 的全名是中断控制与状态寄存器，写一位就把 PendSV 挂起来了，异常未必立刻就被取走了，空当里的活儿在第二块里。

```asm
    /* restore MSP */
    LDR     r0, =SCB_VTOR
    LDR     r0, [r0]
    LDR     r0, [r0]
    NOP
    MSR     msp, r0

    /* enable interrupts at processor level */
    CPSIE   F
    CPSIE   I

    /* ensure PendSV exception taken place before subsequent operation */
    DSB
    ISB

    /* never reach here! */
```

空当里的几行咱们接着看，第 155 到 159 行从 `VTOR` 读出了向量表的地址，再读表的第 0 字，把它装回了 `MSP`（主栈指针），`VTOR` 是改向量表位置的寄存器，而向量表就是硬件取栈指针与第一条指令地址的地方。取数的方式与讲向量表切换的那一篇里 MCUboot 的 `__set_MSP` 同源，MCUboot 是一个开源的启动程序库，两张表其实是同一张，这一步接的就是上一篇摆下的家底。第 162 到 163 行把中断放开了，第 166 到 167 行的 `DSB` 加 `ISB` 保证 PendSV 在后续指令以前被取走，第 169 行的注释写着 “never reach here!”，过了这一行，控制权就不再属于启动代码了。

第二段是真正干活的 `PendSV_Handler`（同文件第 85 到 121 行），咱们看它的开头，它存了 `PRIMASK` 再关中断（第 87 到 88 行），标志清了零（第 95 到 97 行），然后第 101 行的 `CBZ` 是关键，from 指针为 0 的时候就直接跳去装载，第一次切换走的正是这一跳，反正没有旧线程要保存的，咱们把它的前半贴出来。

```asm
PendSV_Handler:
    /* disable interrupt to protect context switch */
    MRS     R2, PRIMASK
    CPSID   I

    /* get rt_thread_switch_interrupt_flag */
    LDR     R0, =rt_thread_switch_interrupt_flag
    LDR     R1, [R0]
    CBZ     R1, pendsv_exit         /* pendsv already handled */

    /* clear rt_thread_switch_interrupt_flag to 0 */
    MOV     R1, #0
    STR     R1, [R0]

    LDR     R0, =rt_interrupt_from_thread
    LDR     R1, [R0]
    CBZ     R1, switch_to_thread    /* skip register save at the first time */

    MRS     R1, PSP                 /* get from thread stack pointer */
    STMFD   R1!, {R4 - R11}         /* push R4 - R11 register */
    LDR     R0, [R0]
    STR     R1, [R0]                /* update from thread stack pointer */
```

from 不是 0 的日常切换，第 103 到 106 行把旧线程的 R4 到 R11 压进了它的 PSP（线程自己用的栈指针），再把新的栈顶写回它的 `sp` 字段，第一次切换就是从第 101 行直接跳到第 108 行的，旧线程一个字都省了，这样的设计把第一次与以后统一在了同一个处理器里。装载的半段咱们贴在下面。

```asm
switch_to_thread:
    LDR     R1, =rt_interrupt_to_thread
    LDR     R1, [R1]
    LDR     R1, [R1]                /* load thread stack pointer */

    LDMFD   R1!, {R4 - R11}         /* pop R4 - R11 register */
    MSR     PSP, R1                 /* update stack pointer */

pendsv_exit:
    /* restore interrupt */
    MSR     PRIMASK, R2

    ORR     LR, LR, #0x04
    BX      LR
```

出口咱们对着第 108 到 121 行数完，取的是 to 线程的 `sp`，弹出了 R4 到 R11，把栈指针装进了 PSP（第 108 到 114 行），恢复了中断（第 118 行），第 120 行的 `ORR LR, LR, #0x04` 把 LR 的 bit2 置了 1，第 121 行的 `BX LR` 执行了异常返回，处理器回了线程模式、改用了 PSP，硬件自动把八个字从 PSP 上弹回了寄存器，弹出来的 pc 就是前面摆进栈帧的线程入口，控制权在这一步落进了 `main_thread_entry` 手里。异常返回的硬件弹栈行为属于架构机制，源码里能看到的只有装 PSP 加 `BX LR` 这两下，咱们把写到的边界就放在这里。

## FreeRTOS 把选人的活挪到了创建期

对照腿咱们换到 FreeRTOS。腿是咱们给前后两半起的叫法，前半走的是 RT-Thread，后半对照的就是 FreeRTOS，提交还是开头报过的 `54c60e7cbab7`。它建任务时摆帧的函数是 `pxPortInitialiseStack`（`portable/GCC/ARM_CM3/port.c` 第 182 到 199 行），注释开门见山地交代了意图，说是要把栈装成任务刚被调度器打断过的样子（`tasks.c` 第 1950 到 1952 行），调用的位置在 `prvInitialiseNewTask` 的第 1996 行，CM3 端口没开 MPU（内存保护单元）包装与栈溢出检查的字段，走的就是这个分支。帧里关键的还是四个字段，xPSR 用的是 `0x01000000`（第 189 行），PC 放的是任务函数的地址并且把 bit0 清掉了（第 191 行，掩码 `portSTART_ADDRESS_MASK` 的值是 `0xfffffffe`，第 88 到 90 行的注释引的是 Cortex-M 规范），LR 放的是退出兜底（第 193 行，默认给的是第 107 到 111 行的 `prvTaskExitError`，它的本体从第 202 行起是断言加关中断的死循环），R0 放的是参数（第 195 行）。对照咱们放在这里，RT-Thread 把整个帧填满了 `0xdeadbeef` 再改四个字段，FreeRTOS 只写用得到的字段，其余的就不填了。

选人的位置两家不同，这是本篇要害的对照。FreeRTOS 在创建期就把当前任务定了下来，`xTaskCreate` 每建一个任务都走 `prvAddNewTaskToReadyList`（`tasks.c` 第 2040 到 2114 行的单核版），调度器还没跑的时候，第 2073 行的比较是 `<=`，新任务的等级数字不比当前的大，它就顶替当前的，注释写的是当前的位子给创建到当下为止等级最高的任务（第 2068 到 2070 行），同等级的时候后建的顶替早建的，这个细节咱们要留着，它决定了第一个任务到底是谁。`pxCurrentTCB` 是内核指着当前任务的指针，TCB 的全名是任务控制块，是内核记一个任务全部家当的结构，栈顶就是它的第一个成员，空闲任务走的也是这个分支（它的等级是 0，`include/task.h` 第 210 行的 `tskIDLE_PRIORITY`），应用建过等级 1 以上的任务，空闲任务就顶不掉现有的位子。RT-Thread 的做法是启动那一刻扫就绪位图挑人，FreeRTOS 在创建结束时就比完了，启动的时候不再挑，异常直接装载比出来的结果，这个分工咱们下一节兑成代码。

## 从 vTaskStartScheduler 到 svc 0

启动的入口是 `vTaskStartScheduler`（`tasks.c` 第 3742 到 3844 行），它把空闲任务建了出来（第 3756 行，本体是第 3588 行起的 `prvCreateIdleTasks`），配了 `configUSE_TIMERS` 的话再建定时器任务（第 3762 行），哪一路建不出来就进第 3832 行的断言。FreeRTOS 的各 `config` 取值，住的地方是应用侧的 FreeRTOSConfig.h，这个文件在本仓是找不到的，所以取值咱们一律不背书，咱们只说门是哪一个。建成了才关中断（第 3787 行，注释交代第一次任务开跑时栈上的状态字会把中断自动放回来），然后第 3818 行把 `xPortStartScheduler()` 调了下去。

端口层的活儿咱们按顺序数。`xPortStartScheduler` 在 `port.c` 的第 268 到 415 行，开着 `configCHECK_HANDLER_INSTALLATION` 的时候，它查的头一件是向量表，SVCall 的槽（第 11 号）必须是 `vPortSVCHandler`，PendSV 的槽（第 14 号）必须是 `xPortPendSVHandler`（比对的代码在第 299 到 300 行，槽号的宏在第 61 到 62 行），注释写明了，VTOR 没指对的应用会在这一步断下来（第 296 到 298 行）。等级位数的探测（第 304 到 386 行）是探芯片有几个等级位的自检，它跟第一个任务没有直接的关系，咱们一句带过。接着第 388 到 392 行摆中断的等级，PendSV 与 SysTick 进了 `SHPR3` 摆到最低，`SHPR2` 被整个清成了 0，SVC 的等级位就在 `SHPR2` 的高 8 位里，清 0 以后 SVC 的等级就是最高的，注释的原话是 “make SVCall the highest priority”，然后 SysTick 在第 396 行配了起来（也就是给调度器供节拍的系统节拍定时器），第 399 行清了临界区计数，第 402 行 `prvPortStartFirstTask()` 上了场。

`prvPortStartFirstTask`（第 247 到 262 行）做的四件事咱们对着行数数，从 `VTOR` 两重间接读出向量表第 0 字装回了 `MSP`（第 250 到 253 行，与 RT-Thread `context_gcc.S` 的第 155 到 159 行是同一个取数方式），把中断放开了（第 254 到 255 行），跑的是 `DSB` 加 `ISB`（第 256 到 257 行），最后在第 258 行放了 `svc 0`，处理器进了 SVCall 异常，SVC 装载第一个任务的本体是 `vPortSVCHandler`（`port.c` 第 228 到 244 行），咱们贴出来。

```c
void vPortSVCHandler( void )
{
    __asm volatile (
        "   ldr r3, =pxCurrentTCB           \n" /* Restore the context. */
        "   ldr r1, [r3]                    \n" /* Get the pxCurrentTCB address. */
        "   ldr r0, [r1]                    \n" /* The first item in pxCurrentTCB is the task top of stack. */
        "   ldmia r0!, {r4-r11}             \n" /* Pop the registers that are not automatically saved on exception entry and the critical nesting count. */
        "   msr psp, r0                     \n" /* Restore the task stack pointer. */
        "   isb                             \n"
        "   mov r0, #0                      \n"
        "   msr basepri, r0                 \n"
        "   orr r14, #0xd                   \n"
        "   bx r14                          \n"
        "                                   \n"
        "   .ltorg                          \n"
        );
}
```

`svc 0` 落进来以后咱们逐行看，第 231 到 233 行读的是全局指针 `pxCurrentTCB`，它指着的 TCB 的第一个成员就是任务栈顶，前面摆帧与比人两个决定在这一行汇了合，第 234 行弹出了 R4 到 R11，第 235 行把剩下的栈顶装进了 PSP，第 237 到 238 行清了 `BASEPRI` 放开了中断。第 239 行的 `orr r14, #0xd` 把返回地址动成了回线程模式、改用 PSP 的形状，逐位的含义手册不在仓里，咱们不展开，第 240 行的 `bx r14` 执行了异常返回，硬件从 PSP 弹回了八个字，pc 就是摆进栈的任务函数，任务从这里就开跑了，终点咱们到末节并排写。

第一次走的门是 SVC，以后换任务就全走 PendSV 了，这是两家的核心对照。FreeRTOS 的 `xPortPendSVHandler`（`port.c` 第 455 到 488 行）存了旧任务的 R4 到 R11 并把新的栈顶写回 TCB，调 C 函数 `vTaskSwitchContext` 换了 `pxCurrentTCB`（换人的动作在 `tasks.c` 第 5273 行的宏里，宏体咱们不展开），再从新的 TCB 装载新任务。RT-Thread 那边第一次与以后走的都是 PendSV，FreeRTOS 这边第一次走的是 SVC、以后走的是 PendSV，加上挑人时机的不同，两家的差别咱们数下来就是这几处。

## 走不通的时候

走不通的情形咱们挑两类说。头一类出在 FreeRTOS 自己的堆上，空闲任务或定时器任务建不出来（`prvCreateIdleTasks()` 或 `xTimerCreateTimerTask()` 返回了非 `pdPASS`）的时候，第 3771 行的判断就不成立，走进了第 3827 到 3833 行的 else 分支，第 3832 行的 `configASSERT` 断了下来，注释写明了，内核起不来的时候，只可能是空闲或定时器任务的堆不够（第 3829 到 3831 行）。断言关掉的构建里 `vTaskStartScheduler` 会返回到应用的 `main()`，调度器没有起来的话，第一个任务自然也就没跑了。

另一类就要隐蔽得多了，出在 RT-Thread 的向量表上，因为 RT-Thread 没有用来查表的断言，参考板的向量表里放 PendSV 入口的那个位置要是没指向 `context_gcc.S` 的 `PendSV_Handler`，比如应用写了同名函数把它盖掉了（air32f103 的启动汇编 `startup_air32f10x.s` 第 228 到 229 行就把 `SVC_Handler` 弱别名到了 `Default_Handler`，弱符号覆盖是启动汇编里常见的做法），`rt_hw_context_switch_to` 第 150 到 152 行照常触发了，异常落进填错的函数，填的是 `Default_Handler` 的时候就是它的死循环（讲向量表切换的那一篇采过 `startup_air32f10x.s` 第 119 到 121 行），调度器启动那一刻挂进了死循环，main 线程就永远没跑了，而全程没有一声报错。`VTOR` 指错了表的时候同样的安静，第 155 到 159 行无条件从错表读了第 0 字装 `MSP`，这一步是核到的代码，此后的中断在错栈上跑属于机制推理，咱们按推定写，对照之下 FreeRTOS 断言开着的时候，第 299 到 300 行的断言还能把向量表没接对抓出来，两边的差别咱们记下了。

## 终点、确认的手段与证据

两条腿的终点咱们并排放在这里，RT-Thread 走到了 `context_gcc.S` 第 120 到 121 行的异常返回，控制权落进了 `main_thread_entry`，用户的 `main()` 在 `src/components.c` 第 202 行被调到了，FreeRTOS 走到了 `port.c` 第 240 行的 `bx r14`，控制权落进了创建期比出来的那个任务函数。确认的手段咱们分开两件事说，要问第一个任务真的执行了没有，源码给的是机制与手段，RT-Thread 看的是用户 `main()` 里的代码跑没跑（参考板的配置下跑的就是它），FreeRTOS 看的是被装载进 PSP 的任务函数体跑没跑，版本横幅是不能当证据的，`rt_show_version()` 在调度器启动以前就打出来了（`src/components.c` 第 252 行），屏幕上有横幅只说明内核走到了启动的半路，两件事咱们不混在一起。

证据的等级咱们照实报，本篇只看了源码，两个内核咱们都没有构建过，QEMU 与真正的开发板上也没有跑过。异常返回的硬件弹栈、`0x01000000` 的 Thumb 位含义，出处都在 ARM 的架构手册里，手册不在咱们的工作副本，本仓内的直接证据是两家的返回指令加栈帧里的 pc 字段，这几处咱们都按推定表述，FreeRTOS 各 `config` 的取值本篇一律不背书。

Cortex-M 上的这段路到第一个任务落地就算走完了，下一篇咱们离开 Cortex-M 换到 arm64，看启动程序怎么把 Linux 内核带起来，设备树、内核参数与早期文件系统怎么传，都在[U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](36-u-boot-boots-arm64-linux.md)的那一篇里，booti 是 U-Boot 里启动 arm64 内核镜像的命令，咱们从它的准备过程接着走。
