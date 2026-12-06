---
title: "53 · 接 U-Boot 册：从早期内存和驱动一路读到启动项被选中"
description: "沿着 qemu_arm64_defconfig 这块板，从 board_init_f 的早期内存表一路读到 autoboot 放行，再看 bootm 状态机把 arm64 现场摆好。"
chapter: 10
order: 53
platform: u-boot
difficulty: intermediate
language: c
tags:
  - u-boot
  - initcall
  - autoboot
  - bootm
---

# 接 U-Boot 册：从早期内存和驱动一路读到启动项被选中

本篇假设咱们会 C 的基本语法，命令行也是用过的，本册前面几篇里的启动链划段咱们也做过，启动链指的就是复位以后依次把处理器交下去的一串程序，划段的界线在谁把处理器交给谁那里。手边要有 U-Boot 提交 `40bafcab3bea` 的工作副本，而它是浅克隆，仓库里只有抓取时的提交而没有历史，而子模块也没有拉，所以咱们只读它而不构建。

到了本册最后一编，串读走到了第三条链。咱们从上一篇[接 RTOS 册：对照 MCUboot 如何选镜像，FreeRTOS 和 RT-Thread 如何接手](52-into-the-rtos-book.md)的那一篇里，链子接了过来，MCUboot 选完镜像、把处理器交了出去，实时操作系统（RTOS）一侧从向量表一路跑到头一个任务停了下来。篇名里的三个名字，笔者补一句白话，MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，FreeRTOS 是一个开源的实时操作系统内核，RT-Thread 是一个开源的实时操作系统。

本篇换到 U-Boot 手里的那一段。咱们读的项目就是它，配置用的是 `qemu_arm64_defconfig`，跟讲 U-Boot 启动 arm64 内核的那一篇是同一块板子，板子跑在 QEMU 模拟的机器上。路径从 `board_init_f` 的早期内存起步，`board_init_f` 是汇编交接进 C 以后的头一个初始化入口，早期内存指的是芯片里那片小存储，外部 DRAM（内存颗粒）配好以前咱们能用的就是它，接着过驱动的两张初始化函数表、主循环和开机倒计时，到 arm64 的现场摆完、内核入口拿到地址为止。行号都是笔者对着源码现取的，本篇只读了源码而没有构建，QEMU 里的运行也没有发生过。

## 起点：重定位刚做完，程序已经在内存顶运行

咱们进入这一段的时候，重定位已经收尾了，这是讲程序什么时候要搬的那一篇核过的事，程序本体、栈、全局数据和向量表都搬到了内存顶，`.bss` 也刚刚清成了零。U-Boot 自带的开发文档 `doc/develop/init.rst` 第 80 到 84 行把要紧的状态列了出来，global data、SDRAM 和 BSS 都算可用的，最后的去向是 `main_loop()`，它就是后文细看的主循环，第 88 到 89 行又补了一句，代码已经重定位到内存顶而且就在那里运行。global data 就是 U-Boot 全程带着的那块全局数据，代码里的写法是 `gd`。文档的口径出自 U-Boot 仓里自带的文档，咱们把它当参考而证据仍以源码为准。

这一编的读法咱们照旧，一处一处地看代码，位置、原文和解释挨着排好了。U-Boot 的两侧分法笔者也交代一下，`board_init_f` 在重定位以前的那一侧跑，管的是早期内存，而 `board_init_r` 在重定位以后的另一侧接手，管的是驱动和设备，两张 initcall 表分别管这两侧的初始化顺序。initcall 指初始化函数表里排队执行的一项，哪一项返回了非零，后面的项就不跑了，停机的样子咱们放到失败场景里看。

## `board_init_f` 本体很薄，活排在早期内存的函数表里

位置在 U-Boot 提交 `40bafcab3bea` 的 `common/board_f.c` 第 1090 到 1098 行。咱们在配置里没有为它找到单项开关，所以板子按 U-Boot proper 构建时，这段默认就编了进来，而 U-Boot proper 指的是完整的 U-Boot 本体。分级的板子上还有 SPL，本册给它的统一说法是一小份被启动 ROM 带起来的 U-Boot，带完了再去带完整的本体，两级的事本篇没有读，差别写在 `crt0_64.S` 的文件头注释里。原文咱们贴出来了。

