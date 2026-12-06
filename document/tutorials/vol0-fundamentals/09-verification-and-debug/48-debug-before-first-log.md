---
title: "48 · 第一行串口日志还没出来，怎样用 GDB 和异常状态定位"
description: "给 bootflint 制造一次 udf 故障，在 QEMU 加 GDB 下看 fault 状态寄存器，再对照 U-Boot 的 debug_uart 与 hang()。"
chapter: 9
order: 48
platform: cortex-m
difficulty: intermediate
language: c
tags:
  - gdb
  - qemu
  - hardfault
  - debugging
---

# 第一行串口日志还没出来，怎样用 GDB 和异常状态定位

咱们从上一篇[用 ELF、链接映射和反汇编核对入口与地址](47-elf-map-and-disassembly.md)的结尾接过来，那篇把 `bootflint.elf` 的符号地址逐个核对清楚了，咱们手里于是多了一样靠得住的东西，断点设在这些地址上就靠得住了。本篇要做的事咱们交代清楚，bootflint 是咱们自己在写的启动程序，咱们让它故意故障一次，看的却是故障以后手里还剩什么信息。篇名的场景咱们摆得再具体些，`main` 的头一条指令换成汇编器保留的未定义指令 `udf #1`，复位、向量表、启动代码一路都走得通了，可是进了 `main` 就触发异常，串口的输出一行都没有，咱们要学的就是日志缺席的时候怎么定位。

证据的分量咱们分成两半说，bootflint 侧的实验咱们是在 QEMU 里观察到的，机器是 QEMU 里的板子 `mps2-an385`，Cortex-M3 的核，工具是 `qemu-system-arm` 加系统里的 `gdb`（`18.1`），本机的 `arm-none-eabi-gdb` 与 `gdb-multiarch` 都没有装，实验做的日子是 2026-12-01，产物与变体源码都留在 `/tmp/vol0-48/` 的目录里，仓库本身倒是没动。U-Boot 的部分咱们只看了源码，咱们把提交锚定在 `40bafcab3bea`，构建咱们没有做过，运行咱们也没有做，咱们手头的 U-Boot 工作副本是浅克隆，完整的历史不在咱们手里，本册的写法也不许咱们构建第三方项目，该写推定的地方咱们就照实写推定。行号的基准咱们也说一句，bootflint 侧对着 2026-12-01 的工作副本，U-Boot 侧对着的是 `40bafcab3bea` 这个提交，本篇引用源码时报的只是项目、提交、路径与行号，链接咱们一概不放——例外是下面要贴的 bootflint 侧源码，那里有几处相对链接指向本仓的工作副本，咱们照实留着。

## 向量表只有两个字，故障的去处没有登记

故障来了处理器跳去哪里，咱们本该能在向量表里查到，咱们从 [`src/startup.S`](../../../../src/startup.S) 的向量表读起。向量表咱们照全册的口径交代一遍，它是硬件复位以后取栈指针与第一条指令地址的表，Cortex-M 的异常也查它，第几号异常看的就是第几个字，数法咱们全册统一从 0 起头，第 0 字放栈指针的初值，第 1 字放的是复位向量。位置咱们报一下，bootflint 的工作副本里它是 `src/startup.S` 第 12 到 16 行，把它保在 `.text` 最前的是链接脚本 [`src/linker.ld`](../../../../src/linker.ld) 第 19 到 26 行的 `KEEP`，KEEP 的用途咱们上一篇见过，它是保住段不被 `--gc-sections` 回收的写法，落点定在了 `0x00000000`，原文咱们贴在下面：

```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */

.section .text
```

表里的字咱们数一遍，`.vectors` 段的 8 字节里登记的只有它们俩，`_estack` 占的是第 0 字，`Reset_Handler` 占的是第 1 字。Cortex-M3 的向量表里第 3 字（偏移 `0x0C`）该轮到的就是 HardFault 向量，HardFault 咱们交代一句，它是异常里的兜底号，别的异常没使能处理函数的时候都归它，可是表里偏偏没有第 3 字，`0x0C` 的位置落在紧跟着的 `.text` 段机器码上，读出来的值由代码的排布决定。正常路径的终点 bootflint 另有安排，仓库版文件第 37 行的 `bl main` 调完以后，第 39 行的 `b .` 负责停机，故障路径倒是没有任何安排，向量表里没有它的字，代码里也没有它的处理函数。

