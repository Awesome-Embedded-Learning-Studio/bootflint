---
title: "33 · 交接约定从哪里查：寄存器、执行权限、地址映射与内存归属"
description: "跟着 U-Boot 的两份 `boot_jump_linux` 看 32 位与 arm64 各摆什么寄存器、怎么降异常级、怎么清现场，再跟 MCUboot 的 `do_boot` 看向量表、MSP 与 VTOR，读完能说出两条腿交接时各交了什么。"
chapter: 5
order: 33
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - u-boot
  - bootm
  - atags
---

# 交接约定从哪里查：寄存器、执行权限、地址映射与内存归属

写到了本篇，咱们已经跟着两个项目把镜像的识别、装载与验证走完了，上一篇咱们停在[从信任的起点逐段验证，以及为什么还要记录实际启动的内容](../06-choosing-an-image/32-chain-of-trust-and-boot-record.md)的那一篇里，验证与启动记录在那边收了尾，验完的镜像交到谁手里这件事留给了本篇。本篇假设咱们会 C 的基本语法，也把前面几篇读过了，不要求咱们写过 U-Boot 的板级配置，交接约定的四个维度，寄存器、执行权限、地址映射与内存归属，咱们就在本篇把它们补齐。

本篇读的还是两个项目，MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，它底下要配的移植层由平台来写，咱们取的提交是 `e78d55046bc3`，交接的本体在它的 Zephyr 移植层里，而 Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面。U-Boot 的提交是 `40bafcab3bea`，它按 `CONFIG_ARM64` 分成了两份 `boot_jump_linux`，而这就是执行交接跳转的函数，跳进内核的那一下由它完成，ARM64 的一份在第 257 到 295 行，32 位的另一份在第 300 到 359 行，两份都在 `arch/arm/lib/bootm.c` 的文件里，行号全部对着两份工作副本各自的提交，本篇只看了源码，构建咱们没有做过，交接的流程也没有运行过。路线咱们摆在前头，U-Boot 的路从 `bootm`（U-Boot 启动内核的命令）的 GO 状态走到内核入口的调用，MCUboot 的路从验证成功的回答 `boot_rsp` 走到跳进应用的复位向量。

## 32 位 ARM 摆的三个寄存器

进场的一步发生在 `bootm` 状态机里，它底下是一个按状态位推进的状态机。GO 状态的分发咱们在 `boot/bootm.c` 第 1337 到 1343 行看到，跳以前由 `bootm_imagemap_cleanup` 把镜像装载时记下的存储映射释放掉（第 1339 到 1340 行），然后 `boot_selected_os` 按镜像的 OS 类型查表，拿到体系相关的 `do_bootm_linux`，它的位置在 `arch/arm/lib/bootm.c` 第 377 到 398 行。而它按 flag 分三路，参数准备走 `BOOTM_STATE_OS_PREP` 的分支，跳转走 `BOOTM_STATE_OS_GO` 或者假跑的 `BOOTM_STATE_OS_FAKE_GO`，两个位都没置的时候就顺序做完两件事，那是 `bootm` 不分子命令一次跑完的老路径。

`boot_jump_linux` 在非 `CONFIG_ARM64` 的时候编译，也就是第 296 行 `#else` 的那一半，它把入口地址 `images->ep` 转成了函数指针，原型的形状写在第 304 行，三个位置对应的寄存器是 r0、r1、r2，交接约定就长在函数指针的原型里，咱们对着原型就能把约定读出来。Cortex-M 一类的核由 `CONFIG_CPU_V7M_V8M` 开门，它只认 Thumb 指令集的代码，所以第 307 到 310 行把入口地址按位或上了 1，最低位的 1 就标记着按 Thumb 执行。机器编号咱们从 `gd->bd->bi_arch_number` 取默认值（第 302 行），它是板子注册进系统的编号，内核靠它认出跑的是哪块板。

```c
	s = env_get("machid");
	if (s) {
		if (strict_strtoul(s, 16, &machid) < 0) {
			debug("strict_strtoul failed!\n");
			return;
		}
		printf("Using machid 0x%lx from environment\n", machid);
	}

	debug("## Transferring control to Linux (at address %08lx)" \
		"...\n", (ulong) kernel_entry);
	bootstage_mark(BOOTSTAGE_ID_RUN_OS);
	bootm_final(flag);
	cleanup_before_linux();

	if (CONFIG_IS_ENABLED(OF_LIBFDT) && images->ft_len)
		r2 = (unsigned long)images->ft_addr;
	else
		r2 = gd->bd->bi_boot_params;

	if (flag & BOOTM_STATE_OS_FAKE_GO)
		return;
```

