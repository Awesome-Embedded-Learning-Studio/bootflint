---
title: "01 · 从复位到首个任务或内核入口：一条启动链怎么划段"
description: "读 bootflint 的启动代码，从向量表到 bl main，再对照 RT-Thread 和 U-Boot 各自在哪一行把处理器交给第一个线程和 board_init_r，U-Boot 这条停在 main_loop，读完会把一条启动链划成几段并说清每段交接的内容"
chapter: 1
order: 1
platform: cortex-m
difficulty: beginner
language: c
tags:
  - boot-chain
  - cortex-m
  - reset-handler
  - u-boot
---

# 从复位到首个任务或内核入口：一条启动链怎么划段

本册是 bootflint（咱们自己在写的启动程序，bootloader）的总纲，咱们从复位那一刻一路读到应用或内核接手为止。启动链说的是复位以后依次把处理器交下去的一串程序，链上由同一个程序负责的那一段，笔者在本册里就叫它“段”。划段的界线只有一条，就是看谁把处理器交给了谁。每条链笔者都列启动那一段的三件事，它从上一段接到了什么，它自己改了什么，它给下一段留下了什么。

本册读的第三方源码是五个固定提交的工作副本，咱们逐篇会碰到 MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版）和 FreeRTOS-Kernel（FreeRTOS 是一个开源的实时操作系统内核，这是它内核的仓库）的代码，也会碰到 RT-Thread、U-Boot 和 GRUB 的，RT-Thread 是一个开源的实时操作系统，咱们读的是它的主仓库，内核放在它的 `src/` 目录下。它们都是浅克隆的副本（只拉了最近的历史，没拉完整的记录），而且子模块没拉（仓库里引用的别的仓库没下载下来），咱们没有在本册里构建过它们，它们也不算一个跑通了的组合。

每一篇讲的都只有一条主路径，对照是笔者另外拉的，写明读的是哪个项目、哪个提交、哪个配置，起点写的是哪个文件或函数，终点写的是哪个能解释清楚的状态。各板型、配置和驱动的变体留给后面的三册专题（讲实时操作系统的专题册、U-Boot 册和 GRUB 册），总纲里笔者只在结尾指一下。

拿到一条启动链以后咱们要能把它划成几段，会找到每一段在源码里的起点和终点。本册的受众假设是会 C 的基本语法、用过命令行，读者读过 [bootflint 旅程](../../../journey/index.md)里带咱们写最小固件、点亮串口的那一章也行，写过等价的 Cortex-M 最小固件也行。笔者不要求读者用过 U-Boot、GRUB 和实时操作系统（RTOS），也不要求读者会 C++。

本篇假设咱们手边有 bootflint 的工作副本，能打开 [`src/startup.S`](../../../../src/startup.S) 对着咱们的行号看。主路径是 bootflint 自己的启动代码，起点是第 13 到 14 行的向量表（Cortex-M 复位时读的表，硬件从它取栈指针和第一条指令的地址），终点是第 37 行的 `bl main`，跑在 QEMU 里的板子 `mps2-an385` 上，用的处理器是 Cortex-M3。这是本册里最短的一条链，所以笔者再拉两条长的来做对照，一条是 RT-Thread 的，一条是 U-Boot 的。复位硬件交出了处理器以后，咱们看到的只有启动代码和 `main` 两段。这两段中间的交接只有一处，它的位置就是 `bl main` 那一行。全篇的行号都对着各自的提交，其中 bootflint 的行号对着写本篇时工作区里的版本。

## 复位那一刻，硬件已经备好了栈指针和第一条指令

按 Cortex-M3 的架构约定，复位时硬件从地址 0 取两个 32 位的字，第 0 字装进 `MSP` 当栈指针的初值，第 1 字放的就是复位向量，也就是复位以后第一条指令的入口地址，硬件就直接跳过去执行了。栈指针是函数调用时临时数据存放的位置，写寄存器名的时候用 `MSP`。bootflint 自己的注释也是这么写的，笔者把它标在 `src/startup.S` 第 3 到 4 行和 `src/linker.ld` 第 3 到 4 行，不过它们都只是注释，硬件行为本身的出处是 ARMv7-M 架构参考手册（ARM DDI 0403E），笔者这里没有引它的原文。