向量表缺字的后果咱们用白话摆出来，向量表是出事以后跳去哪里的地址表，表里没写的号，CPU 拿到的是排在后面的代码，当地址一跳就出事了。

## 变体 A 让 main 一开跑就触发异常，QEMU 日志记下整条升级链

实验的场地咱们设在 `/tmp/vol0-48/faultA/` 的目录里，仓库的 `src`、`include`、`cmake` 与 [`CMakeLists.txt`](../../../../CMakeLists.txt) 原样复制过去，[`src/main.c`](../../../../src/main.c) 的改动只有一处，咱们把 `__asm volatile ("udf #1");` 插在 `uart_init()` 以前，其余的地方咱们一概没动。仓库本来的 `main.c` 咱们抄在下面（第 1 到 10 行），变体与它的差别就是插进去的一行：

```c
#include "uart.h"

/* 这一版固件只证明一件事:复位向量、启动代码、UART 三条链都活着。 */
int main(void) {
    uart_init();
    uart_puts("bootflint v0 · hello from QEMU mps2-an385\n");
    while (1) {
    }
    return 0;
}
```

`udf #1` 咱们解释一下，它是汇编器保留的永久未定义指令，执行到它的后果必然是异常。UsageFault 咱们也交代一句，它管用法类的错误，它的处理函数没使能时，升级的去处就是 HardFault，SHCSR 的读数是 0，变体 B 里咱们会读到它。`udf` 排的位置在 `uart_init()` 以前，串口的输出一行都还没轮到，篇名里的场景就是这么造出来的。

QEMU 的跑法咱们与仓库的 run 目标保持一致，多加的只有 `-d int`，它的用途是把每次异常都记进日志。裸跑的输出咱们抄在下面（`head -30` 的头部，QEMU 的原文）：

```text
Loaded reset SP 0x0 PC 0x0 from vector table
Loaded reset SP 0x20010000 PC 0x9 from vector table
Taking exception 1 [Undefined Instruction] on CPU 0
...taking pending nonsecure exception 3
...loading from element 3 of non-secure vector table at 0xc
...loaded new PC 0x42914a0b
Taking exception 3 [Prefetch Abort] on CPU 0
...at fault address 0x42914a0a
...with CFSR.IACCVIOL
qemu: fatal: Lockup: can't escalate 3 to HardFault (current priority -1)

R00=000000c8 R01=20000000 R02=20000000 R03=00000000
R04=00000000 R05=00000000 R06=00000000 R07=00000000
R08=00000000 R09=00000000 R10=00000000 R11=00000000
R12=00000000 R13=2000ffd8 R14=fffffff9 R15=42914a0a
XPSR=61000003 -ZC- T handler
FPSCR: 00000000
```

日志咱们从头捋，开头的 `Loaded reset SP 0x20010000 PC 0x9 from vector table` 是 QEMU 取向量表头两字的记录，`0x9` 是 `Reset_Handler` 的地址加上了 Thumb 位。`Taking exception 1 [Undefined Instruction]` 一行是 `udf` 的下场，QEMU 把它记成了未定义指令异常，跟着的 `taking pending nonsecure exception 3` 说明它升级成了 3 号异常 HardFault。再往下的 `loading from element 3 of non-secure vector table at 0xc` 取的是偏移 `0x0C`，那里就是上一节缺字的位置，`loaded new PC 0x42914a0b` 取回来的却是一个机器码字，最低位的 1 让它看着像合法的 Thumb 地址。

后面的三行咱们接着念，`Taking exception 3 [Prefetch Abort]` 里剥掉 Thumb 位以后的 `0x42914a0a` 落在了 4M Flash 的范围以外，取指失败了，`with CFSR.IACCVIOL` 记的就是它。`qemu: fatal: Lockup: can't escalate 3 to HardFault (current priority -1)` 说明 HardFault 的处理里又冒出了 HardFault，再没有更高的去处了，处理器进了 LOCKUP，QEMU 把它当成致命错误停机退出了。LOCKUP 咱们交代一句，它是连异常都走不下去的停住状态，日志末尾的 `R14=fffffff9` 是异常返回标记 EXC_RETURN，`R15=42914a0a` 是出错的取指地址，`XPSR=61000003` 低 9 位 IPSR 记的正是 3 号异常。

