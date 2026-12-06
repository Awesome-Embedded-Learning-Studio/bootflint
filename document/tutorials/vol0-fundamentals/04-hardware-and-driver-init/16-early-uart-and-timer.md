---
title: "16 · 早期串口和计时器：第一行日志、延时与超时靠什么"
description: "从 bootflint 发一个字节的忙等，读到 U-Boot 的 debug UART 和横幅，再沿着计数器看延时与超时怎么加上期限。"
chapter: 4
order: 16
platform: u-boot
difficulty: intermediate
language: c
tags:
  - uart
  - timer
  - polling
  - u-boot
---

# 早期串口和计时器：第一行日志、延时与超时靠什么

本篇接着同一编的上一篇读。上一篇读的是[外部 DRAM 怎么带起来：内存控制器配置与读写训练](15-bring-up-dram.md)，那一篇把外部 DRAM 带起来了，DRAM 之前的日志和计时却没有交代。这两样东西的来历有一个前提，外设得是可访问的，前提那一步在[外设从不可用到可访问：电源、时钟、复位与引脚复用](14-peripheral-becomes-accessible.md)的那一篇里，讲的是电源、时钟、复位和引脚复用怎么配。本篇假设咱们会 C 的基本语法，手边有 U-Boot 提交 `40bafcab3bea` 的工作副本。bootflint 是咱们自己在写的启动程序，咱们要是已经在 QEMU 的 `mps2-an385` 上让它出过一行字，读起来就顺了，可是这一步不是必需的。笔者没有在 QEMU 或者真正的开发板上跑过它，下面说的话都来自读源码。

本篇读的是启动早期的两条通道，一条管的是送字，另一条管的是量时间。bootflint 一侧只有 [`src/uart.c`](../../../../src/uart.c) 里的一段忙等，发字节以前反复读的是状态寄存器，延时和超时的写法，笔者在它的源码里一处也没有找到。笔者在 `src/` 和 `include/` 里搜过 `delay`、`timer`、`tick`、`timeout` 这些词，找到的匹配是零，所以延时和超时这两件事整段都来自 U-Boot 那一侧。

U-Boot 那一侧的行号对着提交 `40bafcab3bea`，bootflint 的行号对着工作区里这一版源码。笔者跟的板子是 `configs/rock_defconfig`，也就是 Rockchip RK3188 上的 Radxa Rock 板，`CONFIG_DEBUG_UART` 和 `CONFIG_TIMER` 都打开了，实际走不走得通是没核实的。debug UART 的名字是早期调试串口，它跳过的是设备模型（driver model），基址和时钟在编译的时候就写死了，是专门留给早期阶段用的。设备模型管的是把驱动和设备对上号这件事。讲 DRAM 的那一篇用的是 puma-rk3399 的配置，它的 defconfig 里没有 `CONFIG_TIMER`，咱们在那块板子上读不到 `drivers/timer/` 这一层。

## 起点：栈和 `.data` 都好了，UART 的寄存器一位也没动

本篇的起点有两处，bootflint 的 `main`，还有 U-Boot 那一侧的入口，两边的栈和全局数据都已经就位。bootflint 的 `main` 不是在复位那一瞬间进来的，笔者对着 `src/startup.S` 第 19 到 37 行看了一遍，这几段代码做完了三件事，栈指针已经设好了，`.data` 的初值从 Flash 复制到了 RAM，`.bss` 也清零了，然后第 37 行的 `bl main` 才把处理器交进了 C 函数。

UART0 的基址和三个寄存器偏移写在 `src/uart.c` 第 13 到 17 行，`UART0_BASE` 的值是 `0x40004000`，三个寄存器依次加了 `0x00`、`0x04`、`0x08`。这些宏写的都是地址，碰到硬件的动作一次也没有发生，所以咱们在 `main` 里调 `uart_init()` 以前，串口那边的寄存器，咱们还没有动过。

U-Boot 那一边的起点不一样。SPL 就是 U-Boot 分两级的板子上被芯片里改不了的启动 ROM 带起来的那一小份，它再去带完整的 U-Boot。咱们进入 SPL 的时候，启动 ROM 已经把镜像装进了早期内存（片内 SRAM），并且跳了过来，所以接手的时候，代码已经跑起来了，早期内存也有一块空着的。debug UART 的基址 `0x20064000` 和 24MHz 输入时钟，是在 `configs/rock_defconfig` 第 26 到 27 行定下来的。两个值的来源是配置，设备树（device tree）还没解析的时候它们就能用。设备树是描述板上有什么硬件的那棵数据结构，解析它的人是 U-Boot 自己。

