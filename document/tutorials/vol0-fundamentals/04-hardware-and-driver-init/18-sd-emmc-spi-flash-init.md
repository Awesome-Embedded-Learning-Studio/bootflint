---
title: "18 · 从总线到启动介质：跟一次 SD/eMMC 或 SPI Flash 初始化"
description: "从 U-Boot 的 mmc_init 命令序列读到主机驱动的轮询等待，再到块设备能按块读，末尾拿 SPI Flash 做对照。"
chapter: 4
order: 18
platform: u-boot
difficulty: intermediate
language: c
tags:
  - mmc
  - spi-flash
  - block-device
  - u-boot
---

# 从总线到启动介质：跟一次 SD/eMMC 或 SPI Flash 初始化

本篇假设咱们会 C 的基本语法，读过同一编前面的篇目，手边有 U-Boot 提交 `40bafcab3bea` 的工作副本。上一篇读的是[轮询、中断控制器和看门狗分别什么时候启用](17-polling-nvic-watchdog.md)，那一篇收在 U-Boot 的看门狗初始化上，管的是轮询与中断的启用，计时器和延时的实现来自讲串口和计时器的那一篇，本篇各处超时的判断站在两者的成果上。本篇只看了源码，构建笔者没有做，QEMU 与真正的开发板笔者也没有跑过，下面的话全部来自读源码。

本篇读的是 U-Boot，嵌入式板子上常用的启动程序，跟的板子沿用 `configs/rock_defconfig`，也就是 Rockchip RK3188 上的 Radxa Rock 板。咱们要走的路径从 MMC 栈的初始化入口起（MMC 是 SD 卡和 eMMC 走的那一路总线，eMMC 是焊在板上的存储芯片），穿过协议层的命令序列和主机驱动的轮询等待，终点是一块能按块读的介质，末尾对照用的是 SPI Flash，它是挂在 SPI 总线上的 Flash 芯片。文中的行号都对着 `40bafcab3bea` 这个提交，读者核代码时用得上。

## 起点：两个入口，一个序号，一套绑好的设备

本篇的起点在总线那一侧。U-Boot 的驱动模型（DM，driver model 的缩写）按类管理设备，同一类设备共用的接口叫设备类（uclass），MMC 设备类里的设备在这一刻已经存在，而且经过了绑定，也就是已经跟驱动对上了号。绑定的依据是设备树（device tree），描述板上有什么硬件的那棵数据结构，SPL（U-Boot 分两级的板子上，被启动 ROM 带起来的那一小份，它再去带完整的一份 U-Boot）里它被展开成了编译期的 C 结构，讲到主机驱动时咱们再展开这一点。

SPL 想从启动介质读下一级镜像的时候，咱们从它的入口说起，位置是 `common/spl/spl_mmc.c` 第 399 行的 `spl_mmc_load`，它把启动设备的编号换算成了序号，`BOOT_DEVICE_MMC1` 对应的是 0，`BOOT_DEVICE_MMC2` 与 `BOOT_DEVICE_MMC2_2` 对应的是 1（第 59 到 72 行），交给第 74 行的 `spl_mmc_find_device`，那里调的是第 87 行的 `mmc_init_device`。

正常启动的 U-Boot 不从这里进。`common/board_r.c` 第 704 行的 `INITCALL(initr_mmc)` 在初始化序列里排到了位置，它调的是第 414 行的 `mmc_initialize(gd->bd)`，后者把所有 MMC 设备扫了一遍。两条路在 `mmc_init_device` 这里汇了合，咱们顺着它往里走。

还有一样东西咱们要记得已经在了。绑定阶段 `drivers/mmc/mmc-uclass.c` 第 442 行的 `mmc_bind` 给每个 MMC 设备造了一个块设备子设备，块长按 512 字节填好了，容量填的是 0。至于设备从哪儿绑定的、探测（真正去碰硬件、让设备可用）在哪一刻发生，讲设备树与绑定的下一篇和[U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备](20-u-boot-bind-and-probe.md)的那一篇里会展开，本篇的主线只交代到命令序列被触发为止，探测阶段里主机驱动做掉的初始化，本篇在讲等待写法的一节里顺带核到。

