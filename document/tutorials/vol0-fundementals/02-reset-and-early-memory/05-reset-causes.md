---
title: "05 · 上电、软件复位与看门狗复位：哪些状态需要重新查"
description: "从 U-Boot 在 i.MX93 上问一次复位原因读起，看 uclass 怎样转发、psci-sysreset 由谁绑定、imx9 读 SRC 寄存器写出原因字符串，再对照 bootflint 的启动代码为什么一条都没查。"
chapter: 2
order: 5
platform: u-boot
difficulty: beginner
language: c
tags:
  - reset-cause
  - sysreset
  - imx9
  - u-boot
---

# 上电、软件复位与看门狗复位：哪些状态需要重新查

本篇假设咱们会 C 的基本语法、用过命令行，也读过了前面几篇划段和定配置的文章。手边要有 U-Boot 的工作副本，它停住的提交是 `40bafcab3bea`，而本篇引到的行号都对着同一个提交。上一篇[读前怎么选定源码版本、目标机器和构建配置](../01-boot-map/04-picking-source-version-and-config.md)把提交、板子和配置这三样定了下来，咱们接着拿它们去走一条具体的路径，板子是 i.MX93 的评估板，配置用的是 `configs/imx93_11x11_evk_defconfig`。

本篇读的路径在 U-Boot 的 i.MX93 板子上，笔者把起点定在 `board_init_f` 的初始化序列里问一次复位原因的函数上，终点停在它打到串口上的那段文字。整条路只读了一次寄存器，只拼了一次字符串，源码里咱们找不到按原因分到不同启动路径的地方，所以读到这行文字的人还得自己去解释它。

## 起点：能打字的串口，和一个报告原因的 sysreset 设备

咱们走到 `print_resetinfo()` 以前，硬件已经把复位原因写进了芯片里的一个寄存器，而软件这边有两件东西要就位。一件是能往外打字的串口，另一件是驱动模型里报告复位原因的 sysreset 设备，少了一样，函数就什么也打印不出来了。

串口是 `board_init_f` 自己带起来的，笔者在第 976 到 982 行数到七个初始化调用，`env_init`、`init_baud_rate` 和 `serial_init` 占的是头三行，`console_init_f`、`display_options`、`display_text_info` 和 `checkcpu` 占的是后面四行。`console_init_f` 跑完的时候，`printf` 才有了写串口的地方，这一段接着要用的行号都落在 `common/board_f.c` 里，对着的是 U-Boot 提交 `40bafcab3bea`。

咱们再看驱动模型这边，`UCLASS_SYSRESET` 是所有能复位系统的驱动的集合，收集到的设备都挂在它底下，而 imx93 上挂的设备名叫 `psci-sysreset`。它的绑定不走 compatible 匹配，是 PSCI 驱动在绑定自己的时候顺手造出来的，而 PSCI 是 ARM 定的一套固件调用接口，咱们讲到绑定的时候再看那段代码。

存复位原因的寄存器在 SRC 模块里，SRC 是 i.MX 芯片里的系统复位控制器，模块基址写在 `arch/arm/include/asm/arch-imx9/imx-regs.h` 的第 42 到 43 行，其中 `SRC_IPS_BASE_ADDR` 的值是 `0x44460000`，而 `SRC_GLOBAL_RBASE` 是在基址上加 0 得到的。至于硬件在复位那一刻置位了哪一位，源码里是看不到的，咱们只能从驱动读回来的值往回推。

## `print_resetinfo` 挂在 `board_init_f` 的初始化序列里

初始化序列是启动早期按固定顺序跑的一串函数，`INITCALL` 把 `print_resetinfo` 排进了启动清单，挂载点的位置是 `common/board_f.c` 第 983 到 985 行，外面包着的是 `#if CONFIG_IS_ENABLED(SYSRESET_PRINT_RESETINFO)`，配置不打开的话这三行根本不进镜像。笔者在函数本身上数到第 125 到 155 行，又把它分成了两块来看，第 125 到 143 行走的是遍历设备的那一半。

```c
#ifdef CONFIG_SYSRESET_PRINT_RESETINFO
static int print_resetinfo(void)
{
	struct udevice *dev;
	char status[256];
	bool status_printed = false;
	int ret;

	/*
	 * Not all boards have sysreset drivers available during early
	 * boot, so don't fail if one can't be found.
	 */
	for (ret = uclass_first_device_check(UCLASS_SYSRESET, &dev); dev;
	     ret = uclass_next_device_check(&dev)) {
		if (ret) {
			debug("%s: %s sysreset device (error: %d)\n",
			      __func__, dev->name, ret);
			continue;
		}
```

