---
title: "03 · 对照 Cortex-M、U-Boot 直启 Linux 与 UEFI 启动 GRUB"
description: "三条启动链并排读：Cortex-M 上复位到 RT-Thread 切给第一个线程，U-Boot 从 _main 到把 ARM64 处理器交给 Linux，UEFI 固件带起 GRUB 再由 GRUB 把内核镜像交回固件启动，每条只看起点、交接点和终点"
chapter: 1
order: 3
platform: u-boot
difficulty: beginner
language: c
tags:
  - boot-chain
  - handover
  - arm64
  - uefi
---

# 对照 Cortex-M、U-Boot 直启 Linux 与 UEFI 启动 GRUB

上一篇[芯片固件、启动程序和应用各管什么](02-who-owns-what.md)讲的是每一段由谁负责，划段是[从复位到首个任务或内核入口：一条启动链怎么划段](01-splitting-the-boot-chain.md)讲的，本篇笔者把三条链并排摆出来。每一条只看它的起点、每一段接到什么、改了什么、给下一段留下什么，以及它的终点停在哪一行，交接点指的是源码里那一行调用，交接指的是把处理器交出去的整个动作。段内部怎么运作笔者都不展开。

三条链读的是四个仓库的四个提交，而行号都对着这些提交。笔者在开头把 Cortex-M 链的拼法说清楚。Cortex-M 这一链的板子是 Blue Pill（一块用 STM32F103 芯片的小开发板），系统是 RT-Thread（一个开源的实时操作系统），它们的启动代码不在咱们电脑上克隆下来的工作副本里。启动代码笔者说的是 CMSIS 给的。CMSIS 是 ARM 为 Cortex-M 厂商准备的，它定了一套启动文件的写法。所以开头“硬件取向量表、进 `Reset_Handler`、到 `bl main`”这一段笔者借 bootflint（咱们自己在写的启动程序，bootloader）的 `src/startup.S` 来看，而从 `rtthread_startup()` 起才是 RT-Thread 自己的代码。也就是说两份程序不是一条真的启动链。

Cortex-M 链因此就分成了两截。前一截是 bootflint 提交 `0e4010541b8c` 的 `src/startup.S`，从向量表到第 37 行的 `bl main`。后一截是 RT-Thread 提交 `b3e0697cd21d` 的 `src/components.c` 和 `src/scheduler_up.c`，而路线是从 `rtthread_startup()` 到调度器切到第一个线程。笔者选 Blue Pill 这个板子，是因为它的 `rtconfig.h` 开着两个开关。第 124 行的 `RT_USING_USER_MAIN` 打开以后，RT-Thread 替咱们建 main 线程，见 `src/components.c` 里包着建线程代码的那个 `#ifdef`。第 103 行的 `RT_USING_HEAP` 打开以后，建线程走的是 `src/components.c` 第 215 行的 `rt_thread_create`。

U-Boot 链读的是提交 `40bafcab3bea`，笔者选 `configs/qemu_arm64_defconfig` 是因为它是 QEMU 里 ARM64 板子的配置，它的第 1 行是 `CONFIG_ARM=y`，而 `CONFIG_ARM64` 在它里面怎么被选中笔者没核到。路线是从 `arch/arm/lib/crt0_64.S` 的 `_main` 到 `arch/arm/lib/bootm.c` 的 `boot_jump_linux`。

UEFI 链笔者读的是 GRUB 提交 `b07cc37ca64f`，平台是 `x86_64-efi`（出处是 `configure.ac` 的第 162 行），路线从 `grub-core/kern/x86_64/efi/startup.S` 的 `_start` 到 UEFI 固件（统一可扩展固件接口，主板上的那一段程序）的 `start_image`，笔者在这一链里打交道的一直是它。

三条链的交接位置分散在四个仓库里，笔者把它们摆进一张表，为的是并排看每条链在哪儿进 C、在哪儿交出处理器。

## 三条链摆在一起：各自的起点、进 C 的那一行、交出处理器的哪一行