## mmc_init 的两个半段，和恒为假的提前初始化

两条入口最后都把要初始化的 `struct mmc *` 递到了 `mmc_init` 手里，笔者把它的全文抄在这里，位置定在了 `drivers/mmc/mmc.c` 的第 3148 到 3182 行。SPL 那一路经 `find_mmc_device` 拿到了它，正常阶段走的是初始化序列，还有一条路是块设备那边的 `mmc_blk_probe`，本节的末尾交代。

```c
int mmc_init(struct mmc *mmc)
{
	int err = 0;
	__maybe_unused ulong start;
#if CONFIG_IS_ENABLED(DM_MMC)
	struct mmc_uclass_priv *upriv = dev_get_uclass_priv(mmc->dev);

	upriv->mmc = mmc;
#endif
	if (mmc->has_init)
		return 0;

	start = get_timer(0);

	if (!mmc->init_in_progress)
		err = mmc_start_init(mmc);

	if (!err)
		err = mmc_complete_init(mmc);
	if (err) {
		pr_info("%s: %d, time %lu\n", __func__, err, get_timer(start));
		return err;
	}

	if (CONFIG_IS_ENABLED(CYCLIC, (!mmc->cyclic.func), (NULL))) {
		/* Register cyclic function for card detect polling */
		cyclic_register(&mmc->cyclic, mmc_cyclic_cd_poll, 100 * 1000,
				mmc->cfg->name);
	}

	if (CONFIG_IS_ENABLED(OPTEE) && mmc->capacity_rpmb > 0)
		optee_rpmb_available();

	return err;
}
```

咱们从上往下读。开头把 `struct mmc *` 挂进了设备的私有数据，为的是后面能从设备查回它，`has_init` 记的就是这块卡已经被认识了，置着位就直接返回了，一行的活都不干。真正干活的是中间两步，`init_in_progress` 为假时跑的是前半段 `mmc_start_init`，随后跑的是后半段 `mmc_complete_init`，命令序列住的就是前后两半对应的函数。出错时打的是一行耗时加错误码，然后就返回了，成功以后走到的才是注册周期任务的那两行，它干的活是每 100 毫秒查一次卡还在不在。这块板没开 `CONFIG_CYCLIC` 的开关，注册的代码不编译，卡检测在这块板上就不存在了。

提前初始化的设计笔者也查过了，全树里搜了一个来回，置 `preinit` 标志的函数 `mmc_set_preinit`（第 3244 行）没有调用者，`mmc_init_device` 第 3333 行的 `if (m->preinit)` 恒为假。两个半段的设计本意是让耗时的轮询能单独停在中间态，不过实际执行的时候，前半段和后半段总是连着发生的，发生的地点都在同一个 `mmc_init` 里。块设备那边的调用点在 `drivers/mmc/mmc-uclass.c` 第 508 到 522 行的 `mmc_blk_probe`，块设备头一次被用的时候它调的就是 `mmc_init`，失败了探测就跟着失败，命令行的卡操作全要经过它。

## 开跑以前：能力位打底，卡检测拦不住东西

笔者把 `mmc_start_init` 的全文翻到了第 3060 到 3115 行，开头做的是能力位打底。主机驱动声明的能力存放在 `mmc->cfg->host_caps` 里，协议层再并上所有主机都会的两项，也就是 1 位总线和最老式的时序（第 3069 到 3070 行），后面的协商只能在这个范围里挑。

咱们贴的段是第 3089 到 3115 行。中间第 3072 到 3088 行是 `CONFIG_MMC_SPEED_MODE_SET` 的处理，它允许的是把速度固定在一个模式上，这块板的配置里没开它，所以整段不编译，笔者就略过去了。