地址 0 上放着的就是向量表，因为链接脚本把它排在了最前面，链接脚本就是告诉链接器把各个节（section）放到哪里的文件。`src/linker.ld` 是按 QEMU 里的板子的布局写的，第 13 行把 `FLASH` 的起点定在 `0x00000000`，第 21 行 `KEEP(*(.vectors))` 排在 `.text` 的最前面，所以 `.vectors` 段正好从 0 开始。咱们再对着第 48 行核一下，`_estack = ORIGIN(RAM) + LENGTH(RAM)` 把栈顶定在了 RAM 末端，向量表第 0 字填的就是它。

所以进入启动代码的时候，起点是这样的，每条笔者都给出处：

- 栈指针初值已经由硬件从向量表第 0 字装进 `MSP`（`src/startup.S` 第 13 行，`src/linker.ld` 第 48 行）。
- 处理器正在执行向量表第 1 字指向的 `Reset_Handler`（`src/startup.S` 第 14 行，`src/linker.ld` 第 9 行 `ENTRY(Reset_Handler)`）。
- 有初值的全局变量还在 Flash 里，RAM 里对应的位置还没填（`src/linker.ld` 第 28、36 行）。
- 没初值的全局变量所在的 `.bss` 没人写过（`src/linker.ld` 第 38 行）。
- 时钟和串口都没碰，留给 `main` 自己处理（`src/main.c` 第 5 行 `uart_init()`）。

两条对照链的起点笔者往后挪了一点。RT-Thread 的对照链咱们从 `entry()` 算起，因为调用 C 入口 `entry()` 的 STM32 启动汇编不在工作副本里。U-Boot 的对照从它的汇编入口 `reset` 调 `_main` 的那一行算起，那时候的栈还没设，全局数据（U-Boot 里叫 `gd`）的那块地方也还不存在。

## 向量表和 `Reset_Handler` 把全局变量备好

笔者把位置定在 bootflint 的 `src/startup.S` 第 12 到 36 行，让它生效的是 `CMakeLists.txt` 第 12 行把 `src/startup.S` 列进 `bootflint.elf`，第 20 行给的 `-mcpu=cortex-m3 -mthumb`，第 48 行给的 `-M mps2-an385`。
```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */

.section .text
.thumb_func
.global Reset_Handler
Reset_Handler:
    /* 拷贝 .data 初值:从 Flash 里的映像(_sidata)搬到 RAM(_sdata.._edata) */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:  cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:  /* 清零 .bss(_sbss.._ebss),C 标准要求未初始化全局变量读出为 0 */
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
```

向量表的两个字在第 13 到 14 行（第 12 行只是 `.section .vectors` 的段开关），咱们对着第 14 行的注释往下看。第 0 字 `_estack` 是 RAM 末端的地址，第 1 字 `Reset_Handler` 放的是复位向量，注释说的是 `.thumb_func` 让 bit0 为 1，表示的是 Thumb 态，也就是 Cortex-M 执行 Thumb 指令集时的状态。`Reset_Handler` 的主体是两个循环。第一个循环把 `.data` 的初值从 Flash 复制到 RAM，`r0`、`r1`、`r2` 分别装的是 `_sidata`、`_sdata`、`_edata` 的地址，每转一圈就把读写地址各加 4。第二个循环清的是 `.bss`，`_sbss` 到 `_ebss` 之间的每一个字都写成 0。两个循环的判断都是 `cmp r1, r2` 加 `bcs`，`r1` 不小于 `r2` 了就跳出，所以 `.data` 或 `.bss` 的区间为空的时候，对应的循环一次都不执行，其余的地方没有条件分支。

有初值的全局变量存在 Flash 里，得搬到 RAM 里才改得了，没初值的要自己写 0，两件事硬件都不替咱们做。