| 链 | 起点 | 进 C 的那一行 | 交出处理器的哪一行 |
|---|---|---|---|
| Cortex-M | 硬件从向量表取栈指针和 `Reset_Handler`（bootflint `src/startup.S` 第 12 到 14 行） | `src/startup.S` 第 37 行 `bl main`，启动代码交给 C 程序 | RT-Thread `src/scheduler_up.c` 第 264 行 `rt_hw_context_switch_to`，调度器切到 main 线程 |
| U-Boot 直启 Linux | `arch/arm/lib/crt0_64.S` 第 67 行 `_main` | `arch/arm/lib/crt0_64.S` 第 98 行 `bl board_init_f`，汇编交给 C | `arch/arm/lib/bootm.c` 第 290 到 292 行 `armv8_switch_to_el2(...)`，U-Boot 交给内核 |
| UEFI 启动 GRUB | UEFI 固件调 GRUB 入口 `grub-core/kern/x86_64/efi/startup.S` 第 29 行 `_start` | `grub-core/kern/x86_64/efi/startup.S` 第 34 行 `call grub_main`，UEFI 固件交给 GRUB | `grub-core/kern/efi/efi.c` 第 1098 到 1099 行 UEFI 固件的 `start_image`，GRUB 交回 UEFI 固件去启动内核 |

## Cortex-M 链：`bl main` 交给 C，`rt_hw_context_switch_to` 交给线程

笔者借来看复位向量那一段的，是 bootflint 提交 `0e4010541b8c` 的 [`src/startup.S`](../../../../src/startup.S) 第 12 到 19 行，让它生效的是 `src/linker.ld` 第 9 行的 `ENTRY(Reset_Handler)` 和第 21 行的 `KEEP(*(.vectors))`。

```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */

.section .text
.thumb_func
.global Reset_Handler
Reset_Handler:
```

向量表就是 Cortex-M 复位时读的表，按 Cortex-M 的规定硬件从它取两样东西，笔者没看架构手册。第 0 字的 `_estack` 是栈指针初值（`src/linker.ld` 第 48 行把它定义在 RAM 末尾），复位向量是第 1 字的 `Reset_Handler`。咱们要看的第一个交接点在后面的第 37 到 39 行，代码块开头的 `4:` 只是汇编里的局部标号，行号笔者写在块外。

```asm
4:  bl main
    /* main 不该返回。真返回了就停在这里,免得 CPU 继续执行后面的无关内容 */
    b .
```

`bl main` 这一行是 bootflint 的交接点，前面的是启动代码，后面的是 C 写的程序。交接以前 `Reset_Handler` 已经复制了 `.data`、清零了 `.bss`（`src/startup.S` 第 20 到 36 行），复制 `.data` 和清零 `.bss` 的细节在[启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](../03-from-asm-to-c-and-cpp/11-data-copy-and-bss-zero.md)的那一篇里，这里笔者只说结果。bootflint 的链到 `main` 就完了，而下面接的是 RT-Thread 自己的代码，它的起点是 `rtthread_startup()` 的函数头，位置是 RT-Thread 提交 `b3e0697cd21d` 的 `src/components.c` 第 239 到 258 行。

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

    /* show RT-Thread version */
    rt_show_version();

    /* timer system initialization */
    rt_system_timer_init();

    /* scheduler system initialization */
    rt_system_scheduler_init();
```

关本地中断、板级初始化、打印版本、定时器初始化、调度器初始化，这是咱们看它依次做的，同函数后半的第 271 行调的是 `rt_application_init()` 建 main 线程，第 283 行调的是 `rt_system_scheduler_start()`。`bsp/stm32/stm32f103-blue-pill/rtconfig.h` 里找不到 `RT_USING_SMP` 和 `RT_USING_SIGNALS` 的定义，所以 `#ifdef` 包住的行不进镜像。到这里实时操作系统（RTOS）就开始接手了，它把板子准备好了，建了一个叫 main 的线程，而线程要等调度器启动才跑。真正交出处理器的是 `src/scheduler_up.c` 第 259 到 266 行（提交同上，用的配置是 `RT_USING_USER_MAIN`）。