这一段的动作咱们按顺序数。环境变量 `machid` 的覆盖也在这段里（第 318 到 325 行），有值的时候就按十六进制重读机器编号，解析失败就直接返回不跳了。接着 `bootm_final(flag)` 打出交接的横幅并停设备（第 330 行，本体咱们留到清理的小节再说），跟着的 `cleanup_before_linux()` 在第 331 行干的活是关中断、关缓存。

参数块的地址 r2 是第 333 到 336 行的二选一，咱们把两种来源分开看。编译了 `CONFIG_OF_LIBFDT` 且镜像带着设备树（device tree，U-Boot 代码里叫 FDT）的时候，r2 用的就是 `images->ft_addr`，不然退回板级早填好的 `gd->bd->bi_boot_params`，ATAGS 是 32 位 ARM 内核吃参数的老式链表，写在板级结构指定的那个地址上。假跑的收尾在第 338 到 339 行，打印与清理都做了，但是不真跳。

```c
#ifdef CONFIG_ARMV7_NONSEC
	if (armv7_boot_nonsec())
		armv7_init_nonsec();
#endif

#ifdef CONFIG_BOOTM_OPTEE
	if (boot_jump_via_optee)
		boot_jump_linux_via_optee(kernel_entry, machid, r2, boot_jump_via_optee_addr);
#endif

#ifdef CONFIG_ARMV7_NONSEC
	if (armv7_boot_nonsec()) {
		secure_ram_addr(_do_nonsec_entry)(kernel_entry, 0, machid, r2);
	} else
#endif
	{
		kernel_entry(0, machid, r2);
	}
}
```

真正的跳转咱们分三路数。开着 `CONFIG_ARMV7_NONSEC` 且 `armv7_boot_nonsec()` 为真的时候，第 343 行的 `armv7_init_nonsec()` 做的是安全世界这一侧的准备，安全扩展指的是芯片把世界分成安全与不安全两半的那套硬件，它查了安全扩展的在位，布好了 GIC，GIC 是两个世界各摆一份的通用中断控制器，搬好了安全区，安全区是安全世界专用的内存，它的本体在 `arch/arm/cpu/armv7/virt-v7.c` 第 89 行起，咱们只报位置。交接本身改走第 353 行的 `secure_ram_addr(_do_nonsec_entry)(kernel_entry, 0, machid, r2)`，监视模式下的切换由它做完，监视模式是两个世界来回切换要经过的那个模式，切换把内核带进了非安全态，也就是普通的那一半世界，汇编入口排在 `arch/arm/cpu/armv7/nonsec_virt.S` 的第 106 到 112 行。

OPTEE 的一路咱们看第 348 行，开着 `CONFIG_BOOTM_OPTEE` 且选中 TEE 的时候，交接改由 OPTEE 的路径接手，OPTEE 是跑在安全世界里的可信执行环境，TEE 指的就是可信执行环境这一类，参数还是原来的四样。而剩下的默认一路最朴素，第 357 行的 `kernel_entry(0, machid, r2)` 就是终点，r0 传了固定的 0，机器编号进了 r1，参数块的地址进了 r2，这个调用按设计是不返回的，函数到此就结束了。

至于 `armv7_boot_nonsec()` 的真假，咱们跟着环境变量 `bootm_boot_mode` 的值查（同文件第 213 到 225 行），字符串 `sec` 与 `nonsec` 就是它的两个档位，默认值出自第 203 到 210 行的 `armv7_boot_nonsec_default`，定义了 `CONFIG_ARMV7_BOOT_SEC_DEFAULT` 的时候默认走安全态，不然的话默认走非安全态。

## arm64 摆的 x0 与异常级降级