## `bl main` 是启动代码把处理器交给 C 程序的那一行

启动代码的终点是 bootflint 的 `src/startup.S` 第 37 到 39 行，配置同上一节的，笔者把它贴在这里。
```asm
4:  bl main
    /* main 不该返回。真返回了就停在这里,免得 CPU 继续执行后面的无关内容 */
    b .
```

`bl main` 跳到了 C 函数 `main`，它就是 `src/main.c` 第 4 到 9 行的那个函数。`main` 做的是三件事：初始化串口，打印的是一行字，最后停在了 `while (1)` 里。启动代码到这里就把处理器交给了 `main`，它给 `main` 留下的是栈指针在 RAM 末端、全局变量能用，而时钟和串口都还没动，初始化的活儿留给了 `main` 自己。贴出来的第 37 到 39 行里没有条件跳转，`main` 返回以后落到的是 `b .` 那一行，原地跳，走不通的时候是什么样子，咱们到讲失败场景的时候再说。

## RT-Thread 把用户的 `main` 放进线程，再由调度器切过去

RT-Thread 的 C 入口只做一件事，笔者读的是提交 `b3e0697cd21d` 的 `src/components.c` 第 165 到 169 行，读的路线是从 C 入口 `entry()` 到第一个线程开跑。GCC 下的 C 入口叫 `entry`，它做的事只有调 `rtthread_startup()`。同一文件第 145 到 162 行是别的两种 C 编译器 ARMCC 和 IAR 下的另两个入口（`$Sub$$main`、`__low_level_init`），都调的是同一个函数。调 `entry()` 的那段启动汇编不在工作副本里，所以咱们从 `entry()` 算起，不假装看过它前面的东西。

> 笔者读的板子是 Blue Pill（一块用 STM32F103 芯片的小开发板），配置来自 `bsp/stm32/stm32f103-blue-pill/rtconfig.h` 第 124 行的 `RT_USING_USER_MAIN`（`bsp/` 是 RT-Thread 放各块板子支持代码的目录），编译器宏用的是 `__GNUC__`。

`rtthread_startup()` 的开头笔者贴在下面，出处是 `src/components.c` 的第 239 到 249 行。
```c
int rtthread_startup(void)
{
#ifdef RT_USING_SMP
    rt_hw_spin_lock_init(&_cpus_lock);
#endif
    rt_hw_local_irq_disable();

    /* board level initialization
     * NOTE: please initialize heap inside board initialization.
     */
    rt_hw_board_init();
```

函数开头关的是本地中断，然后才调了 `rt_hw_board_init()`，这是板级初始化的第一行 C 代码，它不直接调用户的 `main`。板级初始化那一层（针对这一块板子的代码，和内核自己的初始化相对）在 `bsp/stm32/libraries/HAL_Drivers/drv_common.c` 的第 191 到 212 行，范围从 `rt_hw_board_init()` 的函数头到第 212 行那个 `#endif` 为止，第 204 行调了 `HAL_Init()`，第 207 行配置的是系统时钟（`SystemClock_Config()`），第 209 到 212 行是包着堆初始化的 `#if defined(RT_USING_HEAP)`，开了它的板子上第 211 行调了 `rt_system_heap_init()`。咱们回到 `rtthread_startup` 以后，它做的还有打印版本（第 252 行）、初始化定时器系统（第 255 行）、初始化调度器（第 258 行），也就是说内核自己的初始化排在板级之后。`RT_USING_SMP` 在 Blue Pill 是没开的（`bsp/stm32/stm32f103-blue-pill/.config` 第 115 行），它的 `rtconfig.h` 里也找不到 `RT_USING_SIGNALS` 的定义，所以 `src/components.c` 里两个 `#ifdef` 包住的行都不编译，一个是第 241 到 243 行的 `#ifdef RT_USING_SMP`，另一个是第 260 到 263 行的 `#ifdef RT_USING_SIGNALS`。

