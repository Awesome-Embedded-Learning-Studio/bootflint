---
title: "15 · 外部 DRAM 怎么带起来：内存控制器配置与读写训练"
description: "跟着 U-Boot 的 TPL 走完 RK3399 外部 DRAM 的配置与训练，看清五种训练怎么跑、结果写进哪两个寄存器，正常阶段怎么只读记录就拿到内存大小。"
chapter: 4
order: 15
platform: u-boot
difficulty: intermediate
language: c
tags:
  - u-boot
  - dram
  - rockchip
---

# 外部 DRAM 怎么带起来：内存控制器配置与读写训练

本篇假设咱们会 C 的基本语法，命令行上的编译和链接咱们都跑过，编三的[外部内存就绪以后，栈、全局数据和程序本身什么时候要搬](../03-from-asm-to-c-and-cpp/13-relocation-after-ram-ready.md)咱们跟着走过一遍，U-Boot 的重定位就在里面，内存控制器与读写训练这类词咱们碰到的时候就地解释，DDR 协议本身的时序细节不在本篇的路上。行号咱们都对着 U-Boot 的提交 `40bafcab3bea` 读，板级配置咱们拿 `configs/puma-rk3399_defconfig` 做例子，提交是固定的，行号也就跟着不动了。

编四的上一篇咱们把外设从不可访问带到可访问，电源、时钟、复位与引脚复用的次序都在[外设从不可用到可访问：电源、时钟、复位与引脚复用](14-peripheral-becomes-accessible.md)里交代过了，本篇咱们接着往里走一步，把外部 DRAM（内存颗粒）带起来了才能谈后面的阶段，它要是不醒的话，后面的阶段就没有一块像样的内存可用。路径咱们现在交代清楚，起点是 TPL（U-Boot 在一些板子上分出的最早一小段，被芯片里的启动 ROM 带起来，住在片内的早期内存里）向驱动模型（U-Boot 管设备的一套框架）要第一个 RAM 设备的那一行（`arch/arm/mach-rockchip/tpl.c` 第 63 行），终点是 `drivers/ram/rockchip/sdram_rk3399.c` 第 3027 行的 `return 0`，外部 DRAM 从那时起就可以读写了，路上咱们要把探测、配置、五种训练与结果寄存器一个个走到。

## TPL 把第一个 RAM 设备交给驱动模型

进入本篇的时候 TPL 已经在跑了。它调 RAM 设备以前备好了三样东西，`debug_uart_init()`、`rockchip_stimer_init()` 与 `spl_early_init()` 都在 `arch/arm/mach-rockchip/tpl.c` 第 42 到 54 行做完了，串口和计时器怎么备的咱们下一篇再细看，这里只用它们的结果，所以 `printf` 与 `udelay` 路上都能用。

驱动怎么被编进来，咱们把配置的来历查了一遍，`drivers/ram/rockchip/Makefile` 第 15 行把驱动文件挂在了 `CONFIG_ROCKCHIP_RK3399` 名下，而 `arch/arm/mach-rockchip/Kconfig` 里 `ROCKCHIP_RK3399` 的定义块又替咱们把框架这一侧的开关选好了。

> 细节咱们记在这里，`arch/arm/mach-rockchip/Kconfig` 的定义块里，第 272 行的 `select RAM` 与第 264 行的 `select SPL_RAM if SPL` 都在替框架选开关，第 307 行的 `imply TPL_RAM` 把 TPL 一侧也捎上了，板级的 `configs/puma-rk3399_defconfig` 写了 `CONFIG_TPL=y`（第 32 行）与 `CONFIG_DEBUG_UART=y`（第 21 行），驱动自己的 `CONFIG_RAM_ROCKCHIP` 它没有显式写，靠 `drivers/ram/rockchip/Kconfig` 第 1 到 5 行的 `depends on RAM && ARCH_ROCKCHIP` 加 `default y` 自动打开。

配置齐了，入口就在 TPL 的 C 代码里，`arch/arm/mach-rockchip/tpl.c` 第 63 到 67 行咱们贴出来（统共五行），让它生效的配置是 `CONFIG_TPL`。

```c
	ret = uclass_get_device(UCLASS_RAM, 0, &dev);
	if (ret) {
		printf("DRAM init failed: %d\n", ret);
		return;
	}
```