`boot_jump_linux` 的 ARM64 版整份包在 `#ifdef CONFIG_ARM64` 里，门开在第 256 行的编译开关上，入口原型的形状写在第 259 到 260 行，`(void *fdt_addr, void *res0, void *res1, void *res2)`，设备树地址占 x0，其余的三个保留填 0，arm64 的约定只用 x0 一个参数，咱们从原型就能读出约定的形状。交接前的广播与清理跟 32 位一样，`bootm_final` 与 `cleanup_before_linux` 的组合一样不缺（第 268 到 269 行），假跑的门在第 271 行把整个跳转块包住。

真跳的准备按序三步。`CONFIG_ARMV8_PSCI` 开着的时候 `armv8_setup_psci()` 给内核备好 PSCI 的入口（第 272 到 274 行），PSCI 是固件给内核的电源协作接口，开核关核的请求都走这一套，它的本体在 `arch/arm/cpu/armv8/cpu.c` 第 87 行起，咱们只报位置。然后 `do_nonsec_virt_switch()` 唤醒从核（主核之外的其余核）并关掉 D 缓存（第 275 行），它的本体落在 `arch/arm/lib/bootm.c` 的第 148 到 152 行，注释点明了切 EL2 以前要刷缓存。

剩下的就是降级的一步了。异常级是 ARM64 给执行权限分的层，EL1 到 EL3 的数字越大权限越高，U-Boot 要把自己降到内核期望的级再跳，`update_os_arch_secondary_cores` 在第 277 行按镜像的体系通知其余核，然后咱们看第 279 到 295 行的原文。

```c
#ifdef CONFIG_ARMV8_SWITCH_TO_EL1
		armv8_switch_to_el2((u64)images->ft_addr, 0, 0, 0,
				    (u64)switch_to_el1, ES_TO_AARCH64);
#else
		if ((IH_ARCH_DEFAULT == IH_ARCH_ARM64) &&
		    (images->os.arch == IH_ARCH_ARM))
			armv8_switch_to_el2(0, (u64)gd->bd->bi_arch_number,
					    (u64)images->ft_addr, 0,
					    (u64)images->ep,
					    ES_TO_AARCH32);
		else
			armv8_switch_to_el2((u64)images->ft_addr, 0, 0, 0,
					    images->ep,
					    ES_TO_AARCH64);
#endif
	}
}
```

EL 的切换本体二选一，咱们把两半分开说。配了 `CONFIG_ARMV8_SWITCH_TO_EL1` 的时候，`armv8_switch_to_el2` 的落点换成了 `switch_to_el1` 这个 C 函数（第 280 到 281 行），再由它把 `armv8_switch_to_el1` 调进内核（`arch/arm/lib/bootm.c` 的第 238 到 252 行），函数体还按 AArch64 与 AArch32 分了两种摆法。没配的时候直接 `armv8_switch_to_el2`，参数按目标内核的体系摆，AArch64 内核吃的是 `(ft_addr, 0, 0, 0, ep, ES_TO_AARCH64)` 这一组，设备树的地址由 x0 拿走，x1 到 x3 填了 0。

机器编号的老概念在纯 64 位路径上消失了，咱们看到它只有跨体系启动的时候才回来。64 位 U-Boot 启 32 位内核的分支也留着（第 283 到 288 行），判定的写法是 `IH_ARCH_DEFAULT == IH_ARCH_ARM64 && images->os.arch == IH_ARCH_ARM`，通过的时候摆法换成 `(0, bi_arch_number, ft_addr, 0, ep, ES_TO_AARCH32)`，机器编号与设备树地址改落 x1 与 x2 的位置，入口按 `ES_TO_AARCH32` 的标记切到 AArch32。

## 降级动作在汇编里的本体

上一节的调用最终落到 `arch/arm/cpu/armv8/transition.S` 里，`armv8_switch_to_el2` 排在第 18 到 41 行的位置，编译上不带条件的开关，咱们看它的原文。

```asm
.pushsection .text.armv8_switch_to_el2, "ax"
ENTRY(armv8_switch_to_el2)
	bl	armv8_switch_to_el2_prep
	nop
	switch_el x6, 1f, 0f, 0f
0:
	cmp x5, #ES_TO_AARCH64
	b.eq 2f
	/*
	 * When loading 32-bit kernel, it will jump
	 * to secure firmware again, and never return.
	 */
	bl armv8_el2_to_aarch32
2:
	/*
	 * x4 is kernel entry point or switch_to_el1
	 * if CONFIG_ARMV8_SWITCH_TO_EL1 is defined.
         * When running in EL2 now, jump to the
	 * address saved in x4.
	 */
	br x4
1:	armv8_switch_to_el2_m x4, x5, x6
ENDPROC(armv8_switch_to_el2)
.popsection
```