```c
#if CONFIG_IS_ENABLED(DM_MMC)
	mmc_deferred_probe(mmc);
#endif
#if !defined(CONFIG_MMC_BROKEN_CD)
	no_card = mmc_getcd(mmc) == 0;
#else
	no_card = 0;
#endif
#if !CONFIG_IS_ENABLED(DM_MMC)
	/* we pretend there's no card when init is NULL */
	no_card = no_card || (mmc->cfg->ops->init == NULL);
#endif
	if (no_card) {
		mmc->has_init = 0;
#if !defined(CONFIG_XPL_BUILD) || defined(CONFIG_SPL_LIBCOMMON_SUPPORT)
		log_err("MMC: no card present\n");
#endif
		return -ENOMEDIUM;
	}

	err = mmc_get_op_cond(mmc, false);

	if (!err)
		mmc->init_in_progress = 1;

	return err;
}
```

咱们第一眼容易看漏的是卡检测。`no_card = mmc_getcd(mmc) == 0` 想读的是卡座上的机械开关，但是 dw_mmc 在驱动模型下的操作表（`drivers/mmc/dw_mmc.c` 第 743 到 746 行）只填了 `send_cmd` 和 `set_ios` 两项，`get_cd` 是空着的，所以 `dm_mmc_get_cd`（`drivers/mmc/mmc-uclass.c` 第 117 到 118 行）返回的是 `-ENOSYS`。返回的是负数而不是 0，`no_card` 就恒为假了，这道检查在 dw_mmc 的地界上形同虚设，初始化就永远按有卡来继续了。

笔者理解卡检测的本意是空卡座就别发命令了。dw_mmc 不实现它的代价，是空卡座上的命令一路发到了总线上，全靠协议层的超时兜底。eMMC 焊在板上是没有卡座开关的，SD 卡座是有的，不管这块板接的是哪种介质，这一层都按有卡继续走了。

再往下是 `mmc_get_op_cond` 的前半，笔者读的范围是第 2989 到 3030 行。它给卡来了一次完整的下电、上电循环，循环的实现是第 2944 到 2969 行的 `mmc_power_cycle`，中间按 SD 规范各留了 2 毫秒让电压稳住，循环做不到的时候，它退一步只做单独的上电，代价是放弃高速模式 UHS 的资格。

然后 DM 下调的是 `mmc_reinit`（第 3009 行），dw_mmc 在它的操作表里没有实现这一项，它原样返回了 0，这一步等于空过了。老接口才会在这里调主机的 `init`。dw_mmc 的寄存器初始化其实早做完了，探测时的 `dwmci_probe`（第 736 到 741 行）只做的是一句转发，写寄存器的位置在它转进去的 `dwmci_init`（第 703 到 733 行），咱们到讲主机驱动的段落再核。初始化时钟流同样地空过了，软件这一层是没显式发的，dw_mmc 没接的是 `send_init_stream` 这个钩子，硬件补不补它的事，笔者没有证据。收尾的动作是 `mmc_go_idle` 发出 CMD0，块描述符是记录这块盘块长与容量的结构，它里面记的硬件分区号在这一步清回了 0，咱们在终点小节盘点块描述符的时候还会看到它。

## 命令序列：按 SD 问一遍，再按 eMMC 问一遍

卡回到待命状态了以后，协议层就开始问卡的身份了，笔者把这一小段命令的代码都翻出来了。CMD0 的名字是 GO_IDLE_STATE，它的代码在 `drivers/mmc/mmc.c` 的第 570 到 589 行，命令前后各等了 1 到 2 毫秒，给的是卡上电稳定的时间。CMD8 的原名叫 SEND_IF_COND，它的代码在第 2809 到 2830 行，它干的是探针的活，参数里带的是 0xaa 这个校验码，卡要是 SD 2.0 以上才会回同样的 0xaa，回对了 `mmc->version` 就记成 SD_VERSION_2。它失败了也不中断流程，错误码会被后面的流程覆盖，下一圈的问话本来就要换一种问法。

