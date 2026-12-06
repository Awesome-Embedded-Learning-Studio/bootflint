---
title: "49 · QEMU、开发电脑上的 Flash 模型和实际开发板各能验证什么"
description: "用本机 qemu-system-arm 11.1.3 的三条只读命令量出 QEMU 能给的证据，对照仓库的已验证口径，再落到 U-Boot sandbox 的文件后端 Flash 模型。"
chapter: 9
order: 49
platform: cortex-m
difficulty: intermediate
language: c
tags:
  - qemu
  - sandbox
  - verification
  - testing
---

# QEMU、开发电脑上的 Flash 模型和实际开发板各能验证什么

咱们从[第一行串口日志还没出来，怎样用 GDB 和异常状态定位](48-debug-before-first-log.md)的收尾接过来，上一篇把故障定位的路数走到了 LOCKUP，结尾留下的正是一句边界问题，QEMU 给出的证据到底作数到哪一步。本篇要做的就是把边界说清，bootflint 是咱们自己在写的启动程序，它的镜像至今只在 QEMU 里跑过，所以咱们要数清 QEMU 替咱们挡掉了什么。

本篇假设咱们已经会 C 的基本语法，读过旅程第一章或者写过等价的 Cortex-M 最小固件，手边有一台装好 `qemu-system-arm` 的开发电脑就够了，因为量板子清单、内存树与器件清单的几条是只读命令，起固件做的观察也不改仓库里的任何文件。

咱们把素材分三路来说。QEMU 侧是本机 `qemu-system-arm` 11.1.3 的实测输出，实测做的日子是 2026-12-01，bootflint 侧是本仓的工作副本。U-Boot 的 sandbox 部分咱们只看了源码，提交咱们锚定在 `40bafcab3bea`，构建与运行咱们都没有做。行号的基准咱们也交代一句，bootflint 侧对着 2026-12-01 的工作副本，U-Boot 侧对着的就是上面那个提交。引用第三方源码的时候咱们只报项目与提交号，路径与行号咱们也一并写上，链接咱们一概不放，bootflint 自己的文件不算第三方，它是本仓里的，相对链接照实保留了下来。

## 一条只读命令列出 QEMU 能模拟的全部板子

咱们用 `qemu-system-arm -machine help` 拿板子清单，命令本身是只读的，板子咱们一个都不起。本机报出来的版本是 11.1.3，全表的机器名一共 95 行，输出的头三行与 MPS 系的九行咱们抄在下面：

```text
Supported machines are:
anacapa-bmc          Facebook Anacapa BMC (Cortex-A7)
ast1030-evb          Aspeed AST1030 MiniBMC (Cortex-M4)
mps2-an385           ARM MPS2 with AN385 FPGA image for Cortex-M3
mps2-an386           ARM MPS2 with AN386 FPGA image for Cortex-M4
mps2-an500           ARM MPS2 with AN500 FPGA image for Cortex-M7
mps2-an505           ARM MPS2 with AN505 FPGA image for Cortex-M33
mps2-an511           ARM MPS2 with AN511 DesignStart FPGA image for Cortex-M3
mps2-an521           ARM MPS2 with AN521 FPGA image for dual Cortex-M33
mps3-an524           ARM MPS3 with AN524 FPGA image for dual Cortex-M33
mps3-an536           ARM MPS3 with AN536 FPGA image for Cortex-R52
mps3-an547           ARM MPS3 with AN547 FPGA image for Cortex-M55
```

清单里的一行是一块板子，行首的名字给 `-M` 参数用，后半句说明板子配的是哪颗内核，咱们把两边对着读。bootflint 用的 `mps2-an385` 就在列表里，它配的是 Cortex-M3，同一个名字也写在 [`CMakeLists.txt`](../../../../CMakeLists.txt) 的第 48 行与 [`scripts/qemu-smoke.sh`](../../../../scripts/qemu-smoke.sh) 的第 17 行，咱们核对过，仓库跑仿真用的板子与清单对得上。

总数咱们要带版本号一起说，95 块的数字只对 11.1.3 成立，换个版本数字就变了，本册用到的板子倒是都在 MPS 系里，mps2 系占了六块，mps3 系占了三块。

## 内存树把代码区标成 ram，链接脚本里的 FLASH 只是名字

板子有了，一块板上的哪些地址放着什么，咱们往内存树里看，内存树就是 QEMU 监视器里把板子认识的地址区间一条一条列出来的命令，监视器咱们也交代一句，它是 QEMU 自带的命令行界面。取树的命令咱们抄在下面。咱们用 `-S` 把 CPU 冻结住，固件偏偏一条指令都没跑，串口咱们丢弃，监视器走的是标准输入输出：