咱们把汇编的开头看一眼，它用 `switch_el` 查当前的异常级（第 22 行），分支标签 `1f, 0f, 0f` 对应的是 EL3、EL2、EL1 三种位置。已经在 EL2 的路径上，32 位内核由第 30 行的 `armv8_el2_to_aarch32` 换执行状态，本提交给它的弱定义是空的 `ret`（第 55 到 59 行），平台拿自己的实现覆盖它，收尾的 `br x4` 直接跳入口，注释把 x4 的内容说明成了内核入口或者 `switch_to_el1`。

当前处在 EL3 这个最高级的时候，走的是宏 `armv8_switch_to_el2_m x4, x5, x6`（第 39 行），完整的降级与跳转都由宏做了，已经在 EL2 或 EL1 的时候，走的是上一段讲过的 `0` 标签那半边，收尾的 `br x4` 直接跳进入口。宏的本体没有采到，`transition.S` 第 10 行 include 了 `<asm/macro.h>`，咱们推定它在那个头文件里。寄存器的分工咱们数一遍，x4 的位置放入口，x5 的位置放目标体系（`ES_TO_AARCH64` 或者 `ES_TO_AARCH32` 的二选一），x6 的位置暂存当前的级。

`armv8_switch_to_el1` 的本体在第 43 到 53 行，咱们看结构，它与 `armv8_switch_to_el2` 的结构同构，已经在 EL1 的时候就 `br x4`，否则走的是宏 `armv8_switch_to_el1_m`。降级的跳以前栈与参数块都没有安排，随寄存器带过去的只有上一步摆好的参数，两条 `boot_jump_linux` 都收在不返回的调用上，交接按约定是不回来的。

## 跳转以前的清理分两层

清理咱们分两层说。设备的一层由 `bootm_final` 管（`boot/bootm.c` 第 1442 到 1464 行），它打出 `Starting kernel ...` 的横幅，假跑的时候带上 `(fake run for tracing)` 的后缀（第 1444 到 1446 行），bootstage 把交接点记了下来（第 1448 行，bootstage 是 U-Boot 的耗时打点）。

然后 `board_quiesce_devices()` 让板级的设备静下来（第 1456 行），`dm_remove_devices_active()` 给挂了移除标记的驱动做收尾，比如停掉 DMA、放出内部的缓冲（第 1463 行）。设备的事办完才轮到处理器，咱们接着看处理器的那一层。

处理器的一层每体系一份，arm64 的版本在 `arch/arm/cpu/armv8/cpu.c` 第 37 到 72 行，开头是 `board_cleanup_before_linux()` 的板级钩子（第 46 行），跟在后面的 `disable_interrupts()`（第 48 行），往下的缓存处理咱们贴原文。

```c
	disable_interrupts();

	if (IS_ENABLED(CONFIG_CMO_BY_VA_ONLY)) {
		/*
		 * Disable D-cache.
		 */
		dcache_disable();
	} else {
		/*
		 * Turn off I-cache and invalidate it
		 */
		icache_disable();
		invalidate_icache_all();

		/*
		 * turn off D-cache
		 * dcache_disable() in turn flushes the d-cache and disables
		 * MMU
		 */
		dcache_disable();
		invalidate_dcache_all();
	}

	return 0;
}
```

咱们把默认的一路读一遍，它把 I 缓存关并作废了，D 缓存也关并刷掉了，最后的作废落在全量的 D 缓存上，`dcache_disable()` 的注释点明了它内部连带把 MMU 关掉（第 62 到 66 行）。配了 `CONFIG_CMO_BY_VA_ONLY` 的另一路只关 D 缓存（第 50 到 54 行）。arm64 的清理不碰栈与内存的内容，只清执行的痕迹，内存的归属从这里起交给内核，内核接手以后按自己的方式重新建页表。

armv7 的版本咱们也看一眼，它在 `arch/arm/cpu/armv7/cpu.c` 的第 81 到 84 行，它的全部就是四行，转发给了第 27 行起的 `cleanup_before_linux_select(CBL_ALL)`。