```c
void board_init_f(ulong boot_flags)
{
	struct board_f boardf;

	gd->flags = boot_flags;
	gd->flags &= ~GD_FLG_HAVE_CONSOLE;
	gd->boardf = &boardf;

	initcall_run_f();
```

`board_init_f` 的本体薄得很，收进来的只有几件小事，`boot_flags` 存进了 `gd->flags`，控制台的标志清掉了，`boardf` 的地址挂到了 `gd->boardf` 上，然后第 1098 行的 `initcall_run_f()` 开始跑表。表体所在的区间是第 940 到 1090 行一带，咱们挑与本篇路径相关的几项来认。

与内存有关的项笔者挑出来数了数，第 1002 到 1003 行的 `announce_dram_init` 与 `dram_init` 负责量内存，把外部 DRAM 的基址和大小填进 `gd->ram_base` 与 `gd->ram_size`。qemu_arm64 这块板的数据从设备树里读，设备树（device tree）是描述板上有什么硬件的那棵数据结构，读法是讲程序什么时候要搬的那一篇核过的。第 1029 行的 `dram_init_banksize` 接着把内存划成几个银行，银行是内存 bank 的直译，意思是物理上分成几组的内存。

驱动那一侧的项笔者也认了认，第 962 行的 `initf_dm` 是驱动模型在重定位以前的一遍初始化，驱动模型（driver model）是 U-Boot 管设备和驱动的框架，把驱动和设备对上号的活归它，正式的那一遍要等重定位以后。讲量启动时长的那一篇还采过第 950 行的 `initf_bootstage`，bootstage 是 U-Boot 的启动计时打点机制，本篇路径上的打点从这里就开始了。返回非零的打印与停机都归 `include/initcall.h` 第 15 到 22 行的 `INITCALL` 宏管，每个 `INITCALL` 失败了会打一句 `initcall %s() failed` 然后调 `hang()`。

## 汇编交接进 `board_init_r`，第二张表把驱动开起来

交接的尾巴在 U-Boot 提交 `40bafcab3bea` 的 `arch/arm/lib/crt0_64.S` 第 170 到 175 行，让它生效的配置是 `CONFIG_ARM64`，讲 U-Boot 启动 arm64 内核的那一篇核过它的使能链。搬家的三步是讲程序什么时候要搬的那一篇采过的，`board_init_f` 算出了目标地址，`relocate_code` 把程序拷了过去并改写了里面的地址，BSS 的清零也在收尾做完了，本篇只接交接的尾巴。咱们把交接的几行贴出来。

```asm
	/* call board_init_r(gd_t *id, ulong dest_addr) */
	mov	x0, x18				/* gd_t */
	ldr	x1, [x18, #GD_RELOCADDR]	/* dest_addr */
	b	board_init_r			/* PC relative jump */

	/* NOTREACHED - board_init_r() does not return */
```

三行汇编把两样东西递了出去，咱们对着寄存器认，`x0` 里放的是新的 `gd`，而它平时住在 `x18`，`x1` 从 `GD_RELOCADDR` 读出了目标地址，然后 `b board_init_r` 的一跳就进了 C 代码。第 170 行的注释把 C 侧的签名给了出来，而接收方是 `board_init_r(gd_t *id, ulong dest_addr)`，第 175 行的 `NOTREACHED` 注释说明它不返回。

行号笔者重新对了一遍，第 98 行的 `bl board_init_f` 与第 132 行的 `b relocate_code` 都对上了，与本篇相接的第 173 行是 `b board_init_r`。搬家也有被跳过的可能，`GD_FLG_SKIP_RELOC` 开着时旁路就生效了，检查的那一行是第 112 行，而 qemu_arm64 的配置不开它，源目标相等的旁路同样没人走，所以咱们看到的是整条搬家路。

笔者把重定位以后接手的位置对到了 U-Boot 提交 `40bafcab3bea` 的 `common/board_r.c` 第 779 到 810 行，让它生效的配置是 `CONFIG_DM`，`ARCH_QEMU` 把它选了进来，使能链是讲 U-Boot 启动 arm64 内核的那一篇核过的。函数头的第 781 到 787 行有一段说明，讲的是重定位以前的驱动可能占着已经作废的内存，所以第 788 行把 `GD_FLG_SERIAL_READY` 与 `GD_FLG_LOG_READY` 清掉了，串口与日志的输出退回了 debug UART，而 debug UART 指的是不经驱动模型的早期调试串口。