白话咱们收一句，故障一来 CPU 按表查第三号异常的去处，表里那个位置住的却是代码，CPU 把代码当地址一跳就出了界，跳进不属于它的内存里再出错，再往上没有更高的兜底了，处理器就地停进了 LOCKUP。

## 变体 B 补上 HardFault 向量，GDB 停进处理函数读 fault 状态寄存器

同一次故障咱们给它换一个收场，实验的场地挪到 `/tmp/vol0-48/faultB/` 的目录里，`src/startup.S` 的向量表补到四个字，文件末尾加一个死循环的 `HardFault_Handler`，`main` 的部分与变体 A 相同，补过的 `startup.S` 归变体所有，仓库的源码咱们没有动过。QEMU 这回咱们用 `-S -s` 起动，起在冻结的状态等 GDB 来连，`gdb` 的 batch 模式连到 `localhost:1234`，补出来的向量表与处理函数原文在下面：

```asm
.word _estack
.word Reset_Handler
.word 0                  /* NMI 向量:本实验不触发 */
.word HardFault_Handler  /* HardFault 向量:第 3 字,偏移 0x0C */

.thumb_func
HardFault_Handler:
    b .
```

补法咱们解释一下，第 3 字补上了 `HardFault_Handler` 的地址，向量表从两个字补成了四个字，`0x0C` 的位置从此有登记了。处理函数的身子只有一条 `b .`，它的任务就是停在原地死循环，咱们要的正是这个收场，CPU 有了可去的地方，故障也就不再升级了。fault 状态寄存器的统称咱们在这里定下，CFSR 加 HFSR 合起来咱们就叫 fault 状态寄存器，CFSR 记的是犯了什么事，HFSR 记的是它是不是升级出来的 HardFault。

GDB 的会话咱们抄在下面，会话里的行号按变体文件自己的数法，变体是 `/tmp` 下独立的一份文件，它与仓库版的行号不通用，GDB 显示的 15 行与 35 行都是变体文件里的位置，咱们不拿它们跟仓库版的行号互推，`nm` 的符号清单也在块里，`info registers` 的 r0 到 r12 十三行与 `primask`、`control`、`basepri`、`faultmask` 的四行咱们省掉了，省掉的读数咱们补在文字里，r0 的值是 `0xd0`，r1 与 r2 的值是 `0x20000000`，r3 到 r12 的读数全是 0，四个特殊寄存器的读数也全为 0：

```text
00000010 T Reset_Handler
0000003a t HardFault_Handler
00000050 T uart_init
00000060 T uart_puts
00000090 T main
000000d0 T _etext
000000d0 A _sidata
20000000 B _ebss
Reset_Handler () at /tmp/vol0-48/faultB/src/startup.S:15
15	    ldr r0, =_sidata
Breakpoint 1 at 0x90: file /tmp/vol0-48/faultB/src/main.c, line 5.

Breakpoint 1, main () at /tmp/vol0-48/faultB/src/main.c:5
5	    __asm volatile ("udf #1");
=== 停在 main 入口,fault 之前 ===
pc             0x90                0x90 <main>
lr             0x39                57
sp             0x20010000          0x20010000
xpsr           0x61000000          1627389952
0xe000ed28:	0x00000000
0xe000ed2c:	0x00000000
Breakpoint 2 at 0x3a: file /tmp/vol0-48/faultB/src/startup.S, line 35.

Breakpoint 2, HardFault_Handler () at /tmp/vol0-48/faultB/src/startup.S:35
35	    b .
=== 停进 HardFault_Handler,fault 之后 ===
sp             0x2000ffd8          0x2000ffd8
lr             0xfffffff9          -7
pc             0x3a                0x3a <HardFault_Handler>
xpsr           0x61000003          1627389955
msp            0x2000ffd8          536936408
psp            0x0                 0
0xe000ed28:	0x00010000
0xe000ed2c:	0x40000000
0xe000ed34:	0x00000000
0xe000ed38:	0x00000000
0xe000ed24:	0x00000000
0x0 <uart_putc>:	0x20010000	0x00000011	0x00000000	0x0000003b
[Inferior 1 (process 1) detached]
```