## bootflint 发一个字节：读发送缓冲满的标志，满了就原地转

bootflint 这边要看的两个函数在 `src/uart.c` 第 23 到 33 行，`CMakeLists.txt` 第 13 行把 `src/uart.c` 列进了 `bootflint.elf`，笔者没有在驱动这边找到配置开关。

```c
void uart_init(void) {
    UART_CTRL |= UART_CTRL_TXEN | UART_CTRL_RXEN;
}

void uart_putc(char c) {
    while (UART_STATE & UART_STATE_TXF) {
        /* 等发送缓冲空出来。QEMU 的模型写完 DATA 当场就把字节取走,
         * 所以这个循环在仿真里一次也不转 */
    }
    UART_DATA = (uint8_t)c;
}
```

`uart_init` 把控制寄存器的发送使能和接收使能两位置了起来，两个宏 `UART_CTRL_TXEN` 和 `UART_CTRL_RXEN` 是在第 19 到 21 行定义的。笔者读 `uart_putc` 的时候，看到它读的是状态寄存器的第 0 位，第 0 位的名字是 `TXF`，它为 1 的时候，发送缓冲就是满的，于是循环掉头回到了开头，又读了一遍，读到 0 的时候才把字节写进数据寄存器，写进去的那一行是第 32 行。笔者数下来这里只有一个条件，只要 `UART_STATE & UART_STATE_TXF` 的结果非零，咱们就继续转，计数器是空的，超时的出口也没有留。

串口发字节的速度远慢于 CPU 写寄存器的速度，所以硬件准备了一个“还满着”的标志，它的用途是告诉软件不要急着灌。笔者把反复读一个状态位的做法叫忙等，软件的做法是自己站在寄存器前面，一遍遍地读状态寄存器，读的时候不去睡觉，也不去干别的活，所以也叫轮询等待。同一个文件第 35 到 42 行的 `uart_puts` 也是在这个标志上等的，它遇到换行的时候补的是回车，发的是原字符，于是一个换行在串口上变成了两个字节。

## debug UART 这一层：宏拼出的函数，和它底下等的状态位

笔者在 `_printch` 这里多停了一下，它是 debug UART 那一组函数里真正发字节的那个，`printch` 和 `printascii` 调的都是它。这一组函数不是写在普通 C 文件里的，它们由 `include/debug_uart.h` 第 136 到 154 行的宏 `DEBUG_UART_FUNCS` 拼出来，宏本身受 `CONFIG_DEBUG_UART` 的控制，配置写的是 `configs/rock_defconfig` 第 28 行。

```c
#define DEBUG_UART_FUNCS \
\
	static inline void _printch(int ch) \
	{ \
		if (ch == '\n') \
			_debug_uart_putc('\r'); \
		_debug_uart_putc(ch); \
	} \
\
	void printch(int ch) \
	{ \
		_printch(ch); \
	} \
\
	void printascii(const char *str) \
	{ \
		while (*str) \
			_printch(*str++); \
	} \
```

每个串口驱动在自己的源码里展开这一大段宏，笔者在 `drivers/serial/ns16550.c` 第 363 行看到其中一次展开。这次展开的结果，是驱动里多出了 `printch`、`printascii`、`printhex2` 这些函数。

笔者看到 `_printch` 只判断了换行这一件事，判断的写法是 `ch == '\n'`。`include/debug_uart.h` 第 202 到 218 行还留了宏的另一半，配置没打开的时候，这些函数全变成了空宏，于是调用处写下的字符，全都丢在那里了。

这一层底下挡路的也是状态位，`THRE` 和 bootflint 的 `TXF` 属于同一类，只是寄存器的地址和位号都不一样，笔者对着 `ns16550.h` 的位定义核过一遍。`drivers/serial/ns16550.c` 第 350 到 361 行的循环等的就是 `THRE`，`drivers/serial/Kconfig` 第 231 到 235 行的 choice 把 `DEBUG_UART_NS16550` 定成了默认项，第 295 到 297 行补了一句 `depends on SYS_NS16550`。