```c
    rt_sched_remove_thread(to_thread);
    RT_SCHED_CTX(to_thread).stat = RT_THREAD_RUNNING;

    /* switch to new thread */

    rt_hw_context_switch_to((rt_uintptr_t)&to_thread->sp);

    /* never come back */
```

上面这段属于 `rt_system_scheduler_start()`（`src/scheduler_up.c` 第 247 行起的那个函数，第 259 到 266 行是它的后半段）。它挑出的就绪线程来自 `_scheduler_get_highest_priority_thread`，再把这个线程标成了 `RT_THREAD_RUNNING`，最后把线程栈指针的地址交给了 `rt_hw_context_switch_to`，注释写明了不再回来。Cortex-M3 上这个函数的汇编在 `libcpu/arm/cortex-m3/context_gcc.S` 第 129 行，笔者不进去。这是 Cortex-M 链的终点，从这一行起处理器跑的是 main 线程，线程入口最后调的是用户的 `main()`（`src/components.c` 第 202 行）。

## U-Boot 链：`bl board_init_f` 交给 C，`armv8_switch_to_el2` 交给内核

U-Boot 的链从 `_main` 起。第 97 到 98 行是笔者要看的两行，出处是 U-Boot 提交 `40bafcab3bea` 的 `arch/arm/lib/crt0_64.S`，配置是 `CONFIG_ARM`（`configs/qemu_arm64_defconfig` 的第 1 行）。

```asm
	mov	x0, #0
	bl	board_init_f
```

笔者把 `bl board_init_f` 这一行当作 U-Boot 把处理器从汇编交给 C 的交接点。在它以前 `_main` 在 `crt0_64.S` 第 85 行设了栈，第 87 和 91 行调的是 `board_init_f_alloc_reserve` 和 `board_init_f_init_reserve`。两个函数留出来的是全局数据块（`gd`，U-Boot 存板子信息的一块结构），第 90 行的 `mov x18, x0` 以后 `x18` 指的就是它。被调的 `board_init_f`（`common/board_f.c` 第 1090 行起）跑完初始化表以后正常返回了，ARM 上紧跟其后的 `hang()` 是不编译的。初始化表说的就是 U-Boot 按写死的顺序逐条调用的一串初始化函数，而这个提交里它是一个函数里逐条展开的 `INITCALL` 宏。`doc/develop/init.rst` 第 40 到 48 行写明了 `board_init_f` 这一步的用途，它的用途是让机器跑到 `board_init_r`，那时栈是放在 SRAM 里的，而 BSS 还是不能用的。

`board_init_f` 算出目标地址 `gd->relocaddr` 以后，`_main` 把自己复制到了外部 DRAM（内存颗粒）的顶部，第 131 到 132 行就是笔者要看的跳去复制的两行。

```asm
	ldr	x0, [x18, #GD_RELOCADDR]	/* x0 <- gd->relocaddr */
	b	relocate_code
```

搬迁本身是有分支的，`gd->flags` 第 11 位（`GD_FLG_SKIP_RELOC`）置位的话第 112 行就会跳到 `relocation_return` 不搬了，而主路径按 `board_init_f` 算出的地址搬。搬完以后 `crt0_64.S` 继续往下走进了 `board_init_r`（`common/board_r.c` 第 779 行起），它跑的是第二张初始化表。表的末项是 `run_main_loop`（`common/board_r.c` 第 570 行），它开头调的是第 578 行的 `event_notify_null(EVT_MAIN_LOOP)`，那是 U-Boot 的事件通知接口，通知了谁笔者不展开。到了第 579 到 580 行，非零的返回值会让它直接 `return ret;`，返回零才进第 583 到 584 行的 `for (;;)` 循环，循环里反复调的是 `main_loop()`，所以函数结尾第 806 到 809 行的 `hang()` 注释写着 `NOTREACHED`。到这里 U-Boot 本体跑起来了，等着用户的命令或者自动启动的命令，而启动命令最终走到的是 `do_bootm_linux`。