会话的骨架咱们分两截读，`break main` 停下的时刻是 fault 以前的现场，`pc` 停在 `0x90` 的 `main`，`lr` 的值是 `0x39`，也就是 `bl main` 压进来的返回地址，`sp` 还是入口时的满值 `0x20010000`，CFSR 与 HFSR 的读数都是 0。`break HardFault_Handler` 停下的就是 fault 以后的现场了，`pc` 换成了 `0x3a` 的处理函数，`lr` 换成了 `0xfffffff9`，它就是异常的返回标记，EXC_RETURN 是手册给的名字，位的含义本篇不展开，`msp` 的读数落在 `0x2000ffd8`，比 `0x20010000` 少了 `0x28`，压进主栈的现场是硬件干的，`psp` 的读数是 0，`xpsr` 的 `0x61000003` 低 9 位记的还是 3 号异常。

fault 状态寄存器读回来的数咱们一对，CFSR 的读数是 `0x00010000`（`0xE000ED28`），立起来的是第 16 位，手册里给它的名字是 IBUSERR，指令总线错误的意思，QEMU 记下的就是它。HFSR 的读数是 `0x40000000`（`0xE000ED2C`），第 30 位 FORCED 也立在了 1 上，FORCED 的意思是它由别的异常升级而来。MMFAR、BFAR、SHCSR 的读数都是 0，数据侧没有可记的出错地址，存储管理、总线、用法的三个 fault 处理都没使能，所以全并进了 HardFault。

GDB 的 `x/4wx 0x0` 把向量表的四字读了出来，读回的是 `0x20010000`、`0x00000011`、`0x00000000`、`0x0000003b`，四个值咱们一字一字对过，第 3 字是 `HardFault_Handler` 的地址 `0x3a` 加上 Thumb 位的结果，`nm` 的清单也对得上，`Reset_Handler` 的落点是 `0x10`，`HardFault_Handler` 的落点是 `0x3a`，`main` 的落点是 `0x90`。显示行里的 `0x0 <uart_putc>` 咱们要多说一句，它是 GDB 的就近符号标注，`nm` 的清单里 `uart_putc` 并不在 0 地址，认数以十六进制的值为准。

## U-Boot 的 debug_uart 赶在任何 C 初始化以前点亮串口

对照的对象咱们换成 U-Boot，咱们把提交锚在 `40bafcab3bea`，它给早期调试准备的出口叫 debug_uart。位置咱们报得直白些，`common/board_f.c` 的全文里搜 `debug_uart` 一处都没有，真正的调用点在 `arch/arm/lib/crt0.S` 第 116 到 118 行，它的上下文是第 106 到 114 行刚备好栈与全局数据指针 `gd`，第 125 行才轮到的是 `bl board_init_f`，原文三行咱们抄在下面：

```asm
#if defined(CONFIG_DEBUG_UART) && CONFIG_IS_ENABLED(SERIAL)
	bl	debug_uart_init
#endif
```

这三行的意思咱们展开讲，两道开关都开着的时候它才编进镜像，开关的名字是 `CONFIG_DEBUG_UART` 加 `CONFIG_IS_ENABLED(SERIAL)`。qemu 板的开关组在 `configs/qemu_arm_defconfig` 里，写在第 17 行的是 `CONFIG_DEBUG_UART=y`，第 61 行的是 `CONFIG_DEBUG_UART_PL011=y`。地址与移位的两项也在同一份文件里，`CONFIG_DEBUG_UART_BASE` 定的是 `0x9000000`（第 12 行），`CONFIG_DEBUG_UART_CLOCK` 给的是 `0`（第 13 行），`CONFIG_DEBUG_UART_SHIFT` 写的是 `2`（第 62 行）。

接口与宏的出处咱们报全，`include/debug_uart.h` 的头几行写着它的用途（第 12 到 23 行），排在第 136 到 200 行的是 `DEBUG_UART_FUNCS` 宏，`debug_uart_init` 的定义就由它在编译期生成（第 195 到 200 行），芯片侧的实现例是 `drivers/serial/serial_pl01x.c` 第 438 到 463 行，咱们把 `_debug_uart_init` 的 16 行抄在下面：

```c
static void _debug_uart_init(void)
{
#ifndef CONFIG_DEBUG_UART_SKIP_INIT
	struct pl01x_regs *regs = (struct pl01x_regs *)CONFIG_VAL(DEBUG_UART_BASE);
	enum pl01x_type type;

	if (IS_ENABLED(CONFIG_DEBUG_UART_PL011))
		type = TYPE_PL011;
	else
		type = TYPE_PL010;

	pl01x_generic_serial_init(regs, type);
	pl01x_generic_setbrg(regs, type,
			     CONFIG_DEBUG_UART_CLOCK, CONFIG_BAUDRATE);
#endif
}
```