```bash
printf 'info mtree\nquit\n' | qemu-system-arm -M mps2-an385 -cpu cortex-m3 \
    -nographic -S -serial null -monitor stdio
```

咱们摘了 `address-space: cpu-memory-0` 段的九行输出，监视器的回显里夹着控制字符，咱们把控制字符清掉了，地址与器件名倒是不受影响。摘出来的九行咱们抄在下面：

```text
  0000000000000000-00000000003fffff (prio 0, ram): mps.ssram1
  0000000000400000-00000000007fffff (prio 0, ram): alias mps.ssram1_m @mps.ssram1 0000000000000000-00000000003fffff
  0000000000400000-00000000007fffff (prio -1000, i/o): zbtsmram mirror
  0000000000800000-0000000000ffffff (prio -1000, i/o): RESERVED 1
  0000000020000000-00000000203fffff (prio 0, ram): mps.ssram23
  0000000021000000-0000000021ffffff (prio -1000, i/o): PSRAM
  0000000040004000-0000000040004fff (prio 0, i/o): uart
  0000000040010000-000000004001ffff (prio -1000, i/o): CMSDK AHB peripheral region @0x40010000
  0000000041000000-00000000411fffff (prio -1000, i/o): VGA
```

树里的一行报起止地址，类型与名字咱们跟着往下读。bootflint 的代码区落在 `mps.ssram1`，树里标的类型是 `ram`，数据区落到的 `mps.ssram23` 同样标着 `ram`，咱们对过以后看清了，QEMU 眼里代码区与数据区其实是同一种 SRAM。所以链接脚本里的 `FLASH` 只是为了跟真正的开发板的布局对齐而写的名字，仓库的旅程教程 journey 在 `02-memory-map.md` 的第 33 行也声明过这一点，在 QEMU 侧它是普通的内存。

别名咱们也交代一句，同一块内存从 `0x400000` 起还有第二个地址，树里的 `alias` 行写的就是它，相邻一行的 `zbtsmram mirror` 占位器件排位更低，实际的访问就落到 RAM 的镜像上。

链接脚本咱们也抄一段（[`src/linker.ld`](../../../../src/linker.ld) 第 11 到 15 行），代码区与数据区就是在这里起名的：

```ld
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
```

咱们对着 `FLASH` 这个名字再看一眼，往这个名字底下写东西是不需要擦的，因为 QEMU 侧没有擦写的过程，Flash 的行为 QEMU 验证不了，直接的因果就是从这里来的。

## QEMU 给没实现的外设放了占位器件，一数有十六处

咱们用监视器的 `info qtree` 取器件清单，命令与取内存树的命令相同。输出里 `dev: unimplemented-device` 的条目在 `mps2-an385` 上计十六处，咱们挑 `VGA` 的一条抄在下面：

```text
  dev: unimplemented-device, id ""
    size = 2097152 (0x200000)
    name = "VGA"
    mmio 0000000041000000/0000000000200000
```

占位器件咱们交代一句，QEMU 对没实现的外设不放空白，放的是叫 `unimplemented-device` 的空壳，空壳把地址占住了，访问是会被日志记下来的，读回来的值，下一节的变体实测到的是 0，其余的占位是不是都这样，咱们没有核过，怎么触发咱们下一节就做。

十六处的名字与地址咱们核对过，占位器件与内存树里 `prio -1000, i/o` 的区间一一对应，是同一件事的两种视图。名单里有四个同名的 `cmsdk-ahb-gpio`，有占了 0x200000 的 `VGA`，也有 `PSRAM` 与 `i2s` 这样的名字。bootflint 的原版一个都没碰，咱们马上用日志验一遍。

## 变体读一次占位区，日志一行，读回的值是零

触发的办法咱们自己造了一个变体，它不是仓库的源码，基底是 [`src/main.c`](../../../../src/main.c) 的第 1 到 10 行，问候行打完了就进死循环，上一篇里咱们贴过同一段原文，变体做的只是在它中间插进一段探针。

变体的改动咱们说清楚，问候行打完了，然后探针把 `0x41000000` 当普通外设地址去读，读到的值交给一个八位十六进制的打印函数，函数的名字叫 `puthex`，它只管把一个数打成十六进制的字符，其余的部分与原版一致。运行命令跟仓库的 run 目标相同，多加的只有 `-d unimp`，它的用途是把未实现器件的访问记进日志。变体的源码咱们抄在下面（第 4 到 20 行里的 12 行，`puthex` 的定义不在其中）：