笔者要找的交接点在 `arch/arm/lib/bootm.c` 第 257 到 296 行的 `boot_jump_linux`（提交同上，用的配置是 `CONFIG_ARM64`，而 `qemu_arm64_defconfig` 第 1 行是 `CONFIG_ARM=y`，`CONFIG_ARM64` 在它里面怎么被选中笔者没核到）。

```c
static void boot_jump_linux(struct bootm_headers *images, int flag)
{
	void (*kernel_entry)(void *fdt_addr, void *res0, void *res1,
			void *res2);
	kernel_entry = (void (*)(void *fdt_addr, void *res0, void *res1,
				void *res2))images->ep;

	debug("## Transferring control to Linux (at address %lx)...\n",
		(ulong) kernel_entry);
	bootstage_mark(BOOTSTAGE_ID_RUN_OS);

	bootm_final(flag);
	cleanup_before_linux();

	if (!(flag & BOOTM_STATE_OS_FAKE_GO)) {
```

内核入口地址来自 `images->ep`，而 `cleanup_before_linux()` 做的是关中断关缓存（`arch/arm/cpu/armv8/cpu.c` 第 37 行起），`BOOTM_STATE_OS_FAKE_GO` 置位的时候整段跳转是被跳过的。而跳转分成了三支，咱们看第 279 到 282 行是开了 `CONFIG_ARMV8_SWITCH_TO_EL1` 的那一路，第 283 到 288 行是 32 位镜像的分支，第 289 行 `else` 以后的默认分支在下面。

```c
			armv8_switch_to_el2((u64)images->ft_addr, 0, 0, 0,
					    images->ep,
					    ES_TO_AARCH64);
```

`armv8_switch_to_el2` 就是 U-Boot 把处理器交给内核的那一行。第一个实参是设备树的地址 `images->ft_addr`，设备树（device tree）是一张描述板上有什么硬件的表。倒数第二个实参是内核入口 `images->ep` 的地址。这几个参数落到哪个寄存器笔者没取，只核到它们定义在 `arch/arm/cpu/armv8/transition.S` 的汇编里。这一版和 32 位版的分支在 `arch/arm/lib/bootm.c` 里，其中第 256 行的 `#ifdef CONFIG_ARM64` 选的是 ARM64 版，第 296 行的 `#else` 起的是 32 位版，到第 357 行调的才是 `kernel_entry(0, machid, r2)`，传的是 0、机器号、参数地址三样。ARM64 版传的是设备树地址和入口，而 32 位版传的是三样，这就是交接约定（交接时双方约好的东西），细节在[U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](../07-handing-over/36-u-boot-boots-arm64-linux.md)的那一篇里，这里笔者只说传了哪几样。

## UEFI 链：UEFI 固件交给 GRUB，GRUB 再把内核交回 UEFI 固件

U-Boot 链的内核参数落到哪个寄存器笔者没取，GRUB 链笔者同样只看调用行。把处理器交给 GRUB 的是 UEFI 固件，而 GRUB 交出去的对象是 UEFI 固件本身，内核镜像是交给 UEFI 固件去启动的。入口是 GRUB 提交 `b07cc37ca64f` 的 `grub-core/kern/x86_64/efi/startup.S` 第 28 到 34 行，平台是 `x86_64-efi`（`configure.ac` 第 162 行、`grub-core/Makefile.core.def` 第 119 行的 `x86_64_efi_startup`）。

```asm
start:
_start:
	movq	%rcx, EXT_C(grub_efi_image_handle)(%rip)
	movq	%rdx, EXT_C(grub_efi_system_table)(%rip)

	andq	$~0xf, %rsp
	call	EXT_C(grub_main)
```

