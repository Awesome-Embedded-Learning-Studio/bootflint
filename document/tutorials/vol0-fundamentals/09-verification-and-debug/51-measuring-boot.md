---
title: "51 · 怎样量首行日志时间、启动总时长和内存占用"
description: "读 U-Boot 的 bootstage 打点、微秒源与报告，再在 QEMU 里给 bootflint 量首行日志时间与启动总时长，内存占用用构建产物的读数补上。"
chapter: 9
order: 51
platform: cortex-m
difficulty: intermediate
language: c
tags:
  - timing
  - uboot
  - qemu
  - memory
---

# 怎样量首行日志时间、启动总时长和内存占用

咱们从[怎样用设备缺失、坏镜像和更新中断做回归用例](50-regression-cases.md)的收尾接过来，上一篇把回归用例的样子摆了出来，用例断言的是程序的行为，时间与内存的行为咱们也得有数可对，本篇就来讲这几样数怎么量出来。

本篇假设咱们已经会 C 的基本语法，命令行也用过了，旅程（bootflint 仓库自带的入门教程）第一章读过或者写过等价的 Cortex-M 最小固件就行，计时用到的两个部件咱们到出场的时候再交代。

素材咱们分两路来读，U-Boot 一路咱们只读源码，bootstage 咱们交代一句，它是 U-Boot 的启动打点模块，一条记录存的是阶段名加微秒数，打点指的是在代码路径上记一个时间戳，提交咱们锚定在 `40bafcab3bea`，正文里的行号都对着提交本身，咱们没有构建过它，所以能说到哪一步就说到哪一步。

bootflint 咱们交代一句，它是咱们自己在写的启动程序，这一路咱们在 QEMU 里实测，板子用的是 `mps2-an385`，Cortex-M3 的核，QEMU 的版本是 11.1.3，工作副本咱们对着本仓 HEAD `0e4010541b8c`，实验咱们全做在 `/tmp` 下，仓库的源码一行没动，所以 U-Boot 部分咱们只看了源码，bootflint 部分咱们在 QEMU 里观察到。

bootflint 这一腿的起点咱们也交代清楚，`Reset_Handler` 落在 [`src/startup.S`](../../../../src/startup.S) 的第 19 行，要量的两件事都发生在它以后，首行日志是在 [`src/main.c`](../../../../src/main.c) 第 6 行打出来的，第 7 行是稳态的死循环。

## 打点与报告共用的一份记录表

bootstage 的家底咱们从存储看起，生效的配置是 `CONFIG_BOOTSTAGE`，结构与表的定义咱们抄在下面（U-Boot 提交 `40bafcab3bea` 的 `common/bootstage.c` 第 25 到 41 行）：

```c
enum {
	RECORD_COUNT = CONFIG_VAL(BOOTSTAGE_RECORD_COUNT),
};

struct bootstage_record {
	ulong time_us;
	uint32_t start_us;
	const char *name;
	int flags;		/* see enum bootstage_flags */
	enum bootstage_id id;
};

struct bootstage_data {
	uint rec_count;
	uint next_id;
	struct bootstage_record record[RECORD_COUNT];
};
```

一条记录咱们逐个字段念一遍，`time_us` 存的是打点时刻的微秒数，`start_us` 是留给累加型打点的起点，`name` 存的是阶段名，`id` 是记录的编号，表的容量 `RECORD_COUNT` 来自 Kconfig，`boot/Kconfig` 第 1370 到 1373 行给的默认值是 50。

打点的入口咱们抄在下面（第 154 到 168 行）：

```c
ulong bootstage_error_name(enum bootstage_id id, const char *name)
{
	return bootstage_add_record(id, name, BOOTSTAGEF_ERROR,
				    timer_get_boot_us());
}

ulong bootstage_mark_name(enum bootstage_id id, const char *name)
{
	int flags = 0;

	if (id == BOOTSTAGE_ID_ALLOC)
		flags = BOOTSTAGEF_ALLOC;

	return bootstage_add_record(id, name, flags, timer_get_boot_us());
}
```