```c
static inline void _debug_uart_putc(int ch)
{
	struct ns16550 *com_port = (struct ns16550 *)CONFIG_VAL(DEBUG_UART_BASE);

	while (!(serial_din(&com_port->lsr) & UART_LSR_THRE)) {
#ifdef CONFIG_DEBUG_UART_NS16550_CHECK_ENABLED
		if (!NS16550_read_baud_divisor(com_port))
			return;
#endif
	}
	serial_dout(&com_port->thr, ch);
}
```

`lsr` 的名字是线路状态寄存器，`THRE` 是 1 的时候，发送保持寄存器已经空了，能收下一个字节了。条件取反写成了 `!`，所以只要 `THRE` 还是 0，咱们就接着转。

循环里只留了一处可选出口，选项打开的时候，咱们每转一圈读一次波特率分频，读到 0 就直接返回了，字符也就丢掉了。笔者在 `configs/rock_defconfig` 里没有找到上述选项，`grep -c` 的结果是 0，所以这块板子上，咱们用不上出口，在 `THRE` 一直不来的情况下，循环就一直转下去了。

bootflint 读 mps2-an385 那颗串口（CMSDK APB UART）的第 0 位，U-Boot 读 `lsr` 的第 5 位，咱们在两边等的是同一类状态位。

## 串口没就绪时字符转给 debug UART，横幅要等真正的设备起来

笔者读到真正的串口设备还没起来的时候，`putc` 和 `puts` 就换了一条路。判断写在了 `common/console.c` 第 733 到 737 行和第 774 到 777 行，读的是 `gd->flags` 里的 `GD_FLG_SERIAL_READY`，没置上的时候，字符走的是 debug UART 的 `printch` 和 `printascii`。`gd` 是 U-Boot 的全局数据结构，它的类型是一个指针，各个阶段共用的状态都挂在上面。

```c
	/* if we don't have a console yet, use the debug UART */
	if (IS_ENABLED(CONFIG_DEBUG_UART) && !(gd->flags & GD_FLG_SERIAL_READY)) {
		printch(c);
		return;
	}
```

笔者把两个函数摆在一起看，用了同一句判断，交出去的却是两个不同的函数，`putc` 交给的是 `printch`，`puts` 交给的是 `printascii`，`puts` 这边的位置是 `common/console.c` 第 774 到 777 行。

笔者数了一遍，两个条件都成立的时候才会转，`CONFIG_DEBUG_UART` 得是打开的，串口设备那时还是空的。标志置位的地方在 `drivers/serial/serial-uclass.c` 第 203 到 205 行，也就是 `serial_find_console_or_panic()` 找到控制台设备之后的几行。

横幅指的是启动时串口上出现的那行 `U-Boot <版本> (<编译日期>)`，它不是在 debug UART 那一段打印的。笔者读的函数是 `common/console.c` 第 1020 到 1031 行的 `console_announce_r`，调它的是 `common/board_r.c` 第 736 行的 `INITCALL(console_announce_r)`，它的位置排在 `console_init_r`（`common/board_r.c` 第 734 行）和 `stdio_add_devices`（第 729 行）之后，所以轮到它的时候，真正的串口设备已经在了。

```c
int console_announce_r(void)
{
#if !CONFIG_IS_ENABLED(PRE_CONSOLE_BUFFER)
	char buf[DISPLAY_OPTIONS_BANNER_LENGTH];

	display_options_get_banner(false, buf, sizeof(buf));

	console_puts_select(stdout, false, buf);
#endif

	return 0;
}
```

笔者看下来，函数体做的是拼版本串和送标准输出两步，版本串拼进的是栈上的缓冲区，送出去靠的是 `console_puts_select(stdout, false, buf)`。`CONFIG_PRE_CONSOLE_BUFFER` 打开的时候，整个函数体就一起消失了，横幅改由预控制台缓冲区送了出去，所以咱们在上面看到的 `#if` 是在挑输出通道。