笔者在这一半里看到的是一个 `for` 循环，循环的起手是 `uclass_first_device_check`，`uclass_next_device_check` 把 `UCLASS_SYSRESET` 下的设备一个个交出来。设备探测出错的时候 `ret` 非零，循环体里用 `debug()` 记了一条错误，`continue` 把出错的设备跳了过去。探测成功的设备会走到第 145 行的 `sysreset_get_status`，只有返回值是 0 的时候才算拿到了文字。

```c
		if (!sysreset_get_status(dev, status, sizeof(status))) {
			printf("%s%s", status_printed ? " " : "", status);
			status_printed = true;
		}
	}
	if (status_printed)
		printf("\n");

	return 0;
}
#endif
```

打印的这一段占了第 145 到 155 行，笔者看到 `status` 是长度 256 的栈上数组，`sysreset_get_status` 返回 0 就把里面的文字用 `printf` 打出去，设备不止一个的时候中间补上一个空格，等循环跑完了，`status_printed` 为真的话才补一个换行。函数最后返回的是 0，问不到原因的时候它也照常返回。

## uclass 那一层只做转发，驱动没填 `get_status` 就返回 `-ENOSYS`

`print_resetinfo` 调的是 uclass 提供的 `sysreset_get_status`，笔者读到的这一段在 `drivers/sysreset/sysreset-uclass.c` 第 35 到 43 行。让它生效的配置是 `configs/imx93_11x11_evk_defconfig` 第 131 行的 `CONFIG_SYSRESET=y`。

```c
int sysreset_get_status(struct udevice *dev, char *buf, int size)
{
	struct sysreset_ops *ops = sysreset_get_ops(dev);

	if (!ops->get_status)
		return -ENOSYS;

	return ops->get_status(dev, buf, size);
}
```

函数从设备里取出的操作表是 `sysreset_ops`，笔者接着看的是 `get_status` 指针填没填。空指针的时候它返回 `-ENOSYS`，填了就把调用转给驱动，而返回值被原样带了回来。返回值为 0 的时候，`buf` 里才有一段能打印的文字，返回负数的时候说明没拿到。

`include/sysreset.h` 第 15 到 26 行定义了一份 `enum sysreset_t`，其中四个值的名字是 `SYSRESET_WARM`、`SYSRESET_COLD`、`SYSRESET_POWER` 和 `SYSRESET_POWER_OFF`，它们说的是要请求哪一种复位，而不是上一次是哪一种。咱们别把它跟 `get_status` 混起来，`get_status` 交出来的只是一段文字，枚举里的值它不交。

同属 `UCLASS_SYSRESET` 的驱动不一定会填 `get_status`，`drivers/sysreset/sysreset_syscon.c` 第 38 到 40 行的操作表里只填了 `.request`，而报告上次原因的位置还空着。咱们拿 `sysreset_syscon.c` 跟 imx9 的覆盖实现比一比就明白了，覆盖实现说的是 `arch/arm/mach-imx/imx9/soc.c` 第 997 行顶掉 `__weak` 默认实现的代码。

## `psci-sysreset` 由 PSCI 驱动替它绑定，自己留的默认实现只返回 `-EOPNOTSUPP`

`psci-sysreset` 驱动的表里没有 `of_match`，所以设备树里的 `psci` 节点不能靠 compatible 字符串自动跟它配上，compatible 是设备树节点上用来跟驱动对号的一个字符串。笔者核到造出设备的动作发生在 PSCI 驱动里，代码的位置是 `drivers/firmware/psci.c` 第 179 到 189 行，让它生效的配置是 `CONFIG_ARM_PSCI_FW`。

```c
	/* No SYSTEM_RESET support for PSCI 0.1 */
	if (device_is_compatible(dev, "arm,psci-0.2") ||
	    device_is_compatible(dev, "arm,psci-1.0")) {
		int ret;

		/* bind psci-sysreset optionally */
		ret = device_bind_driver(dev, "psci-sysreset", "psci-sysreset",
					 NULL);
		if (ret)
			pr_debug("PSCI System Reset was not bound.\n");
	}
```

PSCI 驱动绑定自己的时候会看节点的 compatible，compatible 是 `arm,psci-0.2` 或 `arm,psci-1.0` 之一的时候，它就用 `device_bind_driver` 造了一个名叫 `psci-sysreset` 的子设备。绑定失败的情况只打了一条 `pr_debug`，笔者核到启动并没有因此停下来。imx93 的设备树节点写的是 `arm,psci-1.0`，条件因此成立了，节点的位置在 `dts/upstream/src/arm64/freescale/imx91_93_common.dtsi` 第 75 到 78 行。