真正区分卡型靠的是两轮电压询问，咱们分开看。SD 的第一轮是 ACMD41 的循环（第 666 到 713 行），每圈的头一条是 CMD55，它的用途是告诉卡下一条是应用命令，随后的 ACMD41 带上了电压窗口发出去。卡的回答里，那个忙位亮了才算就绪，卡没就绪的时候代码数 1 毫秒再发，计数是从 1000 起每次减 1 的，减完了就返回 `-EOPNOTSUPP`。

SD 的一轮没问出结果，换不换腿要看的是失败长什么样，源码在第 3044 行写明的条件是 `err == -ETIMEDOUT`，咱们对着这个条件把两轮的代码都翻出来看了。`mmc_send_op_cond`（第 767 到 793 行）又发了一次 CMD0 才开始轮询，头一圈的参数给 0，之后的一圈带上电压掩码，卡的回答存进了 `mmc->ocr`，OCR 是卡用来回答电压与就绪状态的寄存器。判忙看的是 `mmc->ocr` 里的忙位，源码留在第 783 行的是一句注释，提醒这个位的语义和直觉相反。这里的超时换了个机制，`get_timer` 数的是毫秒，它的上限是 1000，到点了就返回 `-ETIMEDOUT`，ACMD41 数满 1000 次给的是 `-EOPNOTSUPP`，这类失败满足不了换腿的条件，走的是直接返回的路。

咱们接着往后看。忙位亮了以后，函数置 `op_cond_pending = 1`（第 791 行）就返回了，剩下的收尾在 `mmc_complete_op_cond`（第 795 到 818 行）：OCR 的忙位还没亮就再轮询一轮，超时的错误码换成 `-EOPNOTSUPP`，收尾读完了才设置卡的属性。SD 和 eMMC 在总线上是长得一样的，源码拿超时当区分手段的写法咱们在 3044 行已经见过了，SD 的问话超时了才轮到 CMD1 出场，它是 eMMC 一侧的电压询问。换腿以后的 CMD1 也问不出结果时，第 3049 到 3053 行打的报错是 `Card did not respond to voltage select!`，返回的是 `-EOPNOTSUPP`，`mmc_init` 拿到的是错误码，`has_init` 保持的是 0。

## 换手点：命令从这里落到主机寄存器

协议层的命令序列是纯软件的状态机，笔者把换手的地方单独摆在一节里讲，因为它是全篇里少见的一次从软件落向硬件的位置。真的要碰硬件的时候，得经过一个换手的地方。协议层手里拿到的只有 `struct mmc *`，挂回设备（`mmc->dev`）的动作由 `mmc_send_cmd` 完成，它从设备的操作表取 `send_cmd` 转给主机驱动，这一层的代码在 `drivers/mmc/mmc-uclass.c` 第 36 到 56 行。

```c
static int dm_mmc_send_cmd(struct udevice *dev, struct mmc_cmd *cmd,
		    struct mmc_data *data)
{
	struct mmc *mmc = mmc_get_mmc_dev(dev);
	struct dm_mmc_ops *ops = mmc_get_ops(dev);
	int ret;

	mmmc_trace_before_send(mmc, cmd);
	if (ops->send_cmd)
		ret = ops->send_cmd(dev, cmd, data);
	else
		ret = -ENOSYS;
	mmmc_trace_after_send(mmc, cmd, ret);

	return ret;
}

int mmc_send_cmd(struct mmc *mmc, struct mmc_cmd *cmd, struct mmc_data *data)
{
	return dm_mmc_send_cmd(mmc->dev, cmd, data);
}
```

咱们看钩子的两头。转手的前后各有一道追踪钩子，调试的时候打印命令和应答靠的就是它们。主机没实现 `send_cmd` 的时候返回的是 `-ENOSYS`，dw_mmc 实现了，操作表的头一项就是它。非 DM 的版本少一道驱动模型，直接调用的就是 `cfg->ops->send_cmd`，两版代码的形状几乎一样，中间差的正是驱动模型这一层。