UEFI 固件进 GRUB 入口的时候，咱们能从源码看到的只有那两行 `movq`，`%rcx` 和 `%rdx` 里放的是两样东西，一样是 GRUB 镜像自己的句柄，另一样是 UEFI 固件提供的服务表，而把它们放在两个寄存器里是 UEFI 规范定的调用约定，这一点源码里是核不到的。`_start` 把它们存进了全局变量 `grub_efi_image_handle` 和 `grub_efi_system_table`，对齐栈以后的下一句就是 `call grub_main`。这就是 UEFI 固件把处理器交给 GRUB 的交接点，交接约定的内容就是那两样东西。同一个仓库里的 `grub-core/kern/i386/efi/startup.S` 第 27 到 36 行是 32 位版，两样东西在那儿是从栈上取的，第 31、33 行的 `movl 4(%esp)` 和 `movl 8(%esp)` 就是取它们的指令，第 29 行的注释也是 32 位版的，那行注释写的是 `EFI_SYSTEM_TABLE * and EFI_HANDLE are passed on the stack`。

`grub_main` 在 `grub-core/kern/main.c` 的第 304 到 369 行，它依次调的是第 317 行的 `grub_machine_init()`、第 332 行的 `grub_load_config()`、第 341 行的 `grub_load_modules()`，结尾的第 368 到 369 行笔者贴在下面。

```c
  grub_load_normal_mode ();
  grub_rescue_run ();
```

`grub_load_normal_mode`（第 233 到 243 行）做的是装完 `normal` 模块（第 236 行），就执行了 `normal` 命令（第 242 行）进菜单或命令行，咱们看到的这一步只是 GRUB 自己切界面，真正的交接早在前文讲过的 `call grub_main` 那儿就发生了。第 369 行的 `grub_rescue_run()` 只在 normal 返回的时候才到。第 322 到 328 行 `#ifndef GRUB_MACHINE_EFI` 包住的欢迎语在 EFI 下不打印。

笔者从 `linux` 命令看起，它登记在 `grub-core/loader/efi/linux.c` 的第 601 到 604 行，模块装进来时登记的就是 `linux`，处理函数是同文件第 477 行的 `grub_cmd_linux`。

```c
GRUB_MOD_INIT (linux)
{
  cmd_linux = grub_register_command ("linux", grub_cmd_linux, 0,
				     N_("Load Linux."));
```

`grub_cmd_linux` 把内核读进了内存以后，第 574 行的 `grub_loader_set (grub_linux_boot, grub_linux_unload, 0)` 登记的就是装载器（GRUB 登记的启动函数），`linux` 做的是准备，而 `boot` 命令才真的跳。`grub-core/commands/boot.c` 第 224 行的 `grub_cmd_boot` 调 `grub_loader_boot`，没登记的时候第 195 到 197 行报的是 `you need to load the kernel first`，第 211 行调的是登记的函数。同一个模块里还编进了 `loader/i386/linux.c` 的代码，它提供的别名 `grub_cmd_linux_x86_legacy` 只给回退路径用，是不在主路径上的。回退的触发有三处，笔者在 `grub-core/loader/efi/linux.c` 里都核到了。第 486 到 489 行查到旧式的 `shim_lock` 协议在用，就直接调第 491 行的 `grub_cmd_linux_x86_legacy`，成功了在第 494 行返回，失败了在第 496 行 `goto fail`。第 516 行读内核头失败了，走到第 520 行的 `goto fallback`，第 522 行的 `initrd_use_loadfile2` 没开，后半段两条路最后都落到第 530 行的 `fallback:` 标号，再调了 `grub_cmd_linux_x86_legacy`（第 531 到 532 行）。`shim_lock` 这个协议具体是什么笔者没核到。回退路径里 GRUB 自己结束 UEFI 固件启动服务（UEFI 固件提供给 EFI 程序调用的那组服务，结束它的调用是 `exit_boot_services`，这一点的出处也是 UEFI 规范），而回退路径里是 GRUB 自己跳转的。

交接点 `grub_linux_boot` 的出处是同文件的第 269 到 279 行，笔者贴在下面。