两个入口最后走的都是 `bootstage_add_record`（第 118 到 152 行），它是按 ID 去表里查的，同一个 ID 只有头一次的打点会进表，后头的打点不覆盖。表满了它走 `log_warning("Bootstage space exhausted\n")` 的分支，已记的数据不动，新来的点就被丢掉了，表满的分支咱们没在本机触发过，后果是按源码推定的。表还没建的时候 `gd->bootstage` 是空指针，函数直接就返回了，注释把缘由写了下来，建表以前的 `hang()` 是会把错误打点带进来的，所以有了判空。

累加型的一对咱们也读了，`bootstage_start` 与 `bootstage_accum`（第 197 到 223 行）管反复进出的同一段代码，前者把起点记了下来，后者拿两个读数的差累进 `time_us`，报告的时候单列在 `Accumulated time:` 下。

想在 U-Boot 里加自己的点咱们念一遍用法，用 `bootstage_mark_name(BOOTSTAGE_ID_ALLOC, "名字")` 就行了，`BOOTSTAGE_ID_ALLOC` 是让表现场分配编号的旗标，时间戳是函数自己取的，旗标咱们数下来就两个，`BOOTSTAGEF_ERROR` 跟 `BOOTSTAGEF_ALLOC` 的定义在 `include/bootstage.h` 第 20 到 23 行。

## 微秒数由板级代码供给

打点要的是时间戳，bootstage 自己是不带计时器的，`include/bootstage.h` 第 222 到 227 行的声明写明白了约定，函数应当由 CPU 或板级的代码给出，咱们给不出它就链接报错，换句话说它站在开机起算的微秒数上，数准不准由微秒源说了算。

缺省的实现咱们抄在下面（U-Boot 提交 `40bafcab3bea` 的 `lib/time.c` 第 46 到 63 行），生效的配置是 `CFG_SYS_TIMER_COUNTER` 跟 `CFG_SYS_TIMER_RATE`：

```c
ulong timer_get_boot_us(void)
{
	ulong count = timer_read_counter();

#ifdef CFG_SYS_TIMER_RATE
	const ulong timer_rate = CFG_SYS_TIMER_RATE;

	if (timer_rate == 1000000)
		return count;
	else if (timer_rate > 1000000)
		return lldiv(count, timer_rate / 1000000);
	else
		return (unsigned long long)count * 1000000 / timer_rate;
#else
	/* Assume the counter is in microseconds */
	return count;
#endif
}
```

咱们把它做的事分开看，读数来自一个内存地址上的计数器，换算按每秒的 tick 数来，正好一百万就免了换算，快了就除，慢了就乘，向下计数的板子还有取反的一条（`CONFIG_SYS_TIMER_COUNTS_DOWN`）。

板子没定义 `CFG_SYS_TIMER_COUNTER` 的时候，文件里只剩第 65 到 67 行的 extern 声明，函数交给别的代码去给，全树咱们 grep 到十三个定义，`lib/time.c` 占了一处，`drivers/timer/` 下的驱动里有八个，剩下的四个在 `arch/` 下的架构与板级代码里。量出来的数准不准，根子在每个板子的微秒源上，所以换计时器的时候咱们连着微秒源一起看。

## SPL 与 U-Boot proper 之间的计时交接

SPL 咱们交代一句，它是 U-Boot 分两级的板子上被启动 ROM 带起来的那一小份，它再去把完整的 U-Boot 带起来，stash 咱们也交代一句，把打点记录写进约定内存的动作就是它做的，为的是给下一段接着用，交接点上的计时就得跟着走。

SPL 收尾的动作咱们抄在下面（U-Boot 提交 `40bafcab3bea` 的 `common/spl/spl.c` 第 812 到 815 行）：

```c
	bootstage_mark_name(get_bootstage_id(false), "end phase");
	ret = bootstage_stash_default();
	if (ret)
		debug("Failed to stash bootstage: err=%d\n", ret);
```