链上有一环笔者没核到。`CONFIG_SYSRESET_PSCI` 依赖的是 `ARM_PSCI_FW`，而 `ARM_PSCI_FW` 在 `arch/arm/Kconfig` 第 467 到 470 行由 `ARM_SMCCC` 选中，imx93 的 defconfig 里偏偏没有 `ARM_SMCCC` 这一行。浅克隆的副本只拉了最近的历史，所以不能构建，笔者没法用 `make imx93_11x11_evk_defconfig` 去验展开结果，读者要自己核这一环。

咱们再看 `psci-sysreset` 自己的操作表，它的内容笔者读的是 `drivers/sysreset/sysreset_psci.c` 第 33 到 43 行，`.get_status` 填的值是 `psci_sysreset_get_status`，而 `__weak` 默认实现本身在第 11 到 14 行带着 `__weak` 标记。

```c
__weak int psci_sysreset_get_status(struct udevice *dev, char *buf, int size)
{
	return -EOPNOTSUPP;
}
```

笔者读到的带 `__weak` 的函数只做一件事，它返回的是 `-EOPNOTSUPP`。`__weak` 是工具链的约定，同名的地方只要有人写了不带标记的一份，链接时采用的就是它，而 `arch/arm/mach-imx/imx9/soc.c` 第 997 行有一份不带标记的同名定义，它编进镜像的时候就顶掉默认实现，只有这个定义没编进来的时候，问到的答案才是这个负数。

## imx9 的覆盖实现读 SRC 的寄存器，从最高位往低位找

真正读到复位原因的是 imx9 的覆盖实现，它把默认实现顶掉了。它的位置是 `arch/arm/mach-imx/imx9/soc.c` 第 997 到 1037 行，笔者把它分成两块，前一块装的是原因名字表，后一块是读寄存器和拼字符串的动作。

```c
int psci_sysreset_get_status(struct udevice *dev, char *buf, int size)
{
	static const char *reset_cause[] = {
		"POR ",
		"JTAG ",
		"IPP USER ",
		"WDOG1 ",
		"WDOG2 ",
		"WDOG3 ",
		"WDOG4 ",
		"WDOG5 ",
		"TEMPSENSE ",
		"CSU ",
		"JTAG_SW ",
		"M33_REQ ",
		"M33_LOCKUP ",
		"UNK ",
		"UNK ",
		"UNK "
	};
```

笔者把表里的名字按比特从低到高排了一遍，比特 0 装的是 `POR`（上电复位），比特 1 装的是 `JTAG`，比特 2 装的是 `IPP USER`。比特 3 到 7 的五格是五路看门狗的 `WDOG1` 到 `WDOG5`，比特 8 装的是 `TEMPSENSE`，比特 9 到 12 的四格里是 `CSU`、`JTAG_SW`、`M33_REQ` 和 `M33_LOCKUP`，剩下的比特 13 到 15 三格都写着 `UNK`。对照标题里的三种复位，`POR` 对应的是上电复位，`WDOG1` 到 `WDOG5` 对应的都是看门狗复位，而名字表里没有单列“软件复位”，占位的是 `JTAG_SW`、`M33_REQ` 这类请求位，具体哪一格对应程序自己发起的复位笔者没核到。

```c
	struct src_general_regs *src = (struct src_general_regs *)SRC_GLOBAL_RBASE;
	u32 srsr;
	u32 i;
	int res;

	srsr = readl(&src->gpr[0]);

	for (i = ARRAY_SIZE(reset_cause); i > 0; i--) {
		if (srsr & (BIT(i - 1)))
			break;
	}

	res = snprintf(buf, size, "Reset Status: %s\n", i ? reset_cause[i - 1] : "unknown reset");
	if (res < 0) {
		dev_err(dev, "Could not write reset status message (err = %d)\n", res);
		return -EIO;
	}

	return 0;
}
```

后一块装的是动作，笔者看到它把 `SRC_GLOBAL_RBASE` 当成 `struct src_general_regs` 的起始地址，从 SRC 的通用寄存器数组 `gpr[19]` 的第 0 项 `gpr[0]` 读出来的值存进局部变量 `srsr`，这个变量名借的是结构体里同名字段 `srsr` 的名字，然后按 `ARRAY_SIZE(reset_cause)` 给出的数目从 15 往前数，第一个在 `srsr` 里置位的比特就让它停下来，用它减一以后的下标去名字表里取名字。多个比特同时置位的时候，编号最大的比特胜出。