armv7m 的版本咱们接着看，它在 `arch/arm/cpu/armv7m/cpu.c` 的第 16 到 48 行，是 Cortex-M 的对应物，没编 bootm 的时候就直接返回 0（第 22 到 23 行），接下来它把中断关了，把 D 缓存关并刷了，再把 D 缓存作废了，I 缓存也关并作废了。注释特意说明了 MPU 不能关，因为 U-Boot 自己可能跑在不可执行的 SDRAM 里（第 32 到 38 行），M 类没有可关的 MMU，这里就是 M 类与 A 类在交接清理上的分界。

## 参数块与约定文字的查法

参数准备的两条路互斥，门在 `arch/arm/lib/bootm.c` 的 `boot_prep_linux` 第 162 行。编译了 `CONFIG_OF_LIBFDT`、开了 `CONFIG_LMB` 且镜像带设备树的时候走 `image_setup_linux`（调用在第 164 行，本体在 `boot/image.c` 的一侧，讲镜像匹配检查的那一篇采过的范围），咱们看到的失败路是 panic（第 165 到 166 行），panic 的内容是 `FDT creation failed!`。

另一条路咱们也看了，它是 ATAGS 的链表，开关宏 `BOOTM_ENABLE_TAGS` 由 `CONFIG_SUPPORT_PASSING_ATAGS` 翻译而来（`arch/arm/include/asm/bootm.h` 第 11 到 15 行），为 0 的时候整段分支不进编译。链表的起点是 `arch/arm/lib/bootm.c` 的 `setup_start_tag`（第 45 到 57 行），它在 `gd->bd->bi_boot_params` 指的地址写下第一项 `ATAG_CORE`，同文件的第 47 行把全局指针 `params` 指到了参数块的起点。

命令行、内存、initrd（内核初始内存盘）、序列号、版本号各项按 `BOOTM_ENABLE_*` 的开关逐个追加，装填函数排在 `arch/arm/lib/bootm.c` 的第 59 到 137 行的范围里，内存项把 `gd->dram[i]` 的起止写进链表（同文件第 67 到 68 行），`setup_end_tag` 写的 `ATAG_NONE` 在同文件的第 139 到 143 行收尾。`bi_arch_number` 与 `bi_boot_params` 是板级信息结构里相邻的两个字段（`include/asm-generic/u-boot.h` 第 60 到 61 行），头一个字段给 r1 用了，后面的字段给 r2 用，查交接约定的时候咱们查的就是它们。

约定文字的查法也分两半，U-Boot 仓内的查处在 `doc/arch/arm64.rst`。异常级的说明在第 16 到 22 行，文档的说法是 U-Boot 可以在任何异常级进场，固件的角色推荐 EL3，加载器的角色推荐 EL2，把 OS 交出去以前可以降到更低的级，正好对上前面的切换调用。FDT 放置的说明在第 29 到 33 行，讲了内核 4.2 以前要求 2MB 边界且与内核同段放置，4.2 以后的位置就随便放了。而 32 位 ARM 没有对应的本仓文档页，r0、r1、r2 的约定文字在 Linux 内核文档里，仓库不在咱们的工作副本，原文咱们没有核对过。

## MCUboot 的回答结构与 do_boot 的跳转

MCUboot 的一侧咱们从验证成功以后接起，`boot_go` 把选中的镜像装进 `boot_rsp` 回给移植层（`boot/zephyr/main.c` 第 363 到 365 行），回答结构在 `boot/bootutil/include/bootutil/bootutil.h` 的第 53 到 63 行，它的字段一共三样，镜像头的指针 `br_hdr`、flash 设备的编号 `br_flash_dev_id`、镜像在设备内的偏移 `br_image_off`。核心库只回答跳的是哪个镜像，怎么跳归移植层管，跳转的本体就是移植层 `boot/zephyr/arch/arm.c` 第 68 到 238 行的 `do_boot`。

它摆的交接物全在镜像开头的向量表里，向量表的用处就是让硬件从这里取栈指针与第一条指令的地址，咱们把结构看一眼。Cortex-M 的变体只有两个字（`boot/zephyr/arch/arm.c` 第 54 到 55 行的 `msp` 与 `reset`），A 类与 R 类的变体是八个字的完整表（第 56 到 64 行），应用镜像开头第 0 字是初始 MSP、第 1 字是复位向量的惯例，就落在 Cortex-M 的两个字上。