打完 `end phase` 以后它就把表 stash 出去了，更早的建表与打点在 `spl_common_init` 里（第 488 到 499 行），ID 是按阶段挑的（第 463 到 473 行），TPL 跟 VPL 咱们也交代一句，它们是排在 SPL 以前的两级加载阶段的叫法，三个阶段各有各的起止编号。包装函数咱们也读了，`bootstage_stash_default()` 跟 `bootstage_unstash_default()` 的定义在 `include/bootstage.h` 第 468 到 486 行，配置不开 `CONFIG_BOOTSTAGE_STASH` 的时候它俩都是空操作，返回的是 0，SPL 的数字就到 SPL 为止。

U-Boot proper 这一侧接表的地方咱们抄在下面（`common/board_f.c` 第 838 到 859 行）：

```c
/* Record the board_init_f() bootstage (after arch_cpu_init()) */
static int initf_bootstage(void)
{
	bool from_spl = IS_ENABLED(CONFIG_SPL_BOOTSTAGE) &&
			IS_ENABLED(CONFIG_BOOTSTAGE_STASH);
	int ret;

	ret = bootstage_init(!from_spl);
	if (ret)
		return ret;
	if (from_spl) {
		ret = bootstage_unstash_default();
		if (ret && ret != -ENOENT) {
			debug("Failed to unstash bootstage: err=%d\n", ret);
			return ret;
		}
	}

	bootstage_mark_name(BOOTSTAGE_ID_START_UBOOT_F, "board_init_f");

	return 0;
}
```

`from_spl` 为真的话就说明计时是从 SPL 来的，`bootstage_unstash_default()` 咱们看到它把记录读回来，读不到的时候也不算致命，`-ENOENT` 的分支放它过去，因为 SPL 那头是可能根本没开 stash 的，然后补上 `board_init_f` 的点。

预留与搬迁咱们在旁边看到两处，`reserve_bootstage` 把栈往下压出记录区要用的那么大一块（`common/board_f.c` 第 632 到 644 行），`reloc_bootstage` 在重定位的时候把表连着名字串搬过去（第 719 到 729 行）。三个 initcall 的排位咱们对着行号核了，`initf_bootstage` 排的是第 950 行，预留排的是第 1054 行，搬迁排的是第 1067 行。

建表与头一个点咱们也核了，`bootstage_init`（`common/bootstage.c` 第 535 到 551 行）建表用的是 `malloc`，`first` 为真的时候手工放进一个名为 `reset` 的点，时间是固定的 0，报告的第一行就是它，之后的每个点都是相对它量的。

进了 `board_init_r` 以后，`initr_bootstage`（`common/board_r.c` 第 300 到 305 行）补上的是 `board_init_r` 的点，调用咱们看到排在第 621 行，再往后的初始化收了尾，`main_loop` 的开头也有一个（`common/main.c` 第 42 到 47 行），两处咱们抄在下面：

```c
static int initr_bootstage(void)
{
	bootstage_mark_name(BOOTSTAGE_ID_START_UBOOT_R, "board_init_r");

	return 0;
}
```

```c
/* We come here after U-Boot is initialised and ready to process commands */
void main_loop(void)
{
	const char *s;

	bootstage_mark_name(BOOTSTAGE_ID_MAIN_LOOP, "main_loop");
```

## 交出内核以前的最后一点与三路报告

交出内核以前的收尾咱们抄在下面（U-Boot 提交 `40bafcab3bea` 的 `boot/bootm.c` 第 1442 到 1454 行的 `bootm_final` 函数）：

```c
void bootm_final(int flag)
{
	printf("\nStarting kernel ...%s\n\n",
	       (flag & BOOTM_STATE_OS_FAKE_GO) ?
	       " (fake run for tracing)" : "");

	bootstage_mark_name(BOOTSTAGE_ID_BOOTM_HANDOFF, "start_kernel");

	if (IS_ENABLED(CONFIG_BOOTSTAGE_FDT) && IS_ENABLED(CONFIG_CMD_FDT))
		bootstage_fdt_add_report();
	bootstage_stash_default();
	if (IS_ENABLED(CONFIG_BOOTSTAGE_REPORT))
		bootstage_report();
```