表是第 806 行的 `initcall_run_r()` 跑起来的，表项与路径相关的，笔者按顺序数了下面这些。

- 第 606 行的 `initr_caches` 把缓存打开了。
- 第 619 行的 `initr_malloc` 把内存分配器备好了。
- 第 621 行的 `initr_bootstage` 在新的一侧接着打点。
- 第 628 行的 `initr_of_live` 与第 630 行的 `initr_dm` 让设备模型跑了起来。
- 第 633 行的 `init_addr_map` 把地址映射整理好了。
- 第 645 行的 `set_cpu_clk_info` 登记了 CPU 与时钟的信息。
- 第 647 行的 `initr_lmb` 起了管内存区间的 lmb 库。
- 第 659 行的 `serial_initialize` 让串口进了 stdio。
- 第 680 行的 `pci_init` 扫了 PCI 总线。
- 第 698 行的 `initr_nand` 管的是 NAND 控制器。
- 第 704 行的 `initr_mmc` 管的是 MMC 控制器。
- 第 712 行的 `initr_env` 把环境变量备好了。
- 第 776 行的 `INITCALL(run_main_loop)` 是表的最后一项。

驱动真正碰硬件的时机叫探测，指的是登记完了、等有人用时才去碰硬件的那一步，讲驱动绑定与探测的那一篇采过完整的链路。`device_probe` 的定义在 `drivers/core/device.c` 第 485 行起，而入口集中在 `drivers/core/uclass.c` 第 482 到 495 行的 `uclass_get_device` 家族。表里按配置编译的项笔者没有逐个验证，`initr_nand` 与 `initr_mmc` 一类的项在 qemu_arm64 上开没开，要看展开以后的 `.config`，咱们没有跑。

## 主循环取回候选命令串，交给倒计时机制

板级初始化的表跑完就到了主循环，而 `run_main_loop` 的位置在 U-Boot 提交 `40bafcab3bea` 的 `common/board_r.c` 第 570 行，第 578 行发了 `EVT_MAIN_LOOP` 的事件，第 583 到 584 行的 `for (;;)` 把 `main_loop()` 调了一遍又一遍，注释说明 `main_loop` 返回是为了重试 autoboot。而 `main_loop` 的本体在 `common/main.c` 第 43 到 89 行，第 47 行打了 bootstage 的点，中间按配置跑的还有 preboot（环境里存的一段启动前命令）、固件更新检查、EFI capsule（UEFI 的固件更新包裹）与按键命令，咱们关心的是取命令串的尾段。

```c
	process_button_cmds();

	s = bootdelay_process();
	if (cli_process_fdt(&s))
		cli_secure_boot_cmd(s);

	autoboot_command(s);

	/* if standard boot if enabled, assume that it will be able to boot */
	if (IS_ENABLED(CONFIG_BOOTSTD_PROG)) {
		int ret;

		ret = bootstd_prog_boot();
		printf("Standard boot failed (err=%dE)\n", ret);
		panic("Failed to boot");
	}

	cli_loop();

	panic("No CLI available");
}
```

尾段的结构咱们顺下来看，第 71 行的 `bootdelay_process()` 把命令串取了回来，第 72 到 73 行留给设备树的 `secure-boot` 覆盖，`cli_process_fdt` 的细节本篇没有展开。第 75 行的 `autoboot_command(s)` 把倒计时与放行接了过去，它做的事放在下一节看。

第 78 行的 `CONFIG_BOOTSTD_PROG` 分支在这个配置里编译不进去，因为 `boot/Kconfig` 第 595 到 597 行给它加了 `!CMDLINE` 的条件，而 `CMDLINE` 在 `cmd/Kconfig` 里默认是开的，所以两个条件凑不到一起。咱们往下数，autoboot 的一腿是活的，第 86 行的 `cli_loop()` 进命令行而且不返回，第 88 行的 `panic` 只是兜底。`main_loop` 每转一圈做的事情是固定的，取启动命令、决定放不放行、放行了就执行，没人打断的话它就不再回到命令行。