咱们把五行念明白。`uclass_get_device(UCLASS_RAM, 0, &dev)` 向驱动模型要编号 0 的 RAM 类设备，框架在内部把驱动和硬件对上了号，初始化也是在这之后做的，执行到的就是下面的探测函数。返回值非零的话，第 64 到 67 行的 `if` 打出 `DRAM init failed:` 加错误码，然后执行的 `return` 不带值，错误码到打印这一步就完了，TPL 在这里也没有调 `hang()`（U-Boot 里停在原地打转的函数）。

咱们要找的下一个落点是探测函数，`rk3399_dmc_probe` 的位置在 `drivers/ram/rockchip/sdram_rk3399.c` 第 3150 到 3170 行，同一份驱动文件是 TPL、SPL 与正常 U-Boot 三个阶段共用的（SPL 是 U-Boot 分两级时被启动 ROM 带起的小份，而完整的 U-Boot 就由它带起来），靠什么分辨现在是谁在跑，答案就在函数开头的判断里，后面这个文件里的行号都按 `CONFIG_ROCKCHIP_RK3399` 生效来读。

```c
static int rk3399_dmc_probe(struct udevice *dev)
{
	struct dram_info *priv = dev_get_priv(dev);

	priv->pmugrf = syscon_get_first_range(ROCKCHIP_SYSCON_PMUGRF);
	debug("%s: pmugrf = %p\n", __func__, priv->pmugrf);
	if (phase_sdram_init() && rk3399_dmc_init(dev))
		return 0;

	/*
	 * There is no point in checking the SDRAM size in TPL as it is not
	 * used, so avoid the code size increment.
	 */
	if (!IS_ENABLED(CONFIG_TPL_BUILD)) {
		priv->info.base = CFG_SYS_SDRAM_BASE;
		priv->info.size = rockchip_sdram_size(
			(phys_addr_t)&priv->pmugrf->os_reg2);
	}

	return 0;
}
```

咱们按分支把它分成三路看，判断的依据是第 194 到 200 行的 `phase_sdram_init()`，它拿 `xpl_phase()`（U-Boot 用来问现在跑到哪一级的函数）做比较，TPL 阶段它的结果是真，没编 TPL 又没用外部 TPL 的 SPL 阶段也返回真，外部 TPL 对应的配置是 `CONFIG_ROCKCHIP_EXTERNAL_TPL`，说的是板子从别处装 TPL 的做法。返回真的话第 3156 行就调 `rk3399_dmc_init`，真正的配置与训练都从那里开始，返回假的话初始化整个跳过。容量那半边咱们也看清了，`CONFIG_TPL_BUILD` 没定义的时候第 3163 到 3167 行才去读容量，TPL 为什么用不到它，注释给的理由是省下代码体积。还有一处咱们要停一下，第 3156 行 `rk3399_dmc_init(dev)` 的返回值没有向上传，非零只改变了走哪一句 `return 0`，探测函数的返回值永远是 0，错误码在这一层被吞掉了，源码里没有注释解释为什么这样写，笔者照实记录，设计意图咱们不去猜。

## 初始化从寄存器基址和时钟开始

配置与训练的地基是几组寄存器地址，备齐它们的动作在 `rk3399_dmc_init`（第 3084 到 3148 行）里。映射的动作咱们对到第 3108 到 3115 行，每个通道要取四块寄存器的地址，`pctl` 往后咱们叫它控制器，它管发什么命令，也管地址怎么排，`publ` 咱们叫它物理层，管电信号怎么在线上发出去又怎么收进来，`pi` 是物理层里的训练引擎（源码里的叫法是 `PI`，一块自动调时序的逻辑），`msch` 管内存调度的次序，两个通道一共八块的映射。

时钟也是在这个函数里设好的，`clk_get_by_index` 与 `clk_set_rate` 咱们对到第 3128 与第 3135 行，后者把 DDR 时钟拨到参数表给的 `ddr_freq`。参数表 `params` 的类型是 `rk3399_sdram_params` 结构，`CONFIG_OF_REAL`（真设备树）开着的时候它从设备树来，`CONFIG_OF_PLATDATA`（编进代码的设备树）开着的时候它从生成的代码来，两条路在函数开头就分好了。

函数的收尾咱们贴出来，第 3141 到 3148 行装的就是它，真正的重活交给了 `sdram_init`。