打完了 `start_kernel` 它就按配置分头走，`CONFIG_BOOTSTAGE_FDT` 的路把记录倒序写进设备树的 `bootstage` 节点（`common/bootstage.c` 第 320 到 326 行，倒序是为了让 Linux 内核按顺序打印，缘由写在第 290 到 293 行的注释里），stash 的路把表写进约定内存，`CONFIG_BOOTSTAGE_REPORT` 的路直接打印，报告的样子咱们拿文档样例说，`boot/Kconfig` 第 1359 到 1368 行的 help 里给了样例，列头咱们看到的是三个，Mark 是打点时刻的微秒数，Elapsed 是跟上一个点的差，Stage 列存的是阶段名，样例的数字是文档给的，本机的运行输出咱们没有。

打表的活儿在 `bootstage_report`（第 329 到 356 行），普通点排进 Timer summary 的表里，累加的点咱们看到单列在 `Accumulated time:` 下，相邻两点里上一个比当前还晚的时候基准归零（第 254 到 255 行），防的是时钟源换挡出负差，表溢出的时候它打两行提示，提示写明了配置 `CONFIG_(PHASE_)BOOTSTAGE_RECORD_COUNT`，容量咱们照着它调，点序咱们看到从 `reset` 一直排到 `start_kernel`，其中 `reset`、`board_init_f`、`board_init_r`、`main_loop`、`start_kernel` 五个点跟咱们前面核到的打点位置对得上，`bootm_start` 对应的打点咱们没有整段核过，它就不算在对上的里面，咱们照实记在这里。

## 板子跑起来以后用命令随时看

板子跑起来以后咱们不用重新量，`bootstage` 命令的子命令表咱们抄在下面（U-Boot 提交 `40bafcab3bea` 的 `cmd/bootstage.c` 第 65 到 71 行），生效的配置是 `CONFIG_BOOTSTAGE`：

```c
static struct cmd_tbl cmd_bootstage_sub[] = {
	U_BOOT_CMD_MKENT(report, 2, 1, do_bootstage_report, "", ""),
#if IS_ENABLED(CONFIG_BOOTSTAGE_STASH)
	U_BOOT_CMD_MKENT(stash, 4, 0, do_bootstage_stash, "", ""),
	U_BOOT_CMD_MKENT(unstash, 4, 0, do_bootstage_stash, "", ""),
#endif
};
```

子命令咱们数下来一共就两组，`report` 随时打一份当前累计的报告，stash 与 unstash 是把表写进内存跟读回来用的，两个是还要 `CONFIG_BOOTSTAGE_STASH` 才编进来的，帮助文本咱们在第 94 到 102 行看到了，地址没配的时候 stash 回一行 `No bootstage stash area defined`（第 49 到 52 行）。有个细节咱们照实说，命令处理函数的名字是 `do_boostage`，上游源码里就少了一个 t，咱们逐字引用，上游的名字咱们不替它改。

## 内存占用从构建产物里读出来

U-Boot 侧的内存占用咱们核到一处，就是前面 `reserve_bootstage` 在栈上压出的记录区，成型的读数落在 bootflint 这一侧，量内存的时候咱们不用跑起来，读构建产物的工具就够用了，`size` 的三列咱们交代一句，text 是代码加只读常量的合计，data 是有初值的全局变量，bss 是只占位清零的变量。

仓库的构建咱们跑过一遍（HEAD `0e4010541b8c`），配置照的是 `CMakeLists.txt` 第 19 到 23 行的默认，也就是 `-mcpu=cortex-m3 -mthumb -std=c17 -O2 -g3` 的那组选项，体积报告是构建自己打出来的，读数咱们抄在下面：

```text
   text	   data	    bss	    dec	    hex	filename
    200	      0	      0	    200	     c8	/tmp/v51/orig-build/bootflint.elf
```

读法咱们分三层说，预算是 [`src/linker.ld`](../../../../src/linker.ld) 里给的，第 11 到 15 行的 `MEMORY` 给了 FLASH 4M 与 RAM 64K，第 48 行把栈顶 `_estack` 定在了 `0x20010000`，栈是从那里向下长的，静态的占用是 data 加 bss 的合计，本固件的两个都是 0，FLASH 的占用是 text 加 data 的装载镜像，200 字节对的是 4M 的预算。动态的一笔来自后面的实验，DWT 变体在 `main` 入口读 `MSP` 得到的是 `0x2000ffe8`，到 `main` 入口为止栈用了 24 字节。ELF 文件本身是有 20652 字节的，大头是 `-g3` 带进来的 `.debug_*` 段，这些段是只待在文件里也不占目标内存的，`size` 的三列也不含它们，所以预算咱们看链接脚本，静态的占用咱们看 data 加 bss，动态的用量咱们读栈。