```c
int main(void) {
    uart_init();
    uart_puts("bootflint v0 · hello from QEMU mps2-an385\n");
    volatile unsigned int* probe = (volatile unsigned int*)0x41000000u;
    unsigned int v = *probe;
    uart_puts("read 0x41000000 = 0x");
    puthex(v);
    uart_puts("\n");
    while (1) {
    }
    return 0;
}
```

QEMU 的 `VGA` 占位器件接住了这次读，串口的输出与日志咱们一起抄在下面（日志行里 `read` 的后面有两个空格，咱们照原文抄）：

```text
VGA: unimplemented device read  (size 4, offset 0x000000)
read 0x41000000 = 0x00000000
```

两半咱们放在一起看才完整，原版的固件只访问 UART 与 SRAM，UART 的基地址 `0x40004000`（`src/uart.c` 第 13 行）在内存树里是实现了的 `uart`，所以原版跑 `-d unimp` 的时候日志是零条，咱们连跑两次核对过。可见的输出里只有问候行与一行收尾，收尾说的是 QEMU 被 `timeout` 的信号收掉了，说明这一回跑的原版走的是仓库脚本，`timeout` 这个到点收掉 QEMU 的命令，咱们在下一节还会见到。日志是一条都没有的，说明的只是没有碰，说明不了外设都实现了，占位器件接到了访问也不拦也不崩，固件如果把这一片占位器件管的地址当真外设来配置，拿到的回应永远是全零，别处的占位没核。

## 仓库说已验证的时候，指的是哪一行

验证的口径咱们回到仓库里找，[`scripts/qemu-smoke.sh`](../../../../scripts/qemu-smoke.sh) 的注释把自己的判定写得很直白，咱们把相关的几行抄在下面（第 6 到 7 行）：

```bash
# 固件打完招呼就停在死循环里,QEMU 不会自己退出,所以这里用 timeout 到点收掉它。
# 判定只看输出里有没有那一行,不看 QEMU 的退出码。
```

判定的对象咱们也对了一遍（第 11 行），就是 `expected` 变量里的问候字符串，起板子的命令包在 `timeout` 里给了十秒，到点了就收掉 QEMU，串口的输出是重定向进日志文件的（第 17 到 18 行）。真正的判定语句咱们抄在下面（第 21 到 22 行）：

```bash
if grep -a -q -F "$expected" "$log"; then
    printf 'PASS: %s\n' "$expected"
```

冒烟自检咱们照 journey 的口径叫，它只查最基本的一件事通不通。跑起来的流程是起板子，然后等的是问候行出现，出现了就对一下字符串，`timeout` 给的是十秒，到点了就把 QEMU 收掉。判定只看问候行在串口里出现了没有，QEMU 的退出码不进判定。

run 与 check 两个目标咱们也读了（[`CMakeLists.txt`](../../../../CMakeLists.txt) 第 47 到 51 行与第 55 到 58 行），run 目标是手工跑的，它的命令咱们抄在下面，check 目标是把镜像交给冒烟脚本的，条目咱们在第 55 到 58 行找到：

```cmake
add_custom_target(run
  COMMAND qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic
           -kernel $<TARGET_FILE:bootflint.elf>
  DEPENDS bootflint.elf
)
```

对验证过的范围，仓库的旅程教程 journey 交代得很明白，咱们把三处原话引在下面，出处跟着各自的行号走。头一处写在 journey 的 `01-reset-and-uart/01-why.md` 第 86 行，声明的是本章只写 QEMU：

> 笔者在本章里只写 QEMU 里的事。真正的开发板（Blue Pill，芯片是 STM32F103）上什么都没有验证过，咱们在这一章里看到的每一个结果，都只是在 QEMU 里跑出来的。

第二处咱们引的是 `04-uart.md` 的第 112 行，讲的是忙等在真正的开发板上的预期：

> 咱们要是换到真正的开发板上，波特率要是慢了，忙等循环就会真的转起来，因为每个字节是按波特率一位一位发出去的，而发送缓冲没有那么快空出来。这一点笔者没有在真正的开发板上验证过，所以教程里笔者只写 QEMU 里的事。波特率分频本章笔者就不展开了。

第三处咱们引的是 `03-vectors-and-startup.md` 的第 239 行，说的是 RAM 初值与搬运：