送出去的内容在 `lib/display_options.c` 第 18 到 35 行拼。第 23 到 24 行的 `snprintf` 取的前缀是 `newlines ? "\n\n" : ""`，`console_announce_r` 传的是 `false`，所以前缀是空的，补两个换行的是第 32 行，咱们看到的横幅因此只在末尾空着一行。源字符串是 `common/version.c` 第 14 行的 `version_string`，紧跟横幅的是 `common/board_r.c` 第 737 行的 `show_board_info`，打的是 `Model:` 那一行。

## 要读时间，`get_ticks` 得有一个 timer 设备

`get_ticks` 的全文在 `lib/time.c` 第 86 到 112 行，整段包住的条件是 `#if CONFIG_IS_ENABLED(TIMER)`，第 69 行写下的就是它，能进来的前提是 `configs/rock_defconfig` 第 66 行的 `CONFIG_TIMER=y`。第 91 到 99 行是入口的一段，第 86 到 90 行写的是函数签名和两个局部变量，取数的代码在第 102 到 111 行，失败的时候分两处 `panic`，后两段咱们没有贴出来。

```c
	if (!gd->timer) {
		int ret;

		if (IS_ENABLED(CONFIG_TIMER_EARLY))
			return timer_early_get_count();

		ret = dm_timer_init();
		if (ret)
			panic("Could not initialize timer (err %d)\n", ret);
```

`gd->timer` 为空的时候，函数要做的是找到 timer 设备并且挂上去，等设备找到了，每次调用的计数都从它那儿来。`CONFIG_TIMER_EARLY` 打开的时候，函数走的就是 `timer_early_get_count()`，绕过了设备模型，它的实现在 rockchip 和 ARM 的通用路径上都没有找到，笔者只核到别的计时器驱动里有定义。

U-Boot 手里是没有 RTC 的，也没有中断驱动的系统时钟，笔者看到它问时间时读的是某个自由计数器数到了几。芯片里的计数器一直在跑，软件的做法是只读不写，所以两次读数的差就是过了多少时间。

## rockchip 的计数器倒着数，驱动取反以后才是一直上涨的数

笔者读的取数地方是 `drivers/timer/timer-uclass.c` 第 33 到 42 行的 `timer_get_count`，`dm_timer_init()` 挑设备的过程写在同一份文件里，笔者读到的是第 125 到 140 行和第 159 到 172 行两段。整条路走通的前提在配置上，`CONFIG_ROCKCHIP_TIMER=y` 这一行写的是 `configs/rock_defconfig` 第 68 行，`depends on TIMER && ARCH_ROCKCHIP` 的约束在 `drivers/timer/Kconfig` 第 238 到 243 行，`drivers/timer/Makefile` 第 26 行把它编进了构建。

```c
int notrace timer_get_count(struct udevice *dev, u64 *count)
{
	struct timer_ops *ops = timer_get_ops(dev);

	if (!ops->get_count)
		return -ENOSYS;

	*count = ops->get_count(dev);
	return 0;
}
```

笔者看到 `timer_get_count` 从设备的操作表里取 `get_count` 调用，操作表里没有这一项的时候，返回的是 `-ENOSYS`。uclass 是同一类设备共用的接口，`get_count` 就是计时器接口里的一个方法。

```c
static u64 rockchip_timer_get_count(struct udevice *dev)
{
	struct rockchip_timer_priv *priv = dev_get_priv(dev);
	uint64_t cntr = rockchip_timer_get_curr_value(priv->timer);

	/* timers are down-counting */
	return ~0ull - cntr;
}
```

rockchip 的 `get_count` 读的是 `timer_curr_value0` 和 `timer_curr_value1` 两个寄存器，拼成一个 64 位的数，再用 `~0ull - cntr` 把倒计数翻了回来。倒计数是芯片的常见做法，它是从全 1 往下减的，减到 0 之后又回到全 1 了，咱们取反以后，拿到的数一直往上涨。

计时器这一侧走的是设备模型，管计时的硬件要靠它找出来。笔者数下来 `dm_timer_init()` 留了四条出口。`gd->timer` 已经有值的时候就返回 0。`gd->dm_root` 还没建好的时候就返回 `-EAGAIN`。`/chosen` 里写了 `tick-timer` 的时候按节点找设备，节点没写的时候退到第一个 timer 设备。找到的设备存进 `gd->timer`，连一个都没有的时候就返回 `-ENODEV`。