主机驱动的正文在 `drivers/mmc/dw_mmc.c`，笔者跟着一条命令走了一遍。命令进了 `dwmci_send_cmd_common`（第 362 行起的函数），发出去以前它确认的就是数据线不忙（第 347 到 360 行的位置，读的是状态寄存器的忙位，上限给的 500 毫秒，超了只打一行就继续走），中断状态寄存器跟着被清了一遍，有数据的时候按 FIFO 模式设块大小、复位 FIFO，FIFO 是控制器片上的一段数据缓冲，或者走 DMA（数据不经 CPU 的直接搬运）和对齐缓冲把数据备好，最后把参数写进了 `DWMCI_CMDARG`（第 400 行）。

剩下的拼装和等待，笔者贴的是第 426 到 448 行。命令号、应答类型、要不要查循环冗余校验（CRC）这些要求被逐项并进了 flags，最后一笔写进的是命令寄存器，`DWMCI_CMD_START` 起的就是启动开关的作用，写进去了控制器才开跑。

```c
	flags |= cmd->cmdidx | DWMCI_CMD_START | DWMCI_CMD_USE_HOLD_REG;

	debug("Sending CMD%d\n", cmd->cmdidx);

	dwmci_writel(host, DWMCI_CMD, flags);

	for (i = 0; i < retry; i++) {
		mask = dwmci_readl(host, DWMCI_RINTSTS);
		if (host->volt_switching && (mask & DWMCI_INTMSK_VOLTSW)) {
			dwmci_writel(host, DWMCI_RINTSTS, DWMCI_INTMSK_VOLTSW);
			break;
		}
		if (mask & DWMCI_INTMSK_CDONE) {
			if (!data)
				dwmci_writel(host, DWMCI_RINTSTS, mask);
			break;
		}
	}

	if (i == retry) {
		debug("%s: Timeout\n", __func__);
		return -ETIMEDOUT;
	}
```

硬件开跑了，咱们等的循环就是贴出来的这段，读的寄存器是 `DWMCI_RINTSTS`，看到命令完成标志 `DWMCI_INTMSK_CDONE` 就退出了。循环里没有留给延时的位置，数满了 100000 次（计数器在 `drivers/mmc/dw_mmc.c` 第 366 行）还没等到，返回的就是 `-ETIMEDOUT`。这样的等待是纯计数轮询，等待期间 CPU 是全速空转的，换来的好处是超时上限可预期。完成之后的错误分支在第 450 到 468 行，响应超时返回的是 `-ETIMEDOUT`，响应错和 CRC 错返回的则是 `-EIO`，eMMC 对 CMD55、CMD8 的不应答是这个协议区分卡型的正常现象，所以代码对它们的处理只是打一行调试信息，流程接着往下走了。

## 主机驱动里的另外几种等法，和探测阶段做掉的初始化

笔者在同一个驱动里还找到了几种等法，就把它们排在一起看了。`dwmci_wait_reset`（第 64 到 77 行）是写复位位、等它自己清零的固定三步，上限给的是 1000 次读，成功返回的是 1，失败返回的是 0。调用方对返回值的态度不一样，`dwmci_init` 里查了，失败返回的是 `-EIO`（第 712 到 715 行），发命令路径上的那次 FIFO 复位没查，复位没干净也照样发了命令。

FIFO 模式搬数据的时候，咱们看的是 `dwmci_fifo_ready`（第 184 到 200 行），它等的是状态寄存器里水位标志位的翻转，每圈的间隔是 200 微秒，次数的上限是 20000，折合约 4 秒的时长。整笔传输的大循环在 `dwmci_data_transfer`（第 217 到 305 行），读到数据完成标志就成功退出了，总时长的上限由 `dwmci_get_timeout`（第 202 到 215 行）算出来，算的办法是按位数除以频率和位宽再放大 10 倍，下限给的是 1000 毫秒。