板级和内核的初始化到第 258 行做完了，往后笔者核对的是建线程，用户的 `main` 就是在那个线程里跑的。建线程的代码在另一个函数 `rt_application_init()` 里，位置是 `src/components.c` 的第 214 到 217 行，配置是 `RT_USING_HEAP` 和 `RT_USING_COMPONENTS_INIT`（`rtconfig.h` 的第 103、123 行）。
```c
#ifdef RT_USING_HEAP
    tid = rt_thread_create("main", main_thread_entry, RT_NULL,
                           RT_MAIN_THREAD_STACK_SIZE, RT_MAIN_THREAD_PRIORITY, 20);
    RT_ASSERT(tid != RT_NULL);
```

`rtthread_startup()` 的第 271 行调了 `rt_application_init()`，后者用 `rt_thread_create()` 建一个叫 `main` 的线程（线程入口是 `main_thread_entry`），第 230 行的 `rt_thread_startup(tid)` 把它放进了就绪队列（等着调度器来挑的线程排成的队）。线程真跑起来的时候，第 192 行的 `rt_components_init()` 排在用户 `main()` 的前面（第 202 行）。`rt_application_init()` 函数头的注释（第 207 到 208 行）写明的是，这个线程在调度器启动以前是不会跑的。没开 `RT_USING_HEAP` 的板子走第 219 到 227 行 `rt_thread_init()`，用的是静态数组当栈，而 `rt_thread_create` 返回 `RT_NULL` 的时候断言（条件不成立就把程序停下的检查）触发，走不通的时候咱们再说它。

真正把处理器交出去的是 `rt_system_scheduler_start()`，笔者这次读的是 `src/scheduler_up.c` 第 252 到 266 行，提交笔者还是用的 `b3e0697cd21d`。

> Blue Pill 的 `.config` 第 115 行把 `RT_USING_SMP` 关着，RT-Thread 的构建脚本 `src/SConscript` 第 26 到 27 行据此不编译 `scheduler_mp.c`，`rtthread_startup()` 里调 `rt_system_scheduler_start()` 的那一行笔者留在 `src/components.c` 第 283 行。
```c
    to_thread = _scheduler_get_highest_priority_thread(&highest_ready_priority);

    rt_cpu_self()->current_thread = to_thread;

    /* flush critical switch flag */
    CLR_CRITICAL_SWITCH_FLAG();

    rt_sched_remove_thread(to_thread);
    RT_SCHED_CTX(to_thread).stat = RT_THREAD_RUNNING;

    /* switch to new thread */

    rt_hw_context_switch_to((rt_uintptr_t)&to_thread->sp);

    /* never come back */
```

`rtthread_startup()` 到末尾才调了它，前面建完了 main 线程、定时器线程和空闲线程，笔者把这几个初始化标在第 271 到 280 行，而调用点是第 283 行。`rt_system_scheduler_start()` 挑的是 `highest_ready_priority` 对应的那个就绪线程，标成了 `RT_THREAD_RUNNING`，最后的 `rt_hw_context_switch_to` 拿到线程栈指针的地址，注释写明了不再回来。

RT-Thread 的对照对咱们来说到这里就是终点了。处理器的执行权从启动函数交给了线程，前面 `rt_thread_create()` 建的那个 main 线程的入口此刻才开始跑。`rt_hw_context_switch_to` 的汇编实现本篇没走到。调度器切线程的那一步属于[RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了](../07-handing-over/35-rtos-first-task.md)的那一篇要讲的，笔者在这里只指到这一步。

## U-Boot 的 `_main` 设一次栈、换一次栈才进 `main_loop()`