这段实现的分工咱们讲清楚，配寄存器与波特率的活是 `_debug_uart_init` 的，`CONFIG_DEBUG_UART_SKIP_INIT` 开着的时候它跳过寄存器的配置，留下的是输出。发送侧的 `_debug_uart_putc`（第 455 到 461 行）咱们不贴了，它把 `pl01x_putc` 的 `-EAGAIN` 忙等重试到发出去。`CONFIG_DEBUG_UART` 关掉的时候，同一份头文件的第 202 到 218 行就把这些名字都展开成空操作了，调用点也跟着 `#if` 一起消失了。白话咱们给一句，debug_uart 是不走驱动模型、直接读写寄存器的串口，为的是驱动模型还没起来的时候咱们也能知道程序死在了哪里。

## U-Boot 的 hang() 一条声明、一个定义、三条进路

停住的另一个样子咱们在 `hang()` 里看，声明的位置在 `include/hang.h` 第 19 行，带着 `noreturn` 的属性，定义的身子在 `lib/hang.c` 第 23 到 35 行，咱们把原文抄在下面：

```c
void hang(void)
{
#if !defined(CONFIG_XPL_BUILD) || \
		(CONFIG_IS_ENABLED(LIBCOMMON_SUPPORT) && \
		 CONFIG_IS_ENABLED(SERIAL))
	puts("### ERROR ### Please RESET the board ###\n");
#endif
	bootstage_error(BOOTSTAGE_ID_NEED_RESET);
	if (IS_ENABLED(CONFIG_SANDBOX))
		os_exit(1);
	for (;;)
		;
}
```

函数的身子咱们分三段念，打不打得出由 `#if` 的条件定，条件是非 SPL 的构建（SPL 是 U-Boot 分两级的那套板子上被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot），或者 SPL 里开着串口的支持，打得出来的话串口里就有 `### ERROR ### Please RESET the board ###` 的一行。给 bootstage 记错误号的一行咱们也认一下，`BOOTSTAGE_ID_NEED_RESET` 是它记下的错误号。SANDBOX 的目标直接退出，其余的目标进 `for (;;)` 的死循环，停住以前至少把话说出去了。

三条进路咱们分头摆，头一条是 ARM 上的主路，`include/initcall.h` 第 15 到 22 行的 `INITCALL` 宏管着它，`common/board_f.c` 第 934 到 1000 行的初始化序列每一项都套着这个宏，原文咱们抄在下面：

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

宏的意思咱们直说，序列里任何初始化函数返回了非零，它打出失败者的名字，跟着的脚步就是 `hang()`。其余两条进路咱们也交代，`common/board_f.c` 第 1104 行还有一处直接的 `hang()`，它的条件在第 1100 到 1102 行，被排除在外的是 ARM 与 SANDBOX 与 EFI_APP 与 X86_64 与 ARC，对 ARM 的板子它不编译。第 1157 行的 `hang()` 归 x86 与 ARC 的 `board_init_f_r`，它的条件写在第 1108 行。`lib/panic.c` 第 21 到 33 行的 `panic_finish` 是第三条，`CONFIG_PANIC_HANG` 开着的时候它走 `hang()`，没开的时候走 `do_reset` 复位重来，qemu_arm_defconfig 里没写它的名字。

白话咱们把两边对起来看，U-Boot 的 `hang()` 停住以前至少把一行话打进了串口，bootflint 的现状是故障以后连一行都没有，咱们看到的正好是一对反例。

## 走不通的时候

头一个走不通的场景咱们已经当场跑过了，`main` 的头一条指令是 `udf #1`（变体 A），UsageFault 的处理没使能，异常就升级成了 HardFault，向量表偏偏没有第 3 字，CPU 按 3 号异常取向量表偏移 `0x0C` 的字，取到的是 `.text` 段的机器码字 `0x42914a0b`，剥掉 Thumb 位以后的 `0x42914a0a` 才是它跳去的地址，落在了 4M Flash 的范围以外，硬件记下的是 CFSR 的 IACCVIOL。结果咱们是亲眼看的，HardFault 的处理里再触发 HardFault，处理器就地进了 LOCKUP，QEMU 打出 `Lockup: can't escalate 3 to HardFault` 的一行以后停机退出了，串口的输出是零，[`scripts/qemu-smoke.sh`](../../../../scripts/qemu-smoke.sh) 的判定是 FAIL。