## 按手册开 DWT，QEMU 里读数恒为零

量首行日志时间的头一个想法是数 CPU 周期，DWT 咱们交代一句，它是 Cortex-M 调试部件里的周期计数器，`DWT_CYCCNT` 寄存器是随 CPU 周期累加的，本仓的 `src` 与 `include` 里没有任何计时代码，咱们 grep 了一遍，命中的是零，所以实验做在 `/tmp` 的变体里，变体在 `Reset_Handler` 标号以后插了一段开表代码，仓库的源码一行没动。

开表的顺序咱们按 ARMv7-M 架构参考手册写，地址与位定义咱们引自手册，置 `DEMCR`（`0xE000EDFC`）的 TRCENA 位打开跟踪，清零的是 `DWT_CYCCNT`（`0xE0001004`），再置 `DWT_CTRL`（`0xE0001000`）的 CYCCNTENA 让它开始累加，`main.c` 那一侧在 `uart_init` 的前后与首行后各读一次，还把 `DEMCR` 与 `DWT_CTRL` 的读回打了出来。手册咱们手边没有，真正的开发板也没有条件接触，这套用法是按手册写的，数只有 QEMU 一侧的。

变体跑起来的输出咱们抄在下面（`qemu-system-arm` 11.1.3 跑的，原样连跑了两遍，输出是逐字相同的）：

```text
bootflint v0 · hello from QEMU mps2-an385
DEMCR=0x00000000 DWT_CTRL=0x00000000 msp=0x2000ffe8
cycles since reset: at main 0x00000000, after uart_init 0x00000000, after first line 0x00000000
two reads back to back: 0x00000000 0x00000000
```

三个时刻读到的都是 0，连着两读读到的也是 0，寄存器读回来的也还是 0，加了 `-d unimp` 的对照以后，每次访问 QEMU 都记一行 `unassigned area of PPB` 的日志，PPB 咱们交代一句，它是 QEMU 日志里对私有外设总线区的叫法，是 `0xE0000000` 起的调试与系统控制区，offset 是相对它算的，`0x1004` 对应的就是 `0xE0001004`，两条写对应的是开表的头尾，前两条读对应的是 `main` 里的头两个读点，问候行以后的读对应的是首行后的读点，读回来的值恒为 0，说明 QEMU 没把 DWT 的寄存器区接上实现。`-icount` 咱们试了 `shift=0` 与 `shift=6` 两档，输出与原样运行完全一致而且读数依旧是 0，变体本身是能跑的，问候行照常打了出来，`MSP` 的读数 `0x2000ffe8` 是真实读到的，所以按手册写的开表序列没有破坏原路径，只是 DWT 在这块板子上是没有的，周期计数在 mps2-an385 上是量不出任何数的。

## 换成 SysTick，这块板上量得出数

SysTick 咱们交代一句，它是 Cortex-M 内核自带的 24 位倒数定时器，QEMU 是把它实现了的，所以它是 mps2-an385 上能给出数的计时源。变体二的 `startup.S` 用的是仓库原版，启用放在 `main` 的开头，寄存器咱们报一下，`SYST_CSR` 管的是控制与状态，`SYST_RVR` 存的是重装值，`SYST_CVR` 存的是当前值，`SYST_CALIB` 存的是校准值，地址在 `0xE000E010` 到 `0xE000E01C` 的区间里，出处也是手册里的，写法咱们报一遍，`SYST_RVR` 咱们置到最大，`SYST_CVR` 咱们清零，`SYST_CSR` 咱们置的是 5，为的是 ENABLE 加 CLKSOURCE 且不开中断，然后每做完一步咱们读一次 CVR。

两遍运行的输出咱们逐字抄在下面（连跑了两遍，两遍是不同的）：