U-Boot 也是硬件从向量表里取第一条指令的，不过它把进 C 以前和进 C 以后分成了 `_main` 和 `board_init_f`，栈在 `crt0.S` 第 106 到 109 行设了一次，到第 135 到 138 行又换了一次。入口在 `arch/arm/lib/vectors.S` 的第 21 到 26 行，异常表的第一项是 `b reset`，`reset` 做完了协处理器的初始化才调 `_main`，协处理器是 ARM 上管缓存和内存管理那类事务的辅助单元，笔者不展开它。咱们看的调用点是 U-Boot 的 `arch/arm/cpu/armv7/start.S` 第 133 行，内容笔者念出来就是一行 `bl _main`，读的路线是从 C 入口 `_main` 到 `main_loop()`。

> 笔者读的 U-Boot 提交是 `40bafcab3bea`，配置是 `configs/qemu_arm_defconfig` 第 1 行的 `CONFIG_ARM`，读者要核对的话，全篇 U-Boot 的行号都对着它。

`arch/arm/lib/crt0.S` 头部注释（第 21 到 57 行）按步骤写了 `_main` 要做的事：设栈、调 `board_init_f()`，而后是重定位（把程序搬到别处再跑）、清 BSS 和调 `board_init_r()`。这里的 BSS 就是没初值的全局变量所在的 `.bss` 段。`CONFIG_ARCH_K3` 的板子不走 `b reset`，跟咱们看的 QEMU ARM 没有关系。

`_main` 在 `crt0.S` 的第 106 到 109 行把 `sp` 设成了 `SYS_INIT_SP_ADDR` 并做 8 字节对齐，笔者把值的出处也标出来，是 `configs/qemu_arm_defconfig` 第 6 行的 `CONFIG_CUSTOM_SYS_INIT_SP_ADDR=0x40200000`。它第 110 行调了 `board_init_f_alloc_reserve`，在栈顶留出 `gd` 的位置，第 113 行把 `gd` 的地址放进了 `r9`，第 114 行调了 `board_init_f_init_reserve`，再往后的才是第 125 行的 `bl board_init_f`，这些行号的出处都是 `arch/arm/lib/crt0.S`。被调的 `board_init_f` 在 `common/board_f.c` 的第 1090 到 1098 行。
```c
void board_init_f(ulong boot_flags)
{
	struct board_f boardf;

	gd->flags = boot_flags;
	gd->flags &= ~GD_FLG_HAVE_CONSOLE;
	gd->boardf = &boardf;

	initcall_run_f();
```

`board_init_f` 在正常路径上只调了 `initcall_run_f()` 一个函数，调用点在贴出来的第 1098 行。咱们接着看 `initcall_run_f()`，它的定义在 `common/board_f.c` 第 934 行起，初始化表（U-Boot 叫 initcall）就装在它的里面，顺序是写死的，每项都是用 `INITCALL()` 宏包起来的，内容是按配置裁剪的，比如第 942 到 943 行的 `fdtdec_setup` 要有 `OF_CONTROL` 才编进去。后半段第 1029 行的 `dram_init_banksize` 算的是外部 DRAM（内存颗粒），第 1031 行的 `setup_dest_addr` 算的是重定位的目标地址。

咱们看初始化表跑完以后 `board_init_f` 是正常返回的，因为 ARM 上第 1085 到 1087 行的 `jump_to_copy` 和第 1100 到 1105 行的 `hang()` 都不编译，所以 `board_init_f` 回到了 `_main`。

`board_init_f` 在 `gd` 里算好了新栈、新 `gd` 和目标地址，接下来 `_main` 的任务就是按这些值换栈，笔者读的是 `arch/arm/lib/crt0.S` 第 135 到 138 行，配置同前面讲 `_main` 入口时的一样，用的还是 `CONFIG_ARM`。
```asm
	ldr	r0, [r9, #GD_START_ADDR_SP]	/* sp = gd->start_addr_sp */
	bic	r0, r0, #7	/* 8-byte alignment for ABI compliance */
	mov	sp, r0
	ldr	r9, [r9, #GD_NEW_GD]		/* r9 <- gd->new_gd */
```