`rockchip_timer_probe` 探测的时候，调用的函数是 `drivers/timer/rockchip_timer.c` 第 146 行的 `rockchip_timer_start`。后者看到计数器跑起来了，装载值又是全 1 的时候就返回 0。两个条件不成立的时候，它把计数器关掉了，把两个 32 位装载值写了进去，最后把计数器启动了（`drivers/timer/rockchip_timer.c` 第 118 到 130 行），笔者对过一遍。

## 延时算出终点，超时给忙等加一个期限

笔者读到的 `__udelay` 在 `lib/time.c` 第 182 到 190 行，是延时一侧的核心。`usec_to_tick` 写在同一份文件的第 174 到 180 行，算法是把微秒数乘上每秒的计数次数，再除以一百万以后得到的就是计数值。

```c
void __weak __udelay(unsigned long usec)
{
	uint64_t tmp;

	tmp = get_ticks() + usec_to_tick(usec);	/* get current timestamp */

	while (get_ticks() < tmp+1)	/* loop till event */
		 /*NOP*/;
}
```

笔者看到 `__udelay` 算的是当前计数加上差值，算完了以后，它读的是计数，读到超过了终点，它就退出了，注释写的是 `loop till event`。失败分支的位置是空的，计数器要是不动了，咱们就永远等不到出口。

`udelay` 在 `__udelay` 外面包了一层，每一轮都调用了 `schedule()`，把长延时切成了不超过 `CFG_WD_PERIOD` 的小段，每段都交给了 `__udelay`，段数减到 0 的时候才收尾。分岔的地方在 `CONFIG_UTHREAD` 上，它打开的时候，计时用了 `timer_get_us()`，调度用了 `uthread_schedule()`，没打开的时候直接调 `__udelay`。`CFG_WD_PERIOD` 的默认值在同一个文件第 22 到 24 行，写的是 10 秒。`schedule()` 在没有 `CONFIG_CYCLIC` 的时候只是一个内联函数，转调的仍然是 `uthread_schedule()`，它的代码在 `include/u-boot/schedule.h` 第 8 到 25 行，笔者核过这一段。

超时那一边的宏，笔者读到的是 `include/wait_bit.h` 第 37 到 73 行的 `BUILD_WAIT_FOR_BIT`，第 75 到 85 行按类型各展开了一份，展开出来的名字是 `wait_for_bit_8`、`wait_for_bit_32` 这一类，下面用到的 `wait_for_bit_32` 就是按 32 位类型展开出来的。谁包含了 `include/wait_bit.h` 就能用，用到的配置开关是零。

```c
{									\
	type val;							\
	unsigned long start = get_timer(0);				\
									\
	while (1) {							\
		val = read(reg);					\
									\
		if (!set)						\
			val = ~val;					\
									\
		if ((val & mask) == mask)				\
			return 0;					\
									\
		if (get_timer(start) > timeout_ms)			\
			break;						\
```

咱们进循环以前记下的是开始时刻 `get_timer(0)`，每转一圈读的都是寄存器，位对上了返回 0，超过 `timeout_ms` 的时候，它跳出了循环，打的一行是 `Timeout`，返回的是 `-ETIMEDOUT`。等的时候每圈调 `udelay(1)` 让出一点时间，可选地调 `ctrlc()` 让用户按键能中断，按了返回 `-EINTR`。

`get_timer` 的单位是毫秒，笔者手里的证据是 `lib/Kconfig` 第 238 到 244 行，`SYS_HZ` 的默认值是 1000。换算的地方是 `lib/time.c` 第 130 到 137 行的 `tick_to_time`，它把计数值乘上了 `CONFIG_SYS_HZ`，再除以 `get_tbclk()` 给出的每秒计数次数。所以咱们传进去的超时参数是毫秒，底层读的还是计数值。

笔者逐行核了一遍，`wait_for_bit` 比前面两个循环多出了两行，一行记了开始时刻，另一行写了期限判断。bootflint 的循环缺了这两行，缺了以后没有返回错误的机会。

## 走不通的几种情形

发送缓冲满的标志一直不落，是最容易碰上的一种。`UART_STATE` 第 0 位一直是 1 的时候，`src/uart.c` 第 28 行的循环体是空的，里面只放了一段注释，`UART_DATA` 那一行也就永远执行不到了，后面的 `uart_puts` 和 `main` 里的死循环都跟着停了，咱们在串口上等不到一个字。