```c
static grub_err_t
grub_linux_boot (void)
{
#if !defined(__i386__) && !defined(__x86_64__)
  if (finalize_params_linux () != GRUB_ERR_NONE)
    return grub_errno;
#endif

  return grub_arch_efi_linux_boot_image ((grub_addr_t) kernel_addr,
					 kernel_size, linux_args);
}
```

内核在内存里的地址、大小和命令行这三样，`grub_linux_boot` 交给了 `grub_arch_efi_linux_boot_image`（第 193 行起）。那个函数开头做的是把内核镜像在内存里的范围写成一条设备路径，出处是第 205 到 218 行的那一段。接着第 221 到 223 行调的是 UEFI 固件的 `load_image`，为的是让 UEFI 固件把它当成一个 EFI 程序镜像。再把命令行转成 UTF-16 挂到了 `load_options`（第 239 到 253 行）以后，第 256 行笔者看到的就是调 UEFI 固件的 `start_image`。

```c
  status = grub_efi_start_image (image_handle, 0, NULL);
```

`grub_efi_start_image` 是 `grub-core/kern/efi/efi.c` 里的包装函数，调的是 UEFI 固件启动服务表里的函数指针，第 1098 到 1099 行就是那一行调用的原文，笔者贴在下面。

```c
  return grub_efi_system_table->boot_services->start_image (
      image_handle, exit_data_size, exit_data);
```

`grub-core/loader/efi/linux.c` 第 258 行的注释写明成功就不再返回。笔者看到在 EFI 主路径上 GRUB 自己并不跳转，它只做调 UEFI 固件的 `start_image` 这一件事，内核镜像是交给 UEFI 固件去启动的。内核镜像自带一段让 UEFI 固件能把它当 EFI 程序启动的入口，同文件第 524 到 529 行的注释叫它 EFI stub，再往下的工作是它做的，笔者只指到这一步。UEFI 固件怎样找到 GRUB 这一点笔者没核到，`start_image` 以后的事笔者也没核到，也就是 EFI stub 何时去结束 UEFI 固件启动服务的时机，它们的出处是 UEFI 规范和 Linux 内核源码，四个工作副本里是找不到它们的，而细节笔者放在[UEFI 怎样启动另一个加载器，固件启动服务由谁结束](../07-handing-over/37-uefi-loads-another-loader.md)的那一篇里，这里笔者只指到调用行。`grub-core/kern/efi/mm.c` 第 273 行的 `exit_boot_services` 是 GRUB 自己接管机器的装载器才调的，是不在主路径上的。

## 走不通的时候：处理器没交出去，还留在原来的程序手里

终点都走到了，走不通的时候笔者看四种情况，每一种笔者都写触发条件、代码走到哪和结果。

- bootflint 的 `main` 返回了，代码走到 `src/startup.S` 第 39 行的 `b .` 原地跳转，处理器停在这里，不往下执行无关内容。
- 用户在 GRUB 命令行只敲了 `boot`，之前没执行 `linux`，`grub-core/commands/boot.c` 第 195 到 197 行返回 `GRUB_ERR_NO_KERNEL`，打印 `you need to load the kernel first`，回到命令行，不跳转。
- UEFI 固件的 `start_image` 没有把处理器交出去，带着状态码返回了，`grub-core/loader/efi/linux.c` 第 259 行报 `start_image() returned 0x...`，释放命令行缓冲、`unload_image`，带着错误码回到 `grub_loader_boot`，GRUB 还在运行，用户看到那条错误。
- `bootm` 以 `BOOTM_STATE_OS_FAKE_GO` 调用，`arch/arm/lib/bootm.c` 第 271 行的 `if` 整段跳过，只做了 `cleanup_before_linux`，`do_bootm_linux` 第 392 行返回 0，不交出处理器。

咱们看交接没发生的时候控制权还在原来的程序手里，这是四种情况的共同点，所以原来的程序还能报错或者停住。

## 交接的时候：每条链接到什么、改了什么、留下什么

三条链各自交接时接到什么、改了什么、给下一段留下什么，笔者判断着摆成一张表，为的是并排对照三行。