> 上面这些全是笔者在 QEMU 里测出来的，而在真正的开发板上电时 RAM 区里是什么，笔者没有验证过，所以咱们不能指望它是 0。这也正是清零循环必须留着的原因，哪怕它在 QEMU 里看起来是可有可无的。搬运循环也是同样的道理，因为在真正的开发板上代码区和 RAM 区真的是两块内存，而那里的搬运笔者没有测过。

三处原话的共同点咱们归纳一下，超出复位链正向说法的每一句，journey 都明写了没有在真正的开发板上验证过。正向的说法倒是有一处，`05-run.md` 的第 314 行写的是一条咱们亲手验证过的复位链，复位的时候硬件从地址 0 取栈指针，然后从地址 4 取复位向量，启动代码的职责是把全局变量准备好，`main` 经 UART 把问候行送了出来，验证的边界到复位链为止。

忙等在仿真里的样子也有一条注释作证，[`src/uart.c`](../../../../src/uart.c) 的第 28 到 32 行上面挂着它自己的说明，咱们抄在下面：

```c
    while (UART_STATE & UART_STATE_TXF) {
        /* 等发送缓冲空出来。QEMU 的模型写完 DATA 当场就把字节取走,
         * 所以这个循环在仿真里一次也不转 */
    }
    UART_DATA = (uint8_t)c;
```

注释说的事咱们转述一下，QEMU 的模型在写完 DATA 以后当场取走字节，所以忙等在仿真里一次也不转，真正的开发板上字节是按波特率发的，忙等预期就会真的转起来，不过板上咱们没有条件观察，所以咱们写成预期会转而不是会转。QEMU 模型本身的实现咱们也没有核过，因为 QEMU 的源码不在手头，注释是 bootflint 一侧的声明，咱们照实注明。

## sandbox 把 U-Boot 编成开发电脑上的一个进程

开发电脑上的模型咱们到 U-Boot 的 sandbox 里找，sandbox 咱们交代一句，它是 U-Boot 的一种板型，把 U-Boot 编成开发电脑上的普通进程。咱们读的是提交 `40bafcab3bea` 的 `arch/sandbox/` 与 Flash 驱动，构建咱们没有做，运行咱们也没有做，能说到哪一步咱们就说到哪一步。

它的入口咱们从 `arch/sandbox/cpu/os.c` 的第 1194 行找起，就是一个普通 C 程序的 `main`，设计文档 `doc/arch/sandbox/sandbox.rst` 的第 11 到 18 行把定位说明白了，咱们把原文抄在下面：

```rst
The 'sandbox' architecture is designed to allow U-Boot to run under Linux on
almost any hardware. To achieve this it builds U-Boot (so far as possible)
as a normal C application with a main() and normal C libraries.

All of U-Boot's architecture-specific code therefore cannot be built as part
of the sandbox U-Boot. The purpose of running U-Boot under Linux is to test
all the generic code, not specific to any one architecture. The idea is to
create unit tests which we can run to test this upper level code.
```

文档的意思咱们转述一下，sandbox 能验证的是与具体体系结构无关的通用代码，机器架构专属的代码根本编不进去，所以单元测试瞄准的是上层逻辑。

入口的原文咱们抄在下面（第 1194 到 1197 行）：

```c
int main(int argc, char *argv[])
{
	return sandbox_main(argc, argv);
}
```

`main` 把参数原样交给了 `sandbox_main`，RAM 的大小咱们在 `arch/sandbox/cpu/start.c` 的第 449 行找到来处，写的正是 `gd->ram_size = state->ram_size`，串口是软件仿真出来的，网络与 SPI Flash 也都是软件仿真出来的。

起不了内核这件事文档也划了界，`sandbox.rst` 的第 180 到 186 行写着 sandbox 没有机器架构，`bootm` 是照常走流程的，走完了就退出，真的跑起来的内核是没有的，咱们把原文抄在下面：

```rst
Since there is no machine architecture, sandbox U-Boot cannot actually boot
a kernel, but it does support the bootm command. Filesystems, memory
commands, hashing, FIT images, verified boot and many other features are
supported.

When 'bootm' runs a kernel, sandbox will exit, as U-Boot does on a real
machine. Of course in this case, no kernel is run.
```

Flash 的模型咱们落到 `drivers/mtd/spi/sandbox.c` 上，字段的声明里有一个描述仿真 Flash 的 `data`，跟着的是供数据用的 `fd`，`fd` 的注释写着它是从磁盘上的一个文件供数据的（第 92 到 95 行）。探测的代码咱们抄在下面（第 170 到 179 行），`os_open` 打开的是开发电脑上的一个文件，文件名配不上的时候报出来的是 `unable to open file`：