走到了这里，硬件没有中断可用的时候，等待的写法咱们凑齐了五样：等忙线的看的是状态位读数，期限给的是 500 毫秒，等复位位自己清零的数的是 1000 次读，等命令完成的数的是十万次，等水位的歇 200 微秒，等整笔数据的按总量折算。差别只在等多久、歇不歇、超时算不算失败这几处上的取舍。

咱们看到主机驱动的初始化发生在探测阶段，这一步的发生比命令序列早得多。设备被探测的时候，rockchip 这一层拿属性的地方是设备树或编译期展开表（`drivers/mmc/rockchip_dw_mmc.c` 第 60 到 109 行的代码），拿来的有寄存器基址、总线宽度（默认 4 位）、FIFO 深度、频率的上下限，下限写死了 400 千赫做卡枚举。然后笔者看到 `clk_get_by_index` 取的是第二个时钟项当 MMC 时钟源（第 135 行），取不到而且错误不是 `-ENOSYS` 才算失败。时钟框架这一层的设备类，出处是[外设从不可用到可访问：电源、时钟、复位与引脚复用](14-peripheral-becomes-accessible.md)的那一篇，讲的是外设怎么被配成可访问。

咱们看 `dwmci_setup_cfg` 的动作，它把频率、电压窗口、位宽填进了配置结构，跟着的 `return dwmci_probe(dev)` 把流程送进了 `dwmci_init`（`drivers/mmc/dw_mmc.c` 第 703 到 733 行）。它的做法是上电位写 1，然后做的是全复位并等复位位自己清零，时钟配到了 400 千赫，接着的做法是清中断、关中断掩码、把超时寄存器写满、开内部 DMA、初始化 FIFO，最后把时钟使能清了零。SPL 里的这块板开着 `CONFIG_SPL_OF_PLATDATA`，设备树属性在编译期就展开成了 C 结构，运行时就不解析设备树了。绑定的时候 `dwmci_bind` 只做一句转发到 `mmc_bind`（第 783 到 786 行），块设备就是在那一步创建的。

## 收尾：容量与块长填进块描述符，读走两层转手

CMD1 的收尾读完了，咱们跟着 `mmc_complete_init`（第 3117 到 3132 行）往下走，它接着调的是 `mmc_startup`（从第 2555 行起），卡的身份就是在这一段问完的。CMD2 取回 16 字节的出厂编号 CID，SD 卡用 CMD3 领的是自己的相对地址 RCA，eMMC 用的命令号是同一个，确认的是地址（第 2586 到 2603 行），CMD9 取回描述容量与速度的 CSD 寄存器。容量的换算在 `mmc_set_capacity`（第 1099 行起），容量问的是 CSD 和 EXT_CSD。

咱们贴的段是第 2776 到 2783 行，块长、块长的对数、总扇区数在这里填进块描述符。块描述符（`struct blk_desc`）是记录一块盘有多大、一块多少字节的结构，上层的读写全按它算，卡答完 CSD 之前它有的只是空壳，`lba` 填的是 0。制造商和序列号从 CID 拼成字符串的几行在贴出范围之后，SPL 没带完整 printf 的时候走的是空串分支。

```c
	/* fill in device description */
	bdesc = mmc_get_blk_desc(mmc);
	bdesc->lun = 0;
	bdesc->hwpart = 0;
	bdesc->type = 0;
	bdesc->blksz = mmc->read_bl_len;
	bdesc->log2blksz = LOG2(bdesc->blksz);
	bdesc->lba = lldiv(mmc->capacity, mmc->read_bl_len);
```

咱们走到了这一步，初始化的终点落在了块设备上。读的路径分两层，上层的 `blk_read`（`drivers/block/blk-uclass.c` 第 432 到 468 行）查的是块缓存，命中了就直接返回，未命中才调操作表里的 `read`，它的函数名是 `mmc_bread`（`drivers/mmc/mmc.c` 第 512 到 568 行），它检查的是边界，按块数分了段再发读命令，读成功了还把结果填回缓存。`blk_dread` 是给手里只有描述符的调用方的薄包装（`drivers/block/blk-uclass.c` 第 517 到 521 行），SPL 读镜像走的正是它，转手的函数是 `common/spl/spl_mmc.c` 第 19 到 27 行的 `h_spl_load_read`。