```c
	ret = sdram_init(priv, params);
	if (ret < 0) {
		printf("%s DRAM init failed %d\n", __func__, ret);
		return ret;
	}

	return 0;
}
```

失败的出口咱们数过，取时钟失败的话打出 `clk get failed`，设频率失败的话打出 `clk set failed`，初始化失败的话打出 `DRAM init failed`，三处都把错误码交给了上一层。

## 频率查上限，rank 从两排往一排试

到这里寄存器指针、时钟与参数表全齐了，往下就是本篇的重头，`sdram_init` 的本体在第 2910 到 3028 行，咱们把开头的十八行贴出来，内存类型与频率在门口就被查了一遍。

```c
static int sdram_init(struct dram_info *dram,
		      struct rk3399_sdram_params *params)
{
	unsigned char dramtype = params->base.dramtype;
	unsigned int ddr_freq = params->base.ddr_freq;
	int channel, ch, rank;
	u32 tmp, ret;

	debug("Starting SDRAM initialization...\n");

	if ((dramtype == DDR3 && ddr_freq > 933) ||
	    (dramtype == LPDDR3 && ddr_freq > 933) ||
	    (dramtype == LPDDR4 && ddr_freq > 800)) {
		debug("SDRAM frequency is to high!");
		return -E2BIG;
	}

	/* detect rank */
```

参数表里的 `dramtype` 与 `ddr_freq` 决定走不走得下去，`dramtype` 记的是颗粒类型（DDR3、LPDDR3 与 LPDDR4 都是接口与命令集各不相同的常见内存颗粒），DDR3 与 LPDDR3 的上限是 933，LPDDR4 的上限是 800，超了就执行第 2923 行的 `debug` 加第 2924 行的 `return -E2BIG`。这里用的是 `debug` 而非 `printf`，正常日志级别下咱们什么都看不到，这个细节排查的时候还会用到。

往下的结构是一个两层循环，外层走的是通道，内层走的是 rank（共用同一组片选信号的一组颗粒，咱们可以理解成同一排），从 2 往 1 地试下去。每个 rank 轮到的时候准备工作都要重做一遍。第 2937 行的 `phy_pctrl_reset` 复位物理层，第 2938 行的 `phy_dll_bypass_set` 按频率决定 DLL 的旁路取舍（DLL 是延迟锁定环，一种把时钟对齐的电路）。第 2939 行 `pctl_cfg` 把控制器的一整张配置表写进去，这个函数的定义咱们对到第 897 行。然后第 2943 行 `pctl_start` 触发控制器自己的上电初始化序列，第 2950 行的 `dram_set_cs` 告诉控制器这一次片选一个 rank 还是两个。

片选设好了，第 2954 行调用的 `dram->ops->data_training_first` 做第一轮训练（把控制器与颗粒之间的时序对上一遍的校准），训练成功了就 `break`，内层循环结束时 `rank` 的值刚好就是探测出来的 rank 数，写回 `cap_info`（参数表里存容量探测结果的字段）的动作在第 2963 行，两个 rank 都失败的话 `rank` 落到 0，驱动在这里是不报错的，后面咱们会看到这个通道被清掉。按从多到少的次序试有它的道理，驱动起头的打算就是按两排练，通了就用两排，不通的话再按一排试，板子上焊一颗颗粒还是两颗都不用咱们替它填。低频的讲究源码里留了一句注释，第 2967 行的注释写着 `LPDDR4 needs to be trained at 400MHz`，同一份文件的第 2530 行还有一句 `lpddr4 ctl2 can not do training, all training will fail`，为什么要挑频率练，注释只给了现象没有给原因，笔者照实引到这里，理由咱们不替源码编。

## 训练按内存类型分派，循环在轮询里等结果