`vt` 指针声明成了静态（第 70 到 73 行），注释说明了它不能放栈上，为的是待会要改栈指针。地址的来源咱们分开看，摆出来是二选一的两路，`MCUBOOT_RAM_LOAD` 开着的时候取装载地址加头长（第 85 行），默认的一路取 flash 基址加槽偏移加头长（第 91 到 99 行），失败就以 `FIH_PANIC` 的方式挂死收场。

往下的清理咱们按顺序数。能停的系统定时器就停掉（第 102 到 104 行），USB 的 CDC 与 DFU 设备各自关掉，防的是它们在跳转跟前生出中断（第 106 到 125 行）。

咱们看默认值，`CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 是开的，走全量的清理，`cleanup_arm_interrupts()` 干的是关并确认全部中断（第 127 行），`CONFIG_BOOT_DISABLE_CACHES` 开着的时候刷并关 I、D 两套缓存（第 129 到 135 行），MPU 的配置也清掉，带栈限界寄存器的核把 PSPLIM 与 MSPLIM 清零（第 141 到 148 行），防它给应用强加栈溢出的判定，开关没开的时候退成一句 `irq_lock()`（第 150 到 152 行）。

再往下就是向量表与栈指针的交接（第 154 到 177 行），咱们贴原文。

```c
#ifdef CONFIG_BOOT_INTR_VEC_RELOC
#if defined(CONFIG_SW_VECTOR_RELAY)
	_vector_table_pointer = vt;
#ifdef CONFIG_CPU_CORTEX_M_HAS_VTOR
	SCB->VTOR = (uint32_t)__vector_relay_table;
#endif
#elif defined(CONFIG_CPU_CORTEX_M_HAS_VTOR)
	SCB->VTOR = (uint32_t)vt;
#endif /* CONFIG_SW_VECTOR_RELAY */
#else /* CONFIG_BOOT_INTR_VEC_RELOC */
#if defined(CONFIG_CPU_CORTEX_M_HAS_VTOR) && defined(CONFIG_SW_VECTOR_RELAY)
	_vector_table_pointer = _vector_start;
	SCB->VTOR = (uint32_t)__vector_relay_table;
#endif
#endif /* CONFIG_BOOT_INTR_VEC_RELOC */

#ifdef CONFIG_CPU_CORTEX_M
	__set_MSP(vt->msp);
#endif

#if CONFIG_MCUBOOT_CLEANUP_ARM_CORE
#ifdef CONFIG_CPU_CORTEX_M
	__set_CONTROL(0x00); /* application will configures core on its own */
	__ISB();
```

咱们把开关的两边都看一遍，开了 `CONFIG_BOOT_INTR_VEC_RELOC` 就把向量表偏移寄存器 `SCB->VTOR` 指到应用的向量表（第 161 行），带软件中继的核改指中继表并把 `vt` 挂进 `_vector_table_pointer`（第 155 到 159 行），中继表是给没有 VTOR 的核准备的软件代转，没开就保持自己的表不动（第 163 到 167 行）。

MSP 的改写没有运行时的条件，只在 Cortex-M 上编译（第 170 到 172 行的 `#ifdef CONFIG_CPU_CORTEX_M`），主栈指针从这里换成应用给的初值。CONTROL 的清零咱们也带上开关，它包在 `CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 与 Cortex-M 的两道编译开关里（第 176 行），完成清零的调用是 `__set_CONTROL(0x00)`，应用自己配自己的。

跳转分了两形，咱们把两形都看了。`CONFIG_MCUBOOT_CLEANUP_RAM` 开着的时候是一段内联汇编，把选中的 SRAM 区域清零再 `bx r0`（第 196 到 223 行，r0 装的是 `vt->reset`），清完以后的去向由 `CONFIG_MCUBOOT_INFINITE_LOOP_AFTER_RAM_CLEANUP` 管（第 214 到 216 行），它开着的时候 `b out` 就跳回 `out` 标签，清完的流程死循环在那里，不开的话才落到 `bx r0` 跳进应用。关掉 `CONFIG_MCUBOOT_CLEANUP_RAM` 的默认一路是第 227 行的 `((void (*)(void))vt->reset)()`，函数指针直接调进应用的复位向量，按设计它是不返回的。