咱们把头尾连起来看，绑定阶段块设备就存在了，只是容量填的是 0，协议层把命令序列走完了，容量这才填进了块描述符，上层从这时起读的才是真数据。任何一条命令失败了，`mmc_complete_init` 在第 3127 到 3128 行把 `has_init` 清回了 0，下次访问就从头重试整套的流程。

## SPI Flash 一腿点到为止

SPI Flash 的初始化在这块板上没有生效的位置。`configs/rock_defconfig` 里和它相关的只有第 12 行的 `CONFIG_SF_DEFAULT_SPEED=20000000`，`CONFIG_SPI_FLASH` 是没出现的，所以下面讲的骨架在这块板上不编译，咱们拿它做对照。

笔者把骨架走了一遍，它所在的目录是 `drivers/mtd/spi/`，形状和 MMC 是同构的，每一层换的词不一样。入口所在的文件是 `drivers/mtd/spi/sf_probe.c`，DM 下设备的探测走的是 `spi_flash_probe_slave`，它在第 99 行调的是 `spi_nor_scan`。扫描开头按配置（`CONFIG_SPI_FLASH_SOFT_RESET_ON_BOOT`）发的是一次软复位，把芯片从上一任所有者可能留下的八线倍速模式拉回默认状态，复位失败也不算致命的事。然后笔者看到 `spi_nor_read_id`（定义在 `drivers/mtd/spi/spi-nor-core.c` 第 1558 行）发 READ ID 命令拿制造商与器件号，在 `drivers/mtd/spi/spi-nor-ids.c` 的表里对号入座，对不上返回的就是 `-ENOENT`。

这层的参数不再来自寄存器，而来自 SFDP 参数表（SFDP 是芯片自报参数的约定格式，解析它的 `spi_nor_init_params` 在 `drivers/mtd/spi/spi-nor-core.c` 第 4636 行），咱们看到的最后一步是填 `mtd_info`（上层要的大小与读写擦入口都登记在里面的结构，出处是 `drivers/mtd/spi/spi-nor-core.c` 的第 4646 到 4654 行），填的是大小和读写擦三个函数指针。对照落的就是终点：MMC 初始化的终点是块设备，SPI Flash 的终点是 MTD 设备（内核里管裸 Flash 的一类设备），上层从此走 MTD 的接口而不是块接口，总线换手、探测时机、等待方式倒是都一一对应，只是接口表的形状不同。

## 走不通的几种情形，与终点留下的东西

走不通的情形里，咱们最容易碰上的是空卡座。卡检测拦不住东西（前面核过了），`mmc_init` 照常把命令序列发到了空总线上。发出的头一条 CMD55 就得不到应答，主机驱动报的是响应超时，`-ETIMEDOUT` 从 `dwmci_send_cmd_common` 的 RTO 分支（第 450 到 468 行）带了回来，`sd_send_op_cond` 在第 679 到 680 行的出口当场把它原样返回，ACMD41 的 1000 次计数一次都没数满。`-ETIMEDOUT` 正好是换腿的条件，协议层在第 3044 行照条件改发了 CMD1，空总线上它得到的还是响应超时，随后打出来的是一行 `Card did not respond to voltage select! : -110`（第 3049 到 3053 行），返回的是 `-EOPNOTSUPP`。SPL 那边接住的是错误码，打出来的字样是 `spl: mmc init failed with error: -95`，这个 95 就是 `-EOPNOTSUPP` 在 `include/linux/errno.h` 第 103 行里的值。两级各设的 1 秒上限（ACMD41 那一级数的是次数，CMD1 那一级数的是毫秒）一处都没用满，空总线上第一发命令就以主机响应超时收了场，初始化失败了，`has_init` 保持的是 0，SPL 停在了从 MMC 装载下一级镜像这一步。