第一轮训练的调度在 `data_training`（第 1383 到 1458 行），五种训练在这里排好了次序，名字咱们照源码念出来就是 CA 训练、写均衡、读门控训练、读均衡与写 DQ 均衡，这里的 CA 与 DQ 分别指命令地址线和数据线，至于每种调的是哪一路延迟要查 IP 手册，对应的函数是 `data_training_ca`、`_wl`、`_rg`、`_rl` 与 `_wdql`。调用方传 `PI_FULL_TRAINING` 的话，第 1394 到 1407 行按内存类型展开成不同的组合，而 DDR3 与 LPDDR3 各跑三种，轮到 LPDDR4 的时候是四种，写 DQ 均衡只挂在 LPDDR4 的组合里。第一轮在非 LPDDR4 构建里用的是 `data_training_first`（第 1636 到 1651 行，外面包着第 1635 行的 `#if !defined(CONFIG_RAM_ROCKCHIP_LPDDR4)`），里面只装了读门控，LPDDR3 的话再加 CA，LPDDR4 构建则把这一项绑给了 `lpddr4_mr_detect` 这个 ops（操作表 `rk3399_ops` 第 3077 行，一张把函数指针绑到各步操作上的表）。

分派的骨架咱们贴 CA 训练的第 1409 到 1416 行，写 DQ 均衡的一段（第 1445 到 1452 行）与它长得一样，中间写均衡、读门控、读均衡三段的结构也相同，咱们不重复贴。

```c
	/* ca training(LPDDR4,LPDDR3 support) */
	if ((training_flag & PI_CA_TRAINING) == PI_CA_TRAINING) {
		ret = data_training_ca(chan, channel, params);
		if (ret < 0) {
			debug("%s: data training ca failed\n", __func__);
			return ret;
		}
	}
```

咱们把这段当成模板念。每个 `if` 都在判 `training_flag` 的位，带了对应位才调对应的函数，五处失败分支的写法是同一个样子，训练失败了就打对应的 `debug` 再 `return ret`，落点咱们对到第 1413、1422、1431 行，剩下的两处在第 1440 与 1449 行。用的全是 `debug`，所以训练失败在正常日志级别下是安静的，开了 `CONFIG_RAM_ROCKCHIP_DEBUG` 的话会多打几条 `printf`（比如第 2983 到 2986 行的通道标记），但是它管不到这些 `debug`，两件事咱们分开看。软件在这一步其实只做三件事，选中要练的 rank、按下请求位、等训练引擎报完成或者报错，训练内部怎么把时序调准，源码里是看不到的，咱们能核对的只有它周围这些寄存器读写。

一份训练的循环长什么样，咱们拿 `data_training_wdql` 当例子，它的位置在第 1327 到 1381 行（`denali_pi` 是 Cadence Denali 的训练引擎寄存器数组，注释里的 `PI_121` 就是数组下标 121）。函数开头第 1335 到 1336 行清一次训练引擎的中断，然后照着 `rank_mask` 的值决定哪几个 rank 要练，LPDDR4 的时候单 rank 对应 `0x5`，换别的类型的话就是 `0x1`，咱们把循环体里按下请求位的一段贴出来（第 1347 到 1372 行）。

```c
		select_per_cs_training_index(chan, i);

		/*
		 * disable PI_WDQLVL_VREF_EN before wdq leveling?
		 * PI_117 PI_WDQLVL_VREF_EN:RW:8:1
		 */
		clrbits_le32(&denali_pi[117], 0x1 << 8);
		/* PI_124 PI_WDQLVL_EN:RW:16:2 */
		clrsetbits_le32(&denali_pi[124], 0x3 << 16, 0x2 << 16);

		/* PI_121 PI_WDQLVL_REQ:WR:8:1,PI_WDQLVL_CS:RW:16:2 */
		clrsetbits_le32(&denali_pi[121],
				(0x1 << 8) | (0x3 << 16),
				(0x1 << 8) | (i << 16));

		/* Waiting for training complete */
		while (1) {
			/* PI_174 PI_INT_STATUS:RD:8:18 */
			tmp = readl(&denali_pi[174]) >> 8;
			if ((((tmp >> 12) & 0x1) == 0x1) &&
			    (((tmp >> 13) & 0x1) == 0x1) &&
			    (((tmp >> 6) & 0x1) == 0x0))
				break;
			else if (((tmp >> 6) & 0x1) == 0x1)
				return -EIO;
		}
```