咱们看这四行，前三行把 `gd->start_addr_sp` 写进了 `sp`，第四行把 `gd->new_gd` 写进了 `r9`。换完了栈，`crt0.S` 第 159 到 165 行跳到的是 `relocate_code`，它把 U-Boot 自己从链接地址复制到 `gd->relocaddr`，第 159 行取的就是这个目标地址。
```asm
	ldr	r0, [r9, #GD_RELOCADDR]		/* r0 = gd->relocaddr */
#if defined(CONFIG_SKIP_RELOCATE_CODE)
	bl	relocate_code
#else
	b	relocate_code
#endif
here:
```

回到 `here:` 以后咱们接着看，`relocate_code` 在此以前已经把 U-Boot 整个复制到了 DRAM 顶部，第 178 到 179 行的 `CLEAR_BSS` 把 BSS 清了零。清零会把 `board_init_f` 这一步里改过的全局变量抹掉，所以 `board_init_f` 运行期间（`crt0.S` 第 114 到 125 行那一带，调用的是第 125 行）全局变量不能用，状态都记在了 `gd` 里，而原因在 `crt0.S` 的顺序里，清零是排在 `board_init_f` 之后的。`doc/develop/init.rst` 第 47 到 48 行写的就是它，说 BSS 此时是不可用的，所以全局变量和静态变量都不能用，能用的只有栈变量和 `global_data`。再往下的第 190 到 199 行跳到了 `board_init_r`。
```asm
	/* call board_init_r(gd_t *id, ulong dest_addr) */
	mov     r0, r9                  /* gd_t */
	ldr	r1, [r9, #GD_RELOCADDR]	/* dest_addr */
	/* call board_init_r */
#if CONFIG_IS_ENABLED(SYS_THUMB_BUILD)
	ldr	lr, =board_init_r	/* this is auto-relocated! */
	bx	lr
#else
	ldr	pc, =board_init_r	/* this is auto-relocated! */
#endif
```

`r0` 传的是 `gd`，`r1` 传的是目标地址，注释写 `board_init_r` 是自动重定位过的，所以跳的是 RAM 里的 `board_init_r`。`CONFIG_SKIP_RELOCATE_CODE` 开了用的是 `bl`，否则用的是 `b`，`SYS_THUMB_BUILD` 开了用的是 `bx lr`，否则用的是 `ldr pc`。bootflint 的代码在 Flash 里原地跑，而 U-Boot 把自己整个复制到 DRAM 顶部再跑，复制的时候栈和全局数据跟着换了位置。笔者认为 `board_init_f` 和 `board_init_r` 之间划的段界，就是重定位前和重定位后的分界。

重定位以后的那一段笔者跟着读 `common/board_r.c`，`board_init_r` 在开头的第 779 到 788 行把串口和日志标成了不可用，注释说重定位前的驱动占的内存没了，然后在第 806 行调了 `initcall_run_r()`，它用的初始化表和 `initcall_run_f` 用的是同一种结构，表里最后一项是第 776 行的 `INITCALL(run_main_loop)`。结尾的第 806 到 809 行笔者贴在下面（配置 `CONFIG_ARM`）。
```c
	initcall_run_r();

	/* NOTREACHED - run_main_loop() does not return */
	hang();
```

`run_main_loop`（`common/board_r.c` 第 570 到 586 行）在进循环以前调了第 578 行的 `event_notify_null(EVT_MAIN_LOOP)`，那是 U-Boot 的事件通知接口（`common/event.c` 第 160 行），它具体通知了谁本篇就不展开了。返回零了才进第 582 到 585 行的 `for (;;)` 循环，咱们对着循环看，里面反复调的是 `main_loop()`。`board_init_r` 的第 796 到 803 行按架构分支决定 `gd = new_gd`，ARM 走的是第 801 行的条件，所以 ARM 上这一句赋值是不执行的。`doc/develop/init.rst` 的第 80 到 84 行写明了这一段的状态，也就是 `gd` 可用了，SDRAM 可用了，BSS 可用了，最后进了 `main_loop()`。本篇就停在 `common/board_r.c` 第 584 行的 `main_loop()`。

## 走不通的时候，三条链各自停在哪一行