拼字符串的动作落在最后几行里，笔者读到的格式是 `Reset Status: <名字>\n`，一个比特都没置位的时候 `i` 是 0，打进 `buf` 的就成了 `Reset Status: unknown reset\n`。`snprintf` 返回负数的话，`soc.c` 第 1031 到 1034 行的代码打了一条错误并返回 `-EIO`，正常的时候它返回 0。

结构体里 `srsr` 字段排在 `gpr[19]` 数组的前面，为什么代码读的是 `gpr[0]` 源码里是没有注释的。笔者核不到这里的原因，而答案要去 i.MX93 参考手册里翻。

## 让 imx9 的覆盖实现编进镜像的两道关

笔者在 imx93 的 defconfig 里读到第 2 行写的 `CONFIG_ARCH_IMX9=y`，第 131 行写的 `CONFIG_SYSRESET=y`，第 133 行写的 `CONFIG_SYSRESET_PSCI=y`，而 `CONFIG_SYSRESET_PRINT_RESETINFO` 在文件里没有明写。它靠 `drivers/sysreset/Kconfig` 第 46 到 58 行的默认值补上，条件凑齐了就会自动变成 y。

```kconfig
config SYSRESET_PRINT_RESETINFO
	bool "Print reset information during boot"
	default y if SANDBOX
	default y if SYSRESET_MPC83XX
	default y if SYSRESET_PSCI && ARCH_IMX9
	default y if DM_PMIC_PCA9450
	help
	  Print information about the cause of the last reset during early
	  boot, as reported by the get_status() method of the sysreset
	  drivers. This requires probing all sysreset devices in
	  board_init_f(), which costs boot time, so only enable it if at
	  least one of the sysreset drivers in use actually implements
	  get_status().
```

`default y if` 的意思是条件满足就默认打开，除非配置里明写了 n。imx93 的 defconfig 里写着 `CONFIG_ARCH_IMX9=y`（第 2 行）和 `CONFIG_SYSRESET_PSCI=y`（第 133 行），按这几条默认值推下来的 `CONFIG_SYSRESET_PRINT_RESETINFO` 就该是 y，不过 `SYSRESET_PSCI` 到 `ARM_PSCI_FW` 那一环前面说过没核到，这个推出来的结果笔者也没法用构建去验。

咱们编进镜像还要再过 Makefile 的一道关，`arch/arm/mach-imx/imx9/Makefile` 的第 5 到 11 行按 `CONFIG_SCMI_FIRMWARE` 分了岔。

```make
obj-y += lowlevel_init.o

ifeq ($(CONFIG_SCMI_FIRMWARE),y)
obj-y += scmi/
else
obj-y += soc.o clock.o clock_root.o trdc.o
endif
```

`CONFIG_SCMI_FIRMWARE` 为 y 的时候编的是 `scmi/` 目录，`soc.o` 是不编的，覆盖实现也就不存在了。笔者在 imx93 和 imx91 两份 defconfig 里都没找到 `SCMI` 这一行，所以走的是 `soc.o`，咱们读到的覆盖实现被编了进去。

## 走不通的时候：空白、`unknown reset` 和一条错误

四种走法笔者都对着代码核过，`print_resetinfo` 在每一种里返回的都是 0，启动也都不会停下来的，下面只记各自不同的串口输出和内层的原因。寄存器里一个比特都没置位的时候，循环走完了 `i` 就减到 0，`soc.c` 第 1030 行的三目运算符用的是冒号后面的默认值，`buf` 里得到的是 `Reset Status: unknown reset\n`，函数返回的是 0，这行字照样打了出来。

设备探测出错的走法不一样，`uclass_first_device_check` 或者 `uclass_next_device_check` 返回非零的时候，`common/board_f.c` 第 139 到 143 行的代码用 `debug()` 记了一条错误，然后就跳过了出错的设备，`debug` 的输出只在调试级别打开时看得见。笔者按这段代码读下来，调用 `sysreset_get_status` 的那一步也就跳了过去，`print_resetinfo` 照样返回了 0。

驱动没填 `get_status` 的板子什么也不打印，笔者查到 uclass 那一层返回的是 `-ENOSYS`，退回弱符号默认实现的时候返回的又是 `-EOPNOTSUPP`，`common/board_f.c` 第 145 行的 `if` 就都不成立，`status_printed` 也就留在了 false，第 150 到 151 行的换行同样不打，而 `print_resetinfo` 照样返回了 0。