咱们一段一段念。第 1347 行的 `select_per_cs_training_index` 选中当前要练的 rank，第 1353 行把参考电压训练的使能位清掉，第 1355 行打开写 DQ 均衡的使能位。第 1358 到 1360 行的 `clrsetbits_le32` 往请求位写 1 并且带上 rank 号，请求位按下的那一刻，训练引擎那边就开始干活了。等待是第 1363 行开始的 `while (1)`，它轮询第 1365 行读出的状态寄存器 `PI_174`，第 12 与第 13 位都为 1 并且第 6 位为 0 的时候就 `break`，第 6 位为 1 的话就返回 `-EIO`。一个 rank 练完了，第 1375 行的中断跟着清掉，全部 rank 做完以后第 1378 行的使能位关掉，函数的返回值是 0。轮询没有超时这件事咱们要单独记一笔，状态寄存器要是一直不变的话，TPL 就一直耗在这里了，这几位各自叫什么名字，它们的答案在寄存器手册里，源码只给了 `PI_INT_STATUS:RD:8:18` 的格式。

## 认出容量，写下记录，切完频率再练一遍

第一轮训练通了，`sdram_init` 的下半段开始认容量，每个通道走一遍第 2973 行起的循环，`dram_detect_cap` 把列数、行数与位宽试了出来，`set_memory_map` 把结果写进控制器的地址映射，`calculate_ddrconfig` 挑一张匹配的系统级配置表（表在源码里是写死的，按颗粒参数的组合排好，挑中的下标随后写进控制器）。试不出的通道就跳过，容量探测失败的话第 2994 行打出 `Cap error!`，找不到配置表的通道在第 3003 行打出 `no ddrconfig find, Cap not support!`。rank 为 0 的通道咱们在“频率查上限”一节留了个尾巴，现在咱们把它接上，第 2978 行的判断命中以后第 2979 行的 `clear_channel_params` 把它清掉，循环里的 `continue` 直接跳到下一个通道，清掉的通道不参与后面的统计。

统计与收尾的一段在第 3012 到 3027 行，咱们贴出来，`sdram_init` 的成败就在这里定下来。

```c
	if (params->base.num_channels == 0) {
		printf("%s: ", __func__);
		sdram_print_dram_type(params->base.dramtype);
		printf(" - %dMHz failed!\n", params->base.ddr_freq);
		return -EINVAL;
	}

	params->base.stride = calculate_stride(params);
	dram_all_config(dram, params);

	ret = dram->ops->set_rate_index(dram, params, 1);
	if (ret)
		return ret;

	debug("Finish SDRAM initialization...\n");
	return 0;
```

两个通道都被清掉的话 `num_channels` 就是 0，第 3012 到 3017 行的 `printf` 把内存类型、频率与一句 `failed` 一起打出来，然后以 `-EINVAL` 的返回值收场，这里用的是 `printf`，所以这类失败在正常日志级别下咱们看得见。通道还在的话，第 3019 行算出的 `stride` 存进了 `params`，第 3020 行的 `dram_all_config` 把容量信息编成 `sys_reg2` 与 `sys_reg3` 两个值。写进 `pmugrf`（电源管理域的一组通用寄存器）的落点咱们对到第 1540 与 1541 行，寄存器的名字是 `os_reg2` 与 `os_reg3`，`stride`（两个通道怎么分摊地址的排布参数）另外写进 `pmusgrf`（同一个域里另一组系统级的寄存器，与 `pmugrf` 不是一块）的 `soc_con4`（第 1542 行）。最后第 3022 行 `set_rate_index` 切到参数表的第 1 档频率，返回非零的话就原样向上传，一切顺利的话第 3026 行打一句 `Finish SDRAM initialization...`，第 3027 行的 `return 0` 收尾。

为什么要切完频率再练一遍，咱们把真实的次序摆一摆，第一轮训练是在低频下做的，为的只是把颗粒认出来，切到目标频率的话时序关系就变了，练好的结果不作数，所以要从头再练。再练的位置咱们也核清楚了，容量探测的 `dram_detect_cap`（第 2678 行起）里边测边练，第 2697、2702 与 2719 行的三处 `data_training` 都在它的里面。DDR3 的后一处走完整训练，失败的话第 2720 行打出 `full training error!!!`。切完频率以后的完整训练在 `switch_to_phy_index1`（第 1653 行）里做，第 1689 行传进去的旗标是 `PI_FULL_TRAINING`。操作表第 3073 行把它绑成了 `set_rate_index` 的实现，失败的话第 1691 行打一句 `index1 training failed` 就把错误往上交。

## 正常阶段只读记录，不再碰训练