咱们照着代码推下去，现象是什么都没有：`main` 返回以后，启动代码第 39 行的 `b .` 只是跳回它自己这一行，它既不去调用什么打印，也不返回什么错误码。触发它的条件是 `src/main.c` 的 `main` 没在 `while (1)` 里停住，执行到了 `return 0`。

U-Boot 的 `board_init_f` 里，初始化表的任何一项返回非零，拦下它的是 `include/initcall.h` 第 15 到 22 行的宏，笔者把宏贴在下面（提交 `40bafcab3bea`），宏调的 `hang()` 在 `lib/hang.c` 第 28 行与第 33 到 34 行。
```c
#define INITCALL(_call) \
	do { \
		if (_call()) { \
			printf("%s(): initcall %s() failed\n", __func__, \
			       #_call); \
			hang(); \
		} \
	} while (0)
```

结果是宏里打印哪一项失败了，`hang()` 接着打印的是 `### ERROR ### Please RESET the board ###`，然后就空转停住了。咱们没核 `board_init_f` 早期的 `printf` 有没有串口可用，它取决于串口项在表里的位置靠不靠前。

RT-Thread 建不出 main 线程的时候会走到哪里，笔者核过了，能走到的是 `rt_assert_handler` 这一步，因为 Blue Pill 的 `rtconfig.h` 第 83 行开着 `RT_DEBUGING_ASSERT`，`include/rtthread.h` 第 821 到 825 行的 `RT_ASSERT` 宏展开后调的就是它。`rt_assert_handler` 是 RT-Thread 处理断言失败的函数，函数头在 `src/kservice.c` 的第 1570 行。打印并停住这一步能走到的前提只剩没装 `rt_assert_hook`，笔者认为剩下要看的只有钩子那一步。`rt_assert_hook` 是 `include/rtthread.h` 第 817 行声明的一个回调函数指针，装了它，断言失败的时候就改调它。触发条件是 `RT_USING_HEAP` 开着的板子上，堆放不下 `RT_MAIN_THREAD_STACK_SIZE`（Blue Pill 的 `rtconfig.h` 第 125 行是 2048）加线程控制块，`rt_thread_create` 返回的是 `RT_NULL`。代码走到了 `src/components.c` 第 217 行的 `RT_ASSERT(tid != RT_NULL)`，断言失败了就进 `rt_assert_handler`，一直走到 `src/kservice.c` 的第 1585 到 1587 行（提交 `b3e0697cd21d`）。
```c
            rt_kprintf("(%s) assertion failed at function:%s, line number:%d \n", ex_string, func, line);
            rt_backtrace();
            while (dummy == 0);
```

`src/kservice.c` 第 1574 行的 `rt_assert_hook == RT_NULL` 成立时打印的是断言位置和回溯（`rt_backtrace()` 打出来的调用链），然后就停住了。笔者在 Blue Pill 的板级目录和内核目录里没找到调用 `rt_assert_set_hook`（装钩子要调的那个函数）的地方，按源码看钩子是没装的，第 1574 行走的是没装钩子的那个分支。

## 终点与交接：三条链各接到什么、改了什么、留下什么

咱们按谁把处理器交给谁来划段。bootflint 的链在 `bl main` 那一行只有一处交接，启动代码在那里把处理器交给了 `main`。RT-Thread 从 `entry()` 起的交接在 `rt_hw_context_switch_to`，启动函数把处理器交给了线程。U-Boot 的交接在 `_main` 跳到 `board_init_r` 的地方，也就是重定位前后的分界。U-Boot 的链笔者停在了 `main_loop()`，因为再往后把处理器交给 Linux 内核的那一步，归[U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](../07-handing-over/36-u-boot-boots-arm64-linux.md)的那一篇讲，这里笔者只指到这一步。启动代码从复位硬件接到的、它自己改了的、留给 `main` 的，笔者逐条带着出处列在下面，三条链各自都是这三样的写法，出处都对着前文引过的行。