| 链 | 接到什么 | 改了什么 | 给下一段留下什么 |
|---|---|---|---|
| Cortex-M | 进 `Reset_Handler` 时硬件已从向量表取好栈指针和入口（`src/startup.S` 第 3 到 4 行注释，硬件行为本篇没核） | 复制 `.data`、清零 `.bss`（`src/startup.S` 第 20 到 36 行），RT-Thread 关中断、板级初始化、建 main 线程（`src/components.c` 第 244、249、271 行） | main 线程的栈指针交给 `rt_hw_context_switch_to`（`src/scheduler_up.c` 第 264 行），线程入口 `main_thread_entry` 最后调用户 `main()`（`src/components.c` 第 202 行） |
| U-Boot | 进 `board_init_f` 时 `_main` 已设好栈和 `gd`（`arch/arm/lib/crt0_64.S` 第 85 到 91 行），BSS 未清（`doc/develop/init.rst` 第 46 行） | `board_init_f` 跑完可用 DRAM 与串口（`init.rst` 第 43 到 44 行），自己复制到外部 DRAM 的顶部（`arch/arm/lib/crt0_64.S` 第 131 到 132 行），`cleanup_before_linux` 关中断关缓存（`arch/arm/cpu/armv8/cpu.c` 第 37 行起） | 调 `armv8_switch_to_el2` 时第一个实参是设备树地址 `images->ft_addr`，倒数第二个是内核入口 `images->ep`（`arch/arm/lib/bootm.c` 第 290 到 292 行） |
| UEFI | 进 `_start` 时 UEFI 固件把两样东西放在 `%rcx` 和 `%rdx` 里，一样是 GRUB 镜像自己的句柄，一样是 UEFI 固件提供的服务表（`grub-core/kern/x86_64/efi/startup.S` 第 30 到 31 行，调用约定出自 UEFI 规范） | GRUB 存下 `grub_efi_image_handle` 和 `grub_efi_system_table`，读配置、装模块（`grub-core/kern/main.c` 第 332、341 行） | UEFI 固件的 `start_image` 被调用（`grub-core/kern/efi/efi.c` 第 1098 到 1099 行），UEFI 固件启动服务此时仍可用，由内核的 EFI stub 去结束（源码里核不到） |

## 证据等级与待验证项

上面两张表的出处都写在表格的每一格里。本篇的证据等级是只看了源码，笔者没有构建过任何一份，咱们没在 QEMU 里观察到、没在开发板上观察到，而三个第三方工作副本都是浅克隆的（只拉了最近的历史），子模块（一个仓库里引用着的另一个仓库，默认不拉下来）也是没拉的。下面几件是笔者没核到的事：

- RT-Thread 在 Blue Pill 上的启动代码不在工作副本里，Cortex-M 链的复位向量那一段是借 bootflint 的 `src/startup.S` 代替的，两者不是一条真的启动链。
- `crt0_64.S` 里实际 `bl board_init_r` 的那一行没取到原文，只核到第 62 行的注释 `7. Branch to board_init_r()`。
- `armv8_switch_to_el2` 的参数落到哪个寄存器没取，`relocate_code` 内部怎样复制、`GD_FLG_SKIP_RELOC` 何时置位没核。
- `main_loop` 到 `bootm` 之间的 `autoboot_command`、`do_bootm`、`boot_prep_linux` 没取原文。
- `grub_machine_init` 里调 `grub_efi_init` 的那一行没核到。
- GRUB 回退路径里 `grub_relocator64_efi_boot` 的定义文件没找到，回退路径终点的那一行没核，`shim_lock` 协议具体是什么没核到，`override_loader` 钩子何时非空没核。
- `%rcx`、`%rdx` 的调用约定出自 UEFI 规范，源码里核不到。

行号和提交号在本篇里到处都出现了，而哪一行生效还取决于配置。下一篇笔者把读者交给[读前怎么选定源码版本、目标机器和构建配置](04-picking-source-version-and-config.md)，那一篇讲的正是读代码以前怎样把这几样定下来。