候选命令串的来历在 U-Boot 提交 `40bafcab3bea` 的 `common/autoboot.c` 第 452 到 491 行，而 `bootdelay_process` 把它备好了。autoboot 指开机倒计时结束后自动执行 `bootcmd` 的机制，`bootdelay` 是倒计时的秒数，0、-1、-2 各有各的语义，`boot/Kconfig` 第 1690 到 1700 行的 help 写明了。咱们顺着函数看，第 457 行 `bootcount_inc()` 加了启动计数，第 459 到 460 行的读法是从环境取 `bootdelay`，没有的话用 `CONFIG_BOOTDELAY` 的值。

第 462 到 468 行给了设备树覆盖的口子，设备树的 `bootdelay` 属性可以盖过环境的值，注释给的理由是设备树可能被签名而环境常来自存储，讲候选来源的那一篇采过同一段。第 472 到 473 行是菜单的一侧，而 `CONFIG_AUTOBOOT_MENU_SHOW` 开着的话就进启动菜单，菜单返回了 -1，命令串的执行改由菜单内部做。命令串三选一的判断咱们贴出来。

```c
#ifdef CONFIG_POST
	if (gd->flags & GD_FLG_POSTFAIL) {
		s = env_get("failbootcmd");
	} else
#endif /* CONFIG_POST */
	if (bootcount_error())
		s = env_get("altbootcmd");
	else
		s = env_get("bootcmd");
```

POST 失败的板子取 `failbootcmd`，启动计数超限的取 `altbootcmd`，正常的板子取 `bootcmd`，而 `bootcmd` 的默认串按 Kconfig 链推定是 `bootflow scan -lb`，推定的链条去向的是“终点、交接与没核到的事”，咱们在那里把它列出来。第 487 行的 `process_fdt_options()` 把设备树里的 `kernel-offset`、`rootdisk-offset` 换算成地址环境变量，第 488 行的延迟存进了静态变量 `stored_bootdelay`，第 490 行的返回值就是命令串。到这里启动项的内容定了，内容是一串要执行的命令文本加一个倒计时的秒数，串里的命令是什么，U-Boot 在这里的做法是不解释，原样交给命令执行的那一层。

## `autoboot_command` 是放行以前最后一道闸

位置在 U-Boot 提交 `40bafcab3bea` 的 `common/autoboot.c` 第 493 到 519 行，一共是 27 行的函数，咱们拆成两块贴。倒计时的两个模式也交代一下，而分发器的名字叫 `abortboot`，签名与返回值的行号是第 418 到 433 行，路数按 `autoboot_keyed()` 的取值分成单键与按键序列两路，单键的倒计时在第 376 到 416 行，按键序列的路在第 342 到 369 行，两路的细节是讲候选来源的那一篇采过的。咱们贴前半。

```c
void autoboot_command(const char *s)
{
	debug("### main_loop: bootcmd=\"%s\"\n", s ? s : "<UNDEFINED>");

	if (s && (stored_bootdelay == -2 ||
		 (stored_bootdelay != -1 && !abortboot(stored_bootdelay)))) {
		bool lock;
		int prev;

		lock = autoboot_keyed() &&
			!IS_ENABLED(CONFIG_AUTOBOOT_KEYED_CTRLC);
		if (lock)
			prev = disable_ctrlc(1); /* disable Ctrl-C checking */

		run_command_list(s, -1, 0);
```

后半的几行咱们从第 508 行接下去。

```c

		if (lock)
			disable_ctrlc(prev);	/* restore Ctrl-C checking */
	}

	if (IS_ENABLED(CONFIG_AUTOBOOT_USE_MENUKEY) &&
	    menukey == AUTOBOOT_MENUKEY) {
		s = env_get("menucmd");
		if (s)
			run_command_list(s, -1, 0);
	}
}
```

放行的条件咱们再核一遍，它在第 497 到 498 行的 if 里，命令串的非空是头一项，而延迟等于 -2 的话不查按键直接跑，不等于 -1 且 `abortboot` 返回了 0 也算数。`abortboot` 返回 0 的意思是倒计时里没人碰键，放行以后第 507 行的 `run_command_list(s, -1, 0)` 把整串命令交给了命令解释器，而 `run_command_list` 的白话是把一串命令文本逐条交给命令解释器执行。按键序列模式下执行期间的 Ctrl-C 检查是关着的，跑完了再恢复，第 505 与第 510 行的两处 `disable_ctrlc` 干的就是这件事。