```text
bootflint v0 · hello from QEMU mps2-an385
SYST_CSR=0x00000005 SYST_CALIB=0x0000270f
systick(cvrdn): at main 0x00000000, after uart_init 0x00fffa3d, after first line 0x00ffec9a
dwt contrast: 0x00000000 ctrl=0x00000000 demcr=0x00000000
```

第二遍咱们也逐字抄在下面：

```text
bootflint v0 · hello from QEMU mps2-an385
SYST_CSR=0x00000005 SYST_CALIB=0x0000270f
systick(cvrdn): at main 0x00000000, after uart_init 0x00000000, after first line 0x00fff177
dwt contrast: 0x00000000 ctrl=0x00000000 demcr=0x00000000
```

`SYST_CSR` 的读回是 `0x5`，配置是生效了的，`SYST_CALIB` 的读回是 `0x0000270f`，低 16 位的 TENMS 是 9999。CVR 是从 `0xFFFFFF` 向下走的，从启用的时刻到首行读完，第一遍差出的是 4965 刻度，第二遍差出的是 3720 刻度，同一个固件两遍的数不同，这是仿真时间的性质，它跟的是什么咱们只有推定，咱们归因到 QEMU 的虚拟时钟而不是执行的指令数上，归因本身咱们没有核过，所以数要当仿真时间读而不能当程序工作量读，毫秒换算咱们标成推定，按手册的语义 TENMS 是 9999 就意味着 10 毫秒对应 10000 刻度，一刻度约是 1 微秒而 4965 刻度约是 5.0 毫秒，QEMU 给 SysTick 供的钟咱们没有核。

启用后紧接的读数是 0，两遍的读数都是 0，第二遍连 `after uart_init` 读回来的也还是 0，计数器要等一个刻度边界才把重装值装载了开始走，读到了 0 并不代表没启用，`SYST_CSR` 的读回已经证明了配置在，所以在启用与读数之间咱们要隔着事做，贴着读的话只会拿到 0。同一遍运行里咱们留的 DWT 对照读数是三项全 0，两个计时源在同一块板上的差别直接可见。

## 终点与交接

终点咱们按腿分开收，U-Boot 侧停在 `bootm_final` 的 `start_kernel` 点与随后的报告，bootflint 侧停下来的地方是两个实测，DWT 的读数恒为 0，日志里记的是 `unassigned area of PPB`，SysTick 从启用到首行量出的是 4965 与 3720 刻度，内存占用的读数是 text 200，data 与 bss 读到的都是 0。

证据等级咱们照实报，U-Boot 部分咱们只看了源码，构建与运行咱们都没有做，报告的样子只有文档样例，bootflint 部分咱们在 QEMU 里观察到，`size` 的读数是工具读构建产物得到的，跟 QEMU 的串口输出是分开记的，仓库的源码一行没动，两个变体目录都做在了 `/tmp` 里，当时的输出与读数都抄在本篇里了。还有几处是咱们按通用理解补的交代，SPL 是什么、MCUboot 是什么，另有 `-ENOENT` 放行的那句读法，源码里它对应魔数无效的分支（`common/bootstage.c` 第 445 到 448 行），这几处咱们在事实材料里没有找到对应的出处，所以照实登记在这篇里。

跟前面几篇的分工咱们也摆一下，静态核对与入口地址的活在[用 ELF、链接映射和反汇编核对入口与地址](47-elf-map-and-disassembly.md)里，故障了怎么定位的活在[第一行串口日志还没出来，怎样用 GDB 和异常状态定位](48-debug-before-first-log.md)的那一篇里，本篇管的是时间轴在哪看点，量时与量内存的手法到这里就齐了。

编十的活儿是把三条链串起来读，MCUboot 咱们交代一句，它是一个开源的启动程序库，管固件镜像的校验和换版，编十的头一篇是[接 RTOS 册：对照 MCUboot 如何选镜像，FreeRTOS 和 RT-Thread 如何接手](../10-three-paths/52-into-the-rtos-book.md)的那一篇里，那边复用的是前面核过的位置，不依赖本篇的实验，量过的数字都锚在提交上，到那一编引用的时候按篇取用就行。