`snprintf` 返回负数的情况更难碰上，笔者翻到 `soc.c` 第 1031 到 1034 行的代码会打一条 `Could not write reset status message` 并返回 `-EIO`，`common/board_f.c` 第 145 行的 `!ret` 为假，状态文字就不打印了，而 `print_resetinfo` 照样返回了 0。

## 终点与交接：只打印一行字，bootflint 的启动代码一条都没查

走到 `print_resetinfo` 返回 0 的时候，整条路能交出去的东西只有串口上那行文字。笔者核到 `soc.c` 第 997 到 1037 行里只有一次 `readl` 而没有 `writel`，所以复位原因还留在寄存器里。笔者核到的代码里没有写任何全局状态，改动的只有栈上那几个局部变量。

`print_resetinfo` 返回了以后，`board_init_f` 的序列继续走到 `common/board_f.c` 第 988 行的 `print_cpuinfo`（`CONFIG_DISPLAY_CPUINFO` 打开的时候）。而复位原因没有改变任何一条分支，咱们能看到它的地方只有串口，能读到它的也只有坐在串口前面的人。

标题问的是哪些状态要重新查，源码能回答的只到原因名字为止。硬件在复位以后保留的寄存器值，每种芯片的情况都不一样，这得看芯片参考手册的复位那一章，笔者给不出通用的清单。

bootflint（咱们自己在写的启动程序）那边的启动代码一条都没查，笔者打开 [`src/startup.S`](../../../../src/startup.S)，行号对着的是仓库里现在这一版，第 12 到 14 行放的是向量表，硬件复位时读的就是它。第 0 字装的是栈指针初值 `_estack`，第 1 字装的是复位向量 `Reset_Handler`。而 `Reset_Handler` 从第 16 行起只做了三件事，把 `.data` 的初值从 Flash 搬到 RAM，把 `.bss` 里的变量清零，最后用 `bl main` 进了 C。

```asm
.section .vectors, "a"
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
.word Reset_Handler    /* 第 1 字:复位向量,.thumb_func 保证 bit0 为 1(Thumb 态) */
```

笔者数到全文的指令只有 `ldr`、`str`、`cmp`、`bcs`、`b`、`bl` 和 `movs` 七种，取指走的是 Flash，复制循环里 `ldr r3, [r0], #4` 从 Flash 取 `.data` 的初值，读的是 `linker.ld` 第 28 行 `AT (_etext)` 定下的装载地址，`str r3, [r1], #4` 把取到的初值写进了 RAM，没有留下读写外设地址的指令，也没有读 `RCC->CSR` 一类记录复位原因的寄存器。上电复位、软件复位和看门狗复位在 bootflint 里走的是同一条路，`main` 收不到任何关于这次复位的信息。

## 证据等级与待验证项

本篇的证据等级是只看了源码，笔者没有构建过 U-Boot，而笔者一次也没在 QEMU 或者开发板上跑过。下面几件是笔者没核到的事，读者可以自己顺着查：

- `configs/imx93_11x11_evk_defconfig` 到 `CONFIG_ARM_PSCI_FW` 之间的那一环，defconfig 里没有 `ARM_SMCCC`，浅克隆的副本不能构建，展开结果没人验过。
- 硬件在复位时把复位原因写进 `gpr[0]`，以及各比特的正式名字，出自 i.MX93 参考手册，源码里只有名字表本身。
- bootflint 的 `src/startup.S` 第 3 到 4 行注释说硬件从向量表取栈指针和复位向量，那是注释，不参与执行，按 ARM 手册才对，下一篇讲复位向量的那一篇接着讲。
- `include/sysreset.h` 第 56 到 62 行的 `get_last` 返回 `enum sysreset_t`，形式上更接近按原因分类，但 `sysreset_get_last_walk` 在 `drivers/sysreset/` 和 `test/` 以外没有调用者，本篇没有走。
- 本篇本来还想对照 RT-Thread（一个开源的实时操作系统）在 STM32 系列单片机上的做法，那一条没核到，而工作副本里没有 STM32Cube HAL 的子模块，`RCC_FLAG_*` 的定义找不到。

下一篇是[Cortex-M 的复位向量、入口地址和初始栈指针](06-reset-vector-and-initial-sp.md)，那一篇退回到复位发生的那一刻，笔者在它那里接着看硬件怎样从向量表取走栈指针和入口地址。本篇读到的那行文字是复位以后很久才打出来的，而它的意思要回到复位那一刻才说得清。