后半的第 513 到 518 行是菜单按键的旁路，而 `CONFIG_AUTOBOOT_USE_MENUKEY` 开着才编得进去，`menukey` 等于 `AUTOBOOT_MENUKEY` 的话改跑 `menucmd` 里的串。`bootdelay` 为 -1 的话整个条件是假的，`bootcmd` 就不跑了，落到主循环第 86 行的 `cli_loop()`。这道闸的判断咱们写成白话，没人碰的话选中的串就执行了，有人碰的话串留在环境里，人接到了命令行。

## bootm 的两个入口，进的是同一台状态机

bootm 是 U-Boot 里启动内核的命令，名字底下还带着一台按状态推进的状态机，所以本篇把它叫作 bootm 状态机。第一个入口在 `cmd/bootm.c` 第 132 行的 `do_bootm`，`U_BOOT_CMD` 的登记在第 227 到 230 行，让它生效的配置是 `CONFIG_CMD_BOOTM`，而 `cmd/Kconfig` 第 319 到 325 行给的默认是 y。第二个入口的位置在 bootflow 一侧，bootflow 指的是自动扫描启动项的那一层，而选中以后的活归 bootmeth 管，bootmeth 指的是每种启动方式对应的一个驱动，选中了谁就由它执行。命令行腿的尾段咱们贴出来。

```c
	if (argc > 2)
		bmi.conf_fdt = argv[2];

	/* set up argc and argv[] since some OSes use them */
	bmi.argc = argc;
	bmi.argv = argv;

	ret = bootm_run(&bmi);

	return ret ? CMD_RET_FAILURE : 0;
}
```

`do_bootm` 开头的参数解析咱们不展开，它的位置在第 137 到 153 行，头一个参数长得像子命令的话转 `do_bootm_subcommand`，而子命令表在第 40 到 55 行，`bootm start` 一类的用法本篇报个位置就够。尾段的活是镜像地址、initrd（内核启动初期临时用的根文件系统）与 FDT（设备树在 U-Boot 代码里的叫法）三个参数填进了 `struct bootm_info`，第 167 行的 `bootm_run` 进状态机，返回了非零时命令以 `CMD_RET_FAILURE` 收场回提示符。bootflow 一腿的入口是 `boot/bootm.c` 里的 `bootm_boot_start`，开头的一段咱们贴出来。

```c
int bootm_boot_start(ulong addr, const char *cmdline)
{
	char addr_str[30];
	struct bootm_info bmi;
	int states;
	int ret;

	states = BOOTM_STATE_START | BOOTM_STATE_FINDOS | BOOTM_STATE_PRE_LOAD |
		BOOTM_STATE_FINDOTHER | BOOTM_STATE_LOADOS |
		BOOTM_STATE_OS_PREP | BOOTM_STATE_OS_FAKE_GO |
		BOOTM_STATE_OS_GO;
	if (IS_ENABLED(CONFIG_SYS_BOOT_RAMDISK_HIGH))
		states |= BOOTM_STATE_RAMDISK;
	if (IS_ENABLED(CONFIG_PPC) || IS_ENABLED(CONFIG_MIPS))
		states |= BOOTM_STATE_OS_CMDLINE;
	images.state |= states;
```

这一段把 states 拼了出来，从 START 到 OS_GO 的一整条都排了进去。调用它的 bootmeth 咱们核到了两个位置，一个是 `boot/bootmeth_android.c` 第 646 行的 android，另一个是 `boot/bootmeth_cros.c` 第 479 行的 cros（Chrome OS 的启动方式），bootmeth 手里已经有镜像地址和内核命令行的时候才走到这里。中段第 1413 行的 `env_set("bootargs", cmdline)` 把命令行写进了环境，第 1419 到 1421 行填好了 `bmi`，`cmd_name` 记成了 `"bootm"`，然后进的口子是 `bootm_run_states`。