判定的口径咱们也交代，原版的镜像跑 `scripts/qemu-smoke.sh` 判的是 PASS，变体 A 判的是 FAIL，FAIL 附带的原话是 `FAIL: 没等到这一行: bootflint v0 · hello from QEMU mps2-an385`，它附带的 QEMU 输出与变体 A 一节日志末段的 LOCKUP 打印相同，咱们就不重复贴了。

U-Boot 侧的场景咱们只推得到纸面，触发它的是初始化序列里任何一个返回了非零的函数，拿 `serial_init` 的报错当例子就行。真走到了的话，`include/initcall.h` 第 17 到 20 行会打出失败函数的名字，跟着的脚步是 `lib/hang.c` 第 28 行的打印与第 33 到 34 行的死循环。串口该出现的是 `### ERROR ### Please RESET the board ###` 的一行，然后就停住不动了，这是按源码推定的写法，咱们手头的 U-Boot 是没运行过的浅克隆，本册不许咱们构建，运行也就谈不上了。

## 终点、交接与证据

终点的三处咱们报清楚，变体 B 的出口是 CPU 停进 `HardFault_Handler`，GDB 读到的是 CFSR 的 `0x00010000` 与 HFSR 的 `0x40000000`，变体 A 的出口是 QEMU 报 `Lockup: can't escalate 3 to HardFault` 以后停机退出，U-Boot 侧的终点是 `hang()` 末尾的死循环，它是只读源码得到的。

接到的东西咱们也数一数，上一篇核的符号地址变成了断点的底子，QEMU 的参数来自 `CMakeLists.txt` 第 47 到 51 行的 run 目标，判定交给的是 `scripts/qemu-smoke.sh`，它看的是串口里有没有问候语。

仓库的改动咱们报成零，源码的一行都没动，构建出来的三个目录都留在 `/tmp/vol0-48/` 里，原版的对照、变体 A 与变体 B 各占一个，不进仓库的版本库。留下的手段咱们归成四样，断点、寄存器的快照、fault 状态寄存器的读数、QEMU 的异常日志。下一篇接手的是 QEMU 与真正的开发板各能验证什么的边界问题，本篇的 LOCKUP 与读数都是 QEMU 侧的观察，真正的开发板上的行为归下一篇的射程。

证据的等级咱们分开写，bootflint 侧是在 QEMU 里观察到的，GDB 的读数也在其中，两条路的读数咱们还对过一次，变体 A 的 LOCKUP 打印里 `R14=fffffff9` 与 `XPSR=61000003`，跟变体 B 停进处理函数时的 `lr` 与 `xpsr` 一致，两条证据就互相撑住了。U-Boot 侧是只看了源码，构建与运行咱们都没有做，走不通一节里的 U-Boot 场景与 `hang()` 的打印都是推定的说法。手册语义没核到的几处咱们也交代，IBUSERR 与 FORCED 的位名是手册给的，地址与读数是咱们实测的，EXC_RETURN 的位定义出自手册，本篇只提了它的名字，`debug_uart.h` 的注释里还有可能早于栈可用就能用的一句话，qemu 板的调用时序是栈就绪以后才发生的，真实板上的情形源码核不到，咱们就不展开了。

没核到的事咱们也列在明面上，`CONFIG_BAUDRATE` 的 Kconfig 默认值咱们没核，`serial_pl01x.c` 第 451 行用到了它。gdbstub 读系统控制空间的做法咱们只交叉印证过一次，另外的验证咱们没有做。变体 A 日志的头一行 `Loaded reset SP 0x0 PC 0x0 from vector table` 出现在镜像装载以前，QEMU 启动序的细节咱们没深挖。LOCKUP 以后芯片的真实行为是什么样，CFSR 的位与手册对不对得上，咱们没条件观察，归的是下一篇的射程。

定位的路数到这里就齐了，咱们把读者往下一篇[QEMU、开发电脑上的 Flash 模型和实际开发板各能验证什么](49-qemu-vs-board.md)交接，它接手的是咱们这篇够不着的边界，QEMU 替咱们挡掉了什么，真正的开发板上会变成什么样，都是它的题目。