训练与记录都是 TPL 的事，U-Boot 正常阶段接手的时候内存已经能用了，咱们到 `arch/arm/mach-rockchip/sdram.c` 第 497 到 519 行看它怎么接，让它生效的配置是 `CONFIG_ARCH_ROCKCHIP`，整个函数咱们贴出来。

```c
int dram_init(void)
{
	struct ram_info ram;
	struct udevice *dev;
	int ret;

	ret = uclass_get_device(UCLASS_RAM, 0, &dev);
	if (ret) {
		debug("DRAM init failed: %d\n", ret);
		return ret;
	}
	ret = ram_get_info(dev, &ram);
	if (ret) {
		debug("Cannot get DRAM size: %d\n", ret);
		return ret;
	}
	gd->ram_base = ram.base;
	gd->ram_size = ram.size;
	debug("SDRAM base=%lx, size=%lx\n",
	      (unsigned long)ram.base, (unsigned long)ram.size);

	return 0;
}
```

同样的一次 `uclass_get_device` 调用，但是这时 `phase_sdram_init()` 返回假，探测函数就只去读容量了，训练是不会再跑的。`ram_get_info` 把读好的容量取出来，写进 `gd->ram_base` 与 `gd->ram_size` 的动作在第 513 与 514 行，`gd` 这个全局数据结构咱们在编三里跟它打过交道。

容量数值本身的算法在 `rockchip_sdram_size`（第 378 行起），函数开头的几行（`arch/arm/mach-rockchip/sdram.c` 第 387 到 392 行）从 `sys_reg2` 与 `sys_reg3` 里解出通道数与版本号，剩下的部分把 rank 数、列数、行数与位宽相乘得到字节数，本篇没有走到它的内部。到这里两条线合上了，TPL 写进 `os_reg2` 的位段就是正常阶段知道板子有多大内存的全部依据，编三里栈放在哪、程序搬到哪用的都是这个数，更细的讲解咱们在编三讲重定位的那一篇里读到过，这里就不重复了。

## 走不通的时候

头一种走不通的路是频率在门口被拦下，参数表给的 `ddr_freq` 大于 DDR3 或 LPDDR3 的 933，或者大于 LPDDR4 的 800，第 2923 行的 `debug` 打出 `SDRAM frequency is to high!`，源码里 `to` 就是这么拼的，笔者照贴不改。往下传的路上消息越来越安静，`drivers/ram/rockchip/sdram_rk3399.c` 第 3143 行的 `printf` 打出 `DRAM init failed -7`，可到了探测函数那边，同一个文件第 3156 行的 `if` 命中了（-7 是真值），走的是 if 体内那句 `return 0`，函数照样把 0 返回了上去，TPL 那边 `uclass_get_device` 拿回了 0，连 `DRAM init failed:` 的那一行都不会打，失败被吞在了探测函数这一层。

第二种走不通咱们在训练引擎自己身上遇到，轮询 `PI_174` 的时候第 6 位变成 1，训练引擎那边从第 1371 行返回了 `-EIO`，回到 `data_training` 以后咱们对到第 1449 与 1450 行，`debug` 把失败的种类记了下来再往上交。带 WDQ 的组合咱们盘过，只有 LPDDR4 的展开里有它（第 1395 到 1398 行）。非 LPDDR4 构建的几处训练（第一轮第 2954 行、容量探测里第 2697 与 2719 行两处、切频后第 1689 行，其中第 2702 行咱们核过，是 2697 失败后降到 16bit 的重试、同样是读门控）都不传 WDQ，这个分支也就走不到了。LPDDR4 构建里的一处 `PI_FULL_TRAINING`（第 2535 到 2536 行）会把它带进来，但是那一路失败只打 `printf` 不传错误码，这个 `-EIO` 是到不了 `sdram_init` 的，别的传法笔者没有核到，证据一节记了这笔。

第三种是两个通道的容量都测不出，两个 `dram_detect_cap` 都报了错，或者两张配置表都找不到的话，`num_channels` 停在了 0，第 3012 到 3017 行的 `printf` 把内存类型、频率与一句 `failed` 一起打出来，返回的值是 `-EINVAL`。它用的是 `printf`，串口上咱们看得见，排查的时候反而省事。