控制器时钟没使能或者寄存器基址错了的时候，写进命令寄存器的启动位读不回任何中断标志，换手点那个循环数满十万次了，返回的是 `-ETIMEDOUT`。命令失败的情形下，错误沿着 `mmc_send_cmd` 一路带了回去，多数调用方拿到非零就中止了初始化，落点与空卡座是相同的。十万次读寄存器期间 CPU 不干别的，具体耗时笔者没有量过。

笔者看到的第三种情形是 FIFO 的水位不动了。看一眼的动作每 200 微秒来一次，20000 次的上限折合约 4 秒，到点打的是 `FIFO underflow timeout`，返回的是 `-ETIMEDOUT`，外层还有按传输量折算的总超时兜底，下限给的是 1000 毫秒。这一次传输失败转成的是读块失败，`mmc_bread` 返回了 0（第 558 到 560 行），上层拿到的是一个块都没读到。

咱们走到终点，把交接的三样东西各数一遍。接到的是一块总线侧就绪的现场：MMC 设备类里的设备绑好了驱动，主机寄存器在探测时就配好了，计时一侧沿用[早期串口和计时器：第一行日志、延时与超时靠什么](16-early-uart-and-timer.md)那一篇的成果，`get_timer` 提供的是毫秒读数，协议层的 1 秒超时和主机的 500 毫秒忙线等待靠的都是它。

笔者数了一遍，改动的寄存器都在 dw_mmc 控制器（`drivers/mmc/dw_mmc.c` 里的主机驱动）里，上电、复位、分频、中断掩码、DMA 各占的是一组。卡的那一侧，CMD0 把卡复位到了待命态，ACMD41 或 CMD1 让卡把 OCR 的忙位点亮进入就绪，CMD2、CMD3、CMD9 问出的是身份与容量。软件侧的状态是三份，`struct mmc` 里的 `ocr`、`cid`、`rca`、`has_init` 是一份，块描述符里的块长和扇区数是一份，驱动模型里 MMC 设备与块设备的父子关系又算一份。留给下一段的是一块能用 `blk_dread` 按块读的介质，SPL 拿它读的是下一级镜像，镜像解析归下一编的装载篇目。正常阶段环境变量的存储也落在这块介质上，配置写在了 `CONFIG_ENV_IS_IN_MMC=y`（`configs/rock_defconfig` 第 45 行）上。

本篇只看了源码，构建是没做的。OCR 忙位的语义出自 SD 与 eMMC 规范，源码留下的只有第 783 行的一句注释，笔者把它列为待核。下面几件笔者没能核到，咱们可以自己顺着查：

- rk3188 的设备树不在工作副本里，这个提交用 `OF_UPSTREAM` 从上游内核树取 dts，板上 SD 卡座与 eMMC 节点的兼容名、总线宽度、频率上限都没核到。
- `CONFIG_SPL_MMC` 在这块板上的生效路径没核到，defconfig 里没有这一行，笔者只核到 SPL 里 `SPL_LOAD_IMAGE_METHOD("MMC1", ...)` 的注册在 `common/spl/spl_mmc.c` 第 514 到 516 行。
- 卡的电源初始化走 regulator 接口的分支没有展开，`CONFIG_DM_PMIC=y` 和 `CONFIG_DM_REGULATOR_FIXED=y` 与它的衔接没有核对。
- IDDMA 描述符链的构造（`dwmci_prepare_data`、`dwmci_init_dma`）没有逐行展开，只核到 64 位与 32 位两套描述符的选择。
- SD 卡与 eMMC 的高速模式切换在 `mmc_startup` 里被调用，内部没有展开。
- 初始化时钟流在控制器硬件里由谁补足，笔者没有证据，正文只写了软件这一层没有显式发。

下一篇咱们读的是[板级代码和设备树：启动程序怎么知道板上有什么](19-board-code-and-device-tree.md)，设备的来源与绑定的机制，就是它接手的问题。