- bootflint 接到的是处理器从地址 0 读到的 `_estack` 和 `Reset_Handler`（`src/startup.S` 第 13 到 14 行，`src/linker.ld` 第 13 行 FLASH 起点 0），`.data` 的初值在 Flash 里（第 28 行 `AT (_etext)`），`.bss` 标着 `NOLOAD`（第 38 行），没有任何东西写它。
- bootflint 改了的是 `.data` 复制到 RAM（`src/startup.S` 第 21 到 28 行），`.bss` 写 0（第 30 到 36 行）。
- bootflint 留下的是栈指针在 RAM 末端（`src/linker.ld` 第 48 行），全局变量可用，进了 `main`（`src/startup.S` 第 37 行）。时钟和串口没动，由 `main` 自己做（`src/main.c` 第 5 行）。
- RT-Thread 接到的状态里，进 `entry()` 时栈和向量表怎样准备，笔者没有核到，因为工作副本里没有那部分汇编。能说的是 `entry()` 只调 `rtthread_startup()`（`src/components.c` 第 165 到 169 行）。
- RT-Thread 改了的是关中断（`src/components.c` 第 244 行），板级在 `drv_common.c` 里做 `HAL_Init`（第 204 行）、`SystemClock_Config`（第 207 行）、堆初始化 `rt_system_heap_init(...)`（第 211 行，包在第 209 到 212 行的 `#if defined(RT_USING_HEAP)` 里），内核定时器与调度器初始化（`src/components.c` 第 255 到 258 行），建 main 线程（第 215 到 230 行）。
- RT-Thread 留下的是 main 线程标成 `RT_THREAD_RUNNING`（`src/scheduler_up.c` 第 260 行），`rt_hw_context_switch_to` 装它的栈指针（第 264 行）。线程入口里 `rt_components_init()` 排在前面，然后调用户 `main()`（`src/components.c` 第 192、202 行），用户 `main` 拿到的是时钟配好、堆可用、调度器在跑。
- U-Boot 接到的是 `reset` 调 `bl _main`（`arch/arm/cpu/armv7/start.S` 第 133 行），栈没设，`gd` 不存在。
- U-Boot 改了的是栈设成 `SYS_INIT_SP_ADDR`、`gd` 留在栈顶（`arch/arm/lib/crt0.S` 第 106 到 114 行），初始化表各项按配置跑，后半段算出 DRAM 和目标地址（`common/board_f.c` 第 1029、1031 行），新栈和新 `gd` 的位置记进 `gd`。
- U-Boot 留下的是 `sp` 和 `r9` 换成新值（`crt0.S` 第 135 到 138 行），U-Boot 已搬到 `gd->relocaddr`（第 159 到 165 行），BSS 清零（第 179 行），跳到 RAM 里那份 `board_init_r`（第 190 到 199 行那一处，`CONFIG_ARM` 这份配置没开 `SYS_THUMB_BUILD`，走的是第 198 行的 `ldr pc`）。`init.rst` 第 80 到 84 行写的四句状态前面已经列过。

## 本篇只读了源码，还有哪些没核

笔者没有构建过本篇的代码，咱们没在 QEMU 里观察到，开发板上的验证也没做过，`CMakeLists.txt` 里的 `check` 目标不等于跑过。下面几件是笔者没核到的事：

- 调 `entry()` 的 STM32 启动汇编不在工作副本里，子模块没拉，RT-Thread 从硬件到 `entry()` 那一段没有原文。
- U-Boot 的 `relocate_code`、`board_init_f_alloc_reserve`、`board_init_f_init_reserve`、`dram_init`、`setup_dest_addr` 只知道调用点和在初始化表里的位置，实现没读。
- `board_init_f` 早期 `printf` 有没有串口可用没核，`qemu_arm_defconfig` 能不能在这份浅克隆上构建也没验证。

下一篇是笔者给读者指的[芯片固件、启动程序和应用各管什么](02-who-owns-what.md)，它拿的是 MCUboot，讲的正是每一段该由谁负责。