第四种的失败最安静，两个 rank 的第一轮训练都失败，第 2930 行的内层循环走完，`rank` 落到了 0，结果写进了第 2963 行的 `cap_info`，全程咱们见不到一个错误码。第 2978 行的判断命中，第 2979 行的 `clear_channel_params` 把它清掉，驱动接着处理剩下的通道，另一个也不通才会落进第 3012 行的报错。板子上要是焊了颗粒却认不出来，咱们看到的现象会是内存变少，或者直接走到 `-EINVAL` 的那一句报错，对着源码来回走了两遍咱们才确认它不报错。

## 终点与交接

走到终点咱们清点一遍接到了什么。TPL 已经在跑的这件事，本身就是咱们的起点，启动 ROM 把它装进早期内存并跳了过来，`printf` 与 `udelay` 在调 RAM 设备以前就备好了（`arch/arm/mach-rockchip/tpl.c` 第 42 到 54 行），备它们的过程归下一篇讲，咱们这里只用了结果。

改了什么咱们一样一样数。DDR 时钟设到了 `ddr_freq`（第 3135 行），物理层做了复位与配置，控制器的配置表写入并且触发了上电初始化，这些落点咱们对到第 2937 到 2939 行与第 2943 行。训练引擎至少完整地跑过一轮（第 2954 行）。容量信息写进 `pmugrf` 的 `os_reg2` 与 `os_reg3`（第 1540 与 1541 行），`stride` 写进 `pmusgrf` 的 `soc_con4`（第 1542 行）。

留给下一段的东西咱们也摆清楚。外部 DRAM 可以读写了，容量记在了 `os_reg2` 里，不管是 SPL 还是正常的阶段，各自跑一遍 `dram_init` 的话，`gd->ram_size` 就填好了，编三里栈放在哪、程序搬到哪用的都是这个数。正常阶段读它就够了，训练的活不用再跑一遍，这是驱动拿 `phase_sdram_init()` 分好工的结果。

## 证据与没核到的事

证据的话咱们照实交代，本篇只看了源码，U-Boot 咱们没有构建过，QEMU 与真正的开发板上都没有跑的痕迹，训练有没有真的通过，咱们拿不出运行的证据。

- 五种训练各自调的是哪一路延迟，源码里能找到的只有名字，出处是 Cadence Denali DDR PHY 的手册与 JEDEC 标准，笔者没有读。
- `PI_174` 第 12、13、6 位的名字要看寄存器手册，源码只给了 `PI_INT_STATUS:RD:8:18` 的格式。
- `pctl_cfg` 写进控制器的配置表（第 897 行起，约一百四十行）每一项对应 DDR 协议里哪个时序参数，本篇没有走到它的内部。
- `data_training_ca`、`_wl`、`_rg`、`_rl` 四个函数的骨架与 `_wdql` 相同，这是 `grep` 结果的推断，没有做过逐行对照。
- puma 的板子用的是 LPDDR4 还是 DDR3 没有核，要看 `arch/arm/dts/rk3399-puma.dts` 里的 `rockchip,sdram-params`，puma 的设备树本篇没有读过。
- `CONFIG_RAM_ROCKCHIP_DEBUG` 按 Kconfig 的规则推定是开的，依据的出处是 `drivers/ram/rockchip/Kconfig` 第 16 到 25 行，`depends on DEBUG_UART` 加 `default y`，而 puma 有 `CONFIG_DEBUG_UART=y`，笔者没有用构建工具核。
- LPDDR4 构建的第一轮与切频换用 `lpddr4_mr_detect`（第 1810 行）与 `lpddr4_set_rate`（第 2549 行）两个 ops（操作表第 3077 到 3078 行绑定），本篇没有走到它们的内部。
- LPDDR4 构建里 `PI_WDQ_LEVELING` 还有没有别的传法（比如第一轮的 `lpddr4_mr_detect` 内部），本篇没有核到。
- 别的平台怎么带内存，`drivers/ram/` 下还有 STM32MP1、TI K3 与 i.MXRT（没有训练代码）的例子，NXP 的 `drivers/ddr/fsl/` 也有自己的控制器代码，本篇只列了名字，它们各自的初始化没有展开。

编四的路咱们刚走起来，外部 DRAM 这件大事在 TPL 里办完了。下一篇咱们去读[早期串口和计时器：第一行日志、延时与超时靠什么](16-early-uart-and-timer.md)，TPL 开头调的 `debug_uart_init()` 与 `rockchip_stimer_init()` 是怎么把串口和计时器备好的，到那里咱们接着看。