两腿汇合的地方咱们也要交代，`bootm_run` 的位置在 `boot/bootm.c` 第 1377 到 1382 行，传给 `boot_run` 的是 START、FINDOS 与 PRE_LOAD 三个状态，FINDOTHER、LOADOS 也排进了其中，而 `boot_run` 自己补上了 MEASURE 与 OS_PREP，OS_FAKE_GO 与 OS_GO 也由它补齐了。第 1374 行进的口子是 `bootm_run_states`，函数的本体从第 1208 行起，讲 U-Boot 启动 arm64 内核的那一篇核过它的范围。这些状态各自管的是哪一步，名字的大意能猜出来，逐项的细节归 U-Boot 册，本篇跟到 OS_GO 的那一下就停。每个状态的宏在 `include/image.h` 第 420 到 432 行里定义。qemu_arm64 上 `BOOTM_STATE_RAMDISK` 是加得上的，因为 `CONFIG_SYS_BOOT_RAMDISK_HIGH` 在 `boot/Kconfig` 的第 1269 到 1272 行，定成了 def_bool y。从命令行来的也好，从 bootflow 来的也好，最后进的是同一台状态机，差别只在状态清单的长短。

## 状态机走到 OS_GO，启动函数把 arm64 现场摆好

状态机的末段在 U-Boot 提交 `40bafcab3bea` 的 `boot/bootm.c` 第 1338 到 1344 行，OS_GO 到点的时候存储后端清掉了，然后第 1342 行把活交给了 `boot_selected_os`，而 `boot_fn` 作为参数传了进去。接收方的位置在 `boot/bootm_os.c` 第 582 到 598 行，咱们把两段都贴出来。

```c
	if (!ret && (states & BOOTM_STATE_OS_GO)) {
		/* Release storage backend before jumping - no return expected */
		bootm_imagemap_cleanup(images);

		ret = boot_selected_os(BOOTM_STATE_OS_GO, bmi, boot_fn);
	}

```

第二段的接收方咱们放在下面。

```c
int boot_selected_os(int state, struct bootm_info *bmi, boot_os_fn *boot_fn)
{
	arch_preboot_os();
	board_preboot_os();

	boot_fn(state, bmi);

```

OS_GO 一到的时候，`bootm_imagemap_cleanup` 把存储后端清理了，接着第 584 到 585 行跑了架构与板级的两个 preboot 钩子，`arch_preboot_os` 与 `board_preboot_os` 一前一后地跑。第 587 行的 `boot_fn(state, bmi)` 把控制交了出去，而 `boot_fn` 是 `bootm_os_get_boot_func` 按 `os.type` 查表得到的，表的起点在第 529 行，整表咱们没有逐项核。

咱们认到 arm64 这一侧，Linux 对上的是 `arch/arm/lib/bootm.c` 第 377 行的 `do_bootm_linux`，OS_PREP 的活走 `boot_prep_linux`，OS_GO 的活走 `boot_jump_linux`，两个状态都不带的话两步连着做。而交接的本体就在 `boot_jump_linux`，第 259 到 262 行把 `images->ep` 转成了函数指针 `kernel_entry`，第 266 行打了 bootstage 的点 `BOOTSTAGE_ID_RUN_OS`。

咱们看到最后的调用是 `armv8_switch_to_el2`，它的活是把处理器从当前的异常级降到 EL2 再交出去，异常级是 ARM64 处理器的特权等级，EL2 是内核期望的那一级，比 EL1 的特权更高，qemu_arm64 走的是第 290 到 292 行的分支，讲 U-Boot 启动 arm64 内核的那一篇核到了 `arch/arm/cpu/armv8/transition.S` 第 38 行的 `br x4`，参数里 `x0` 是设备树的地址，而 `x1` 到 `x3` 全是零。`boot_fn` 正常的情形是不返回的，返回时的处理在第 589 到 597 行，返回 0 的是 standalone、sandbox 与 fake-go 三种情形，它们的意思是还会回到 U-Boot，其余的情形打 `bootstage_error(BOOTSTAGE_ID_BOOT_OS_RETURNED)` 并回 `BOOTM_ERR_RESET`，内核回来了按错误记，复位跟着就来了。

## 三种走不下去的情形