```c
	if (sandbox_sf_0xff[0] == 0x00)
		memset(sandbox_sf_0xff, 0xff, sizeof(sandbox_sf_0xff));

	sbsf->fd = os_open(pdata->filename, 02);
	if (sbsf->fd == -1) {
		printf("%s: unable to open file '%s'\n", __func__,
		       pdata->filename);
		ret = -EIO;
		goto error;
	}
```

Flash 的内容要跨运行保留的话，靠的是状态文件，`sandbox.rst` 的第 164 到 170 行写明了用法，`-s` 指定的是状态文件，`-r` 在启动的时候读，`-w` 在退出的时候写，不写就把这次的改动丢掉。文档的第 201 到 216 行列了仿真的设备清单，清单里咱们能找到 `SPI flash` 与 `SPI`，所以开发电脑上的 Flash 模型指的就是 sandbox 的文件后端，QEMU 的 mps2 板上连 Flash 都没有，落点自然是轮不到它的。

## 走不通的时候

头一个走不通的场景咱们分成两半说，头一半是 Flash 的语义，固件要是按真正的开发板的方式对待代码区，往 `FLASH` 写了以后等擦写完成的状态位，QEMU 侧就会落了空，因为内存树里 `mps.ssram1` 标的类型是 `ram`，写入是即时生效的，能等的状态位根本没有。另一半是忙等的时序，收束与前面注释小节念过的一致，仿真里一次也不转的判断不变，真正的开发板上预期会转而咱们没有条件观察。QEMU 里判了 `PASS` 的镜像搬进真正的开发板，两处都是可能对不上的。

sandbox 的场景咱们只能推到纸面，按 `sandbox_defconfig` 构建出的进程里跑 `bootm`，文档第 185 到 186 行写的是 sandbox 会退出，原话咱们引成 `Of course in this case, no kernel is run`，命令行上看不到失败的迹象，也没有可以验证的内核交接。咱们的 U-Boot 工作副本是浅克隆，浅克隆咱们交代一句，它只有最新的快照而没有完整历史，本册不许咱们构建第三方项目，所以 sandbox 的说法全部是源码与文档层面的推定。

## 终点、交接与证据

终点咱们报成五条，板子清单的终点是 MPS 系的九块，内存树的终点是代码区标着 `ram`，未实现外设的终点是原版零条与变体一行的对照，已验证口径的终点是串口里的问候行，sandbox 的终点是文档里的英文原话。

接过来的东西咱们也数一数，上一篇的 LOCKUP 日志与 fault 寄存器读数都是 QEMU 侧的观察，它的结尾明说了真正的开发板上的 fault 行为归本篇的射程，咱们补上的正是 QEMU 证据的清单，里头有板子的列表与内存树，`-d unimp` 的日志，还有冒烟的问候行。

仓库的改动咱们报成零，源码咱们一行都没动，两个构建目录是留在 `/tmp/v49/` 里的，一个是原版的一个是变体的，都在仓库的外面，`/tmp` 里的东西不进仓库，清理以后就没了，本篇记下的是当时的输出。

证据的等级咱们分开写。QEMU 与 bootflint 部分是在 QEMU 里观察到的，观察做的日子是 2026-12-01，工具是 11.1.3 的 `qemu-system-arm`。监视器的输出清过回显里的控制字符，地址与器件名还有日志行都不受影响。sandbox 部分是只看了源码，构建与运行咱们都没有做过。

没核到的事咱们摆在明面上，占位器件读回 0 是咱们观察到的，写的处理与别处占位的行为咱们没有核，因为 QEMU 本体的源码不在手头，所以正文只写了观察到的一处。QEMU 给真正的开发板上 UART 配的时钟是 25 MHz（`info qtree` 里的 `pclk-frq`），真板的时钟咱们也没有观察过，这样的细节就点到为止了。真正的开发板咱们全程没有正面观察，fault 行为 48 篇的结尾划进了本篇的射程，咱们也没有正面观察过它，篇名里的第三项只有 journey 里没验证过的原话撑着，这是咱们如实写下的现状。

验证手段的分界到这里就齐了，QEMU 验证的是代码在目标指令集上按预期跑，验证不了外设的时序，Flash 的行为与真正的开发板的时钟也验证不了，sandbox 验证的是 U-Boot 的通用逻辑，机器与内核的交接验证不了。剩下的缺口怎么变成用例，咱们把读者往[怎样用设备缺失、坏镜像和更新中断做回归用例](50-regression-cases.md)交接，用例的题目归它。