Cortex-R 的变体走第 234 行的 `bx` 换指令集，本篇只报它的位置。而调用若真的返回，咱们看到的是打印 `Never should get here`，死循环在 `main.c` 的第 487 到 489 行等着，交接不返回的约定就有了兜底。

## 走不通的几处

OPTEE 与非安全态同开的组合咱们走不通，`CONFIG_BOOTM_OPTEE` 下装了 TEE 镜像，同时 `CONFIG_ARMV7_NONSEC` 开着且 `bootm_boot_mode` 选了 nonsec，代码走到的地方是 `arch/arm/lib/bootm.c` 的第 312 到 316 行，打出 `Cannot start OPTEE-OS from NS` 的提示以后直接返回，bootm 就提前结束了，起来的只有 U-Boot 自己，控制权留在 U-Boot 的命令行，问题出在配置的组合上，镜像本身是干净的。

环境变量 `machid` 设了非十六进制的坏值，`strict_strtoul` 返回的是负值（第 320 到 323 行），debug 打印一句以后就 return 了，跳的动作没有发生。屏幕上默认只有 debug 级的日志，现象是 bootm 无声地结束。debug 的打印与无声结束两句并不是前后接着发生的两件事。排障的时候咱们就查 `machid` 的值。

MCUboot 这边的情形咱们也看一下，`do_boot` 的跳转目标真的返回了（应用复位处理异常返回，或者跳进的不是有效镜像），`main.c` 第 485 到 489 行的状态回调报 `MCUBOOT_STATUS_BOOT_FAILED`，打印完了就进死循环，系统就停在 MCUboot 的死循环里。

## 终点与交接

两条腿的终点咱们并排放在这里，两条腿说的就是 U-Boot 与 MCUboot 交接的两条路线。U-Boot 的 32 位版走到第 357 行的 `kernel_entry(0, machid, r2)`，arm64 版走到第 280 到 292 行的 `armv8_switch_to_el2`，配了 `CONFIG_ARMV8_SWITCH_TO_EL1` 的时候经 `switch_to_el1` 走二段，汇编的 `br x4` 跳进内核，两条路的结局都是不返回。MCUboot 的 Zephyr 移植层走到 `arch/arm.c` 第 227 行的跳转，跳进应用的复位向量，Mynewt 的移植层走到 `boot/mynewt/src/main.c` 第 263 到 264 行的 `hal_system_start`，Mynewt 是一个带 MCUboot 移植层的实时操作系统，这个函数的本体在外部的仓库里。

交接时两边改的东西咱们数过了，U-Boot 干的是打横幅、记 bootstage 的点、停设备的活，中断关了，缓存关了，arm64 上连 MMU 也一起关了，寄存器按体系的约定摆，异常级按配置降到了位。MCUboot 干的是停定时器与 USB、关中断、刷关缓存、清 MPU、清栈限界的全套，MSP 改了，VTOR 的改写跟着配置走，CONTROL 清了，两边都不碰下一段的镜像内容，ATAGS 写进的是板级结构指定的参数区。

留给下一篇的素材咱们在源码里采好了，`do_boot` 的向量表结构（第 52 到 66 行）、MSP（第 171 行）、VTOR（第 154 到 168 行）与跳转（第 227 行）都对过行号，机制细节挪到讲 Cortex-M 向量表切换的那一篇里展开，Mynewt 移植层的约定落在外部的仓库那一侧，`hal_system_start` 在 Cortex-M 上怎么改 MSP 与 VTOR，本仓的副本里核不到，咱们只写到调用约定为止。

证据的等级咱们照实说，本篇只看了源码，构建的活没有干，QEMU 或开发板上的交接流程也没有运行过，真实的寄存器落点、降级前后的实际状态都没有运行证据。32 位 ARM 的约定原文在 Linux 内核文档里，仓库不在咱们的工作副本，而 arm64 那一半的查处在 U-Boot 自带的 `doc/arch/arm64.rst`，本篇已经对过了行号，EL 切换的宏本体推定在 `<asm/macro.h>`，没做成核对的剩下了内核文档原文与宏本体两样，列出来当作待验证的项目。

后面的机制细节，咱们挪到[Cortex-M 怎样切换向量表和栈，再进入应用的启动代码](34-cortex-m-jump-to-app.md)的那一篇里，从本篇采好的行号接着走。