咱们从最常见的头一种看起，倒计时期间有人碰了键。`bootdelay` 非负的话 `abortboot_single_key` 一秒一格地等输入，而位置在 `common/autoboot.c` 第 376 到 416 行，任意键把剩余的延迟清成了零，分发器 `abortboot` 在第 418 到 433 行里返回了 1。放行的条件为假了，`run_command_list` 也就不执行了，板子回到主循环第 86 行的 `cli_loop()`，停在 U-Boot 的提示符，`bootcmd` 也就留在了环境里。`bootdelay` 为 0 时仍查一次已有的按键，那一行的范围是第 386 到 390 行，为 -2 的话不查直接跑，这些分支咱们对着源码看过而没有运行过。

另一种咱们也走一遍，它发生在 `bootm` 的地址参数上没有可辨认的镜像头的时候。对应的代码在 `boot/bootm.c` 第 350 到 358 行，`boot_get_kernel` 返回了非零，类型不匹配的话还补打 `Wrong Image Type`，末尾的错误是 `ERROR %dE: can't get kernel image!`，跟着的 `return 1` 把状态机截断了。收场在 `cmd/bootm.c` 第 169 行的 `return ret ? CMD_RET_FAILURE : 0`，命令失败而回到提示符，跳转与复位的事都没有发生。

笔者把开头的一类也排进来，initcall 表里任何一项返回了非零都会停机。`include/initcall.h` 第 15 到 22 行的 `INITCALL` 宏打完 `initcall %s() failed` 就调 `hang()`，`board_init_r` 尾部第 809 行还有一个兜底的 `hang()`，正常流程被 `run_main_loop` 的死循环挡住而到不了那里。讲程序什么时候要搬的那一篇记过 `dram_init` 失败的同款场景，打印出那串 `### ERROR ### Please RESET the board ###` 以后就停住了，`hang` 本身的打印体本篇没有重核，讲串口日志没出来时怎么定位的那一篇采过它的一侧。

## 终点、交接与没核到的事

终点在 `br x4` 跳出的那一下，内核入口拿到了设备树的地址，交接约定的细节是讲 U-Boot 启动 arm64 内核的那一篇核过的，镜像装载、解压归讲装载的那几篇，验签归讲校验和签名的那几篇，而这些展开都归 U-Boot 册，本篇只指了位置。改掉的状态咱们在表清单里数过了，板子从刚搬完家走到了命令与驱动可用的地步，设备真正碰硬件的时刻还要等探测那一下。被打断的板子停在 `cli_loop()`（`common/main.c` 第 86 行）等人敲命令，没被打断的板子，选中的命令串经 `run_command_list`（`common/autoboot.c` 第 507 行）进了命令解释器，`bootm` 命令的腿走第 132 行的 `do_bootm`，而 bootflow 那一腿经 `bootm_boot_start`（`boot/bootm.c` 第 1394 行）进来，两腿汇进的是同一台状态机，`images` 在里面填好了，`boot_fn` 摆好了 arm64 的现场。

本篇只读了源码而没有构建，也没有在 QEMU 或真正的开发板上运行过，读到的 U-Boot 工作副本是浅克隆的，而子模块也没有拉。待核的事咱们列在这里，`bootcmd` 的默认串按 Kconfig 链推定为 `bootflow scan -lb`，链条从 `CONFIG_BOOTSTD_FULL=y`（`configs/qemu_arm64_defconfig` 第 22 行）经 `BOOTSTD_DEFAULTS`、`BOOT_DEFAULTS` 一路推到 `BOOTCOMMAND` 的默认值，每步核到了 Kconfig 的文本，而最终的展开没有跑过。qemu_arm64 上 bootflow 实际命中的 bootmeth，与它到 bootm、booti（启动 arm64 内核镜像的命令）或 bootefi 的衔接也没有核，咱们只核到了 `bootm_boot_start` 的两个调用者，选中之后执行的活由 bootmeth 接了，展开的细节归 U-Boot 册。

串读的收尾到了 GRUB，固件或者 U-Boot 的 `bootefi` 怎样把它带起来、内核的入口在哪里，细节在[接 GRUB 册：从 PC 固件或 U-Boot 的 bootefi 读到 Linux 入口](54-into-the-grub-book.md)的那一篇里，咱们跟到内核拿到控制为止。