笔者从源码还能推出 debug UART 被调用得太早的情形。`CONFIG_DEBUG_UART=y` 的板子上，`debug_uart_init()` 还没有跑的时候，调用 `puts` 的人就已经有了，真正的串口那时候还是空的，`lsr` 里等不到 `THRE` 置位（未初始化串口的读回值取决于硬件），最后停住的地方是 `drivers/serial/ns16550.c` 第 354 行。

`drivers/serial/Kconfig` 第 638 到 641 行的说明写得很直白，它写的原话是 `If this is disabled, putc() might sit in a tight loop if it is called before debug_uart_init() has been called.`，说的是检查选项关掉以后，初始化以前调 `putc()` 有卡在循环里的可能，咱们这块板子上就少了这层检查。

一个 timer 设备也找不到的时候，停下来的代码在 `lib/time.c` 第 97 到 99 行。`dm_timer_init()` 返回了 `-ENODEV` 或者 `-EAGAIN`，`panic` 打出来的是 `Could not initialize timer` 和错误码，后面的路是死循环，咱们第一次用到时间的调用就停在那里了。

笔者倒觉得等待超时是好事。`wait_for_bit_32` 等的位在 `timeout_ms` 毫秒内一直没变，跳出的位置是 `include/wait_bit.h` 第 57 到 58 行，第 69 到 70 行打的那一行是 `Timeout (reg=... mask=... wait_set=...)`，级别用的是 `debug()`，然后返回的是 `-ETIMEDOUT`。调用方拿到的是非零返回值，做的是打印、重试还是放弃，决定的人是它自己，这一层没有 `panic` 的动作。

## 终点：一条能出字的串口和一个只涨不回的计数

咱们走到这里的时候，bootflint 那一侧拿着一条能出字的串口，U-Boot 那一侧多了一个可以问时间的计数器。前者让后面的日志有地方去，后者给 `get_timer`、`udelay`、`wait_for_bit` 提供了可读的东西。

笔者看到改动的寄存器都留在了硬件里。bootflint 只动了 UART 控制寄存器，把发送和接收使能置了起来（`src/uart.c` 第 24 行），波特率还是原来的值。U-Boot 的 `_debug_uart_init` 等发送器空（`drivers/serial/ns16550.c` 第 317 行），把算好的分频写进 `dll` 和 `dlm`，顺手配好了 `ier`、`mcr`、`fcr`、`lcr`，它们的行号是 `drivers/serial/ns16550.c` 第 326 到 335 行。

笔者看到的计时一侧的变化是，填上 `gd->timer` 的地方是 `drivers/timer/timer-uclass.c` 第 167 行，rockchip 的计数器在 `rockchip_timer_start` 里被写成从全 1 往下掉的自由计数器，写它的地方是 `drivers/timer/rockchip_timer.c` 第 125 到 130 行。归零和回绕都是没人管的，想等很长时间的话，自己按差值算是躲不掉的。

本篇只看了源码，笔者没有构建，也没有在 QEMU 或者真正的开发板上运行过。下面几件是笔者没能核到的，咱们可以自己顺着查：

- rk3188 的设备树不在工作副本里，`/chosen` 里的 `tick-timer` 指向哪个节点，笔者没核到，因为 U-Boot 的提交用 `OF_UPSTREAM` 从上游内核树取 dts。
- `CONFIG_TIMER=y` 在这块板子上真的让 `gd->timer` 指到 rockchip 的驱动，笔者只核了配置项和 `drivers/timer/Makefile` 第 26 行的编译规则，构建那一步笔者没有做。
- 笔者没有找到 rockchip 板上 SPL 阶段建控制台的调用点，`common/spl/spl.c` 第 870 到 887 行的 `preloader_console_init` 在 `board/` 下只有 nxp 和 compulab 的板子在调用。
- `timer_pre_probe` 从时钟框架或 `clock-frequency` 属性取频率的那条路径只读了源码，位置是 `drivers/timer/timer-uclass.c` 第 51 到 78 行，展开到 `clk_get_rate` 里面那一步笔者没有做。

下一篇咱们读的是[轮询、中断控制器和看门狗分别什么时候启用](17-polling-nvic-watchdog.md)，问的是轮询、中断控制器和看门狗分别什么时候启用。
