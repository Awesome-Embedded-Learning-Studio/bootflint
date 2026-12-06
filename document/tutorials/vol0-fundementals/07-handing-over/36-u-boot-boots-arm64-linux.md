---
title: "36 · U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传"
description: "跟着 booti 命令在 arm64 上走完一条交接路，读完能说出设备树、内核参数与 initrd 各自从哪里来、写进哪里，跳内核那一刻寄存器里摆的是什么。"
chapter: 7
order: 36
platform: u-boot
difficulty: advanced
language: c
tags:
  - u-boot
  - arm64
  - device-tree
  - initrd
---

# U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传

上一篇收在实时操作系统（RTOS）接手以后的那一跳，[RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了](35-rtos-first-task.md)的那一篇里，咱们看到的终点是异常返回，main 线程的栈被弹了出来，用户的 `main()` 从此开跑。本篇换回启动程序（bootloader）的一侧，咱们要读的是更常见的一条路，U-Boot 把 ARM64 的 Linux 内核带起来。

本篇假设咱们会 C 的基本语法，从复位一路走到装载镜像的几篇咱们都走下来了。汇编咱们只用到取数与跳转两下，读到 `br x4` 的时候笔者会把每一步摆出来，不要求咱们写过 arm64 的汇编。手边要有的是三样东西，内核 Image 已经送进内存了（咱们用 `load`、`tftp` 或 bootflow 都行，bootflow 讲的是 U-Boot 自己挑启动项来装的那套机制，装载本身的活儿不归本篇），一颗设备树（device tree）编译出来的 DTB，外加的是环境变量 `bootargs`。

咱们本篇读的项目是 U-Boot，它是嵌入式板子上的常用启动程序，Linux 内核常常就是由它带起来的。取的提交是 `40bafcab3bea`，用的配置是 `qemu_arm64_defconfig`，板子是 QEMU 模拟出来的 `virt` 机器。主路径从 `do_booti()` 走到 `arch/arm/cpu/armv8/transition.S` 第 38 行的 `br x4`，行号全都是对着这个提交数的。本篇只看了源码，构建与运行笔者都没做，引文与行号也是对着工作副本现核出来的。

## 手边要有什么，booti 的参数怎么进来

家底是咱们数出来的。内核 Image、initrd（内存盘的名字，也就是篇名里的早期文件系统，要是给了的话）与 DTB 在 `booti` 开跑的时候都已经在内存里了，QEMU 的 `virt` 板上那颗 DTB 是 QEMU 自己摆在 RAM 开头的，摆放的位置笔者对着 `board/emulation/qemu-arm/qemu-arm.c` 第 152 到 158 行的 `board_fdt_blob_setup()` 核过，命令行参数住的地方是环境变量 `bootargs`，U-Boot 自己的缓存还开着（同文件第 160 到 164 行的 `enable_caches()`）。

咱们要找的入口是 `do_booti()`，它的登记在 `cmd/booti.c` 第 112 行，`U_BOOT_CMD` 的登记占的是第 175 到 178 行，帮助文本在第 157 到 173 行交代了用法。命令行的三个参数按次序填进了 `struct bootm_info`，对应的代码在第 122 到 127 行，填的是内核地址、initrd 的说明与设备树的地址。第二个参数写 `-` 的意思是这颗内核不用 initrd，但设备树还得占住它的位置，帮助文本在第 167 到 172 行把这一层写明白了。

配置这层有个容易误会的地方，`qemu_arm64_defconfig` 里找不到 `CONFIG_CMD_BOOTI` 的踪影，`booti` 能进镜像靠的是 `cmd/Kconfig` 第 406 到 412 行的默认值。`CMD_BOOTI` 的条件是 `ARM64` 或 `RISCV` 或 `SANDBOX`，外加的是 `LMB`（前面讲过的那本内存登记簿），满足的时候 `default y` 就生效了，`LIB_BOOTI` 与 `LIB_BOOTM` 也被它在第 411 到 412 行顺带选中了。板子的 64 位身份来自 `arch/arm/mach-qemu/Kconfig` 第 17 到 20 行，那里的 `TARGET_QEMU_ARM_64BIT` 挑中了 `ARM64`。咱们没有跑过 defconfig 生成 `.config` 再逐项核对（工作副本是不能构建的），配置的说法都停在 Kconfig 的默认值上，不会被咱们写成已验证编进镜像。

两轮的分工是本篇要跟着走的骨架。`do_booti()` 把参数安顿好了以后，调的就是 `booti_start()`（第 132 行），那是第一轮的事，第二轮要跑的是下面的清单。咱们把清单贴出来。

```c
	/*
	 * We are doing the BOOTM_STATE_LOADOS state ourselves, so must
	 * disable interrupts ourselves
	 */
	bootm_disable_interrupts();

	images.os.os = IH_OS_LINUX;
	if (IS_ENABLED(CONFIG_RISCV_SMODE))
		images.os.arch = IH_ARCH_RISCV;
	else if (IS_ENABLED(CONFIG_ARM64))
		images.os.arch = IH_ARCH_ARM64;

	states = BOOTM_STATE_MEASURE | BOOTM_STATE_OS_PREP |
		BOOTM_STATE_OS_FAKE_GO | BOOTM_STATE_OS_GO;
	if (IS_ENABLED(CONFIG_SYS_BOOT_RAMDISK_HIGH))
		states |= BOOTM_STATE_RAMDISK;

	ret = bootm_run_states(&bmi, states);

	return ret;
}
```

清单里的活儿咱们逐位认一遍。`bootm_disable_interrupts()` 是在第 139 行被调到的，它的本体在 `boot/bootm.c` 第 936 到 952 行里，关中断之外还把网络栈停了。记在第 141 到 145 行的是 OS 的类型与体系，`qemu_arm64` 走的分支是 `CONFIG_ARM64`，落进去的名字是 `IH_ARCH_ARM64`，states 的位则在第 147 到 150 行拼好了。对照的另一边是 `bootm` 命令，它的 states 在 `bootm_run()`（`boot/bootm.c` 第 1377 到 1382 行）里多出 START、FINDOS、PRE_LOAD、FINDOTHER、LOADOS 五个状态，`booti` 把前半程都拿回自己手里做了：LOADOS 的搬运它自己做（`cmd/booti.c` 第 81 到 90 行），FINDOTHER 也是自己做的（`cmd/booti.c` 第 101 到 107 行调的是 `bootm_find_images`），所以 `boot/bootm.c` 第 1274 到 1277 行那个 `BOOTM_STATE_FDT` 分支它走不到，设备树的重定位挪到了 OS_PREP 里去发生（下面咱们接着追）。

状态位的名字集齐在 `include/image.h` 第 420 到 430 行，全局的镜像描述块 `images` 定义在 `boot/bootm.c` 第 52 行，驱动整个清单的函数 `bootm_run_states()` 占的是同文件第 1208 到 1361 行。有两个位咱们得单独交代，`BOOTM_STATE_RAMDISK` 在清单里是靠 `CONFIG_SYS_BOOT_RAMDISK_HIGH` 撑着的，依据是 `boot/Kconfig` 第 1269 到 1272 行的 `def_bool y`。在这块板上空转的位是 `BOOTM_STATE_MEASURE`，因为第 1245 行的条件读的是 `CONFIG_MEASURED_BOOT`，而 `qemu_arm64_defconfig` 里是没有它的。清单里还有一位是空转的，FAKE_GO 的活儿包在 `CONFIG_TRACE` 里面，而这块板是没有开它的，后面讲 OS_GO 的时候咱们还要回到这层。`CONFIG_RISCV_SMODE` 与 `CONFIG_ARM64` 都没开的板子上，`images.os.arch` 保持的就是 0，那是 `booti_start` 清零之后的值。

## 第一轮把内核搬进该在的位置

第一轮干活的是 `booti_start()`，函数整体占的是 `cmd/booti.c` 第 23 到 110 行，咱们把它的开场看一遍。它开头第 38 行把 `BOOTM_STATE_START` 交给 `bootm_run_states()` 走了一遍 `bootm_start()`（`boot/bootm.c` 第 278 到 295 行），全局的 `images` 在第 287 行整块清了零，`verify` 环境变量在第 288 行被读了进来，状态记成的是 START。清完零的 `images` 就是后面所有信息往里放的地方。

压缩内核的判断占着第 51 到 75 行，`image_decomp_type()` 认的是头两个字节，认出了 gz、bz2、lzma、lz4 一类的话，就从环境变量 `kernel_comp_addr_r` 与 `kernel_comp_size` 指的位置解压了再搬回装载地址。平铺的 Image 认不出压缩类型，这一段它整个跳了过去。两个失败出口咱们也记一下，环境变量缺了一个就打 `kernel_comp_addr_r or kernel_comp_size is not provided!`（第 55 到 58 行），给的地址落到 DRAM 外的报错在第 59 到 62 行。

`booti_start()` 在第 77 行把 `booti_setup()` 调了起来，咱们跟着看它的本体（在 `arch/arm/lib/image.c` 第 38 到 79 行），`CONFIG_CMD_BOOTI` 经 `select LIB_BOOTI` 把这个文件带了进来。arm64 内核 Image 的头是固定布局，魔数在偏移 56 的地方，四个字节按小端读出来的就是 “ARMd”，它在内存里的字节次序是 0x41 0x52 0x4d 0x64，对不上的话就打 `Bad Linux ARM64 Image magic!` 返回 1（第 42 到 45 行）。头里的 `image_size` 是内核的真实尺寸，`text_offset` 是内核相对 2MB 对齐基址的偏移，老格式的内核里这俩字段信不得（Linux 的提交 `a2c1d73b94ed` 以前的都算老，注释在第 48 到 51 行交代的就是它），回退的值是 16MiB 加 `0x80000`。

放哪里的决定在第 63 到 74 行做出，`flags` 的 bit3 置了位的话，内核可以被放到任何 2MB 对齐的位置，基址用的是装载地址减去 `text_offset`，没置位的话就回到 `gd->dram[0].start` 也就是第一根 DRAM 的起点，算出来的最终目标 `ALIGN(dst, SZ_2M) + text_offset` 落在第 74 行。`force_reloc` 这个参数 `booti` 固定传的是 false（`cmd/booti.c` 第 77 行的第四个实参），所以 bit3 没置位的内核一定被搬。重定位与登记的几行咱们贴出来。

```c
	ret = booti_setup(ld, &relocated_addr, &image_size, false);
	if (ret)
		return 1;

	/* Handle BOOTM_STATE_LOADOS */
	if (relocated_addr != ld) {
		printf("Moving Image from 0x%lx to 0x%lx, end=0x%lx\n", ld,
		       relocated_addr, relocated_addr + image_size);
		memmove((void *)relocated_addr, (void *)ld, image_size);
	}

	images->ep = relocated_addr;
	images->os.start = relocated_addr;
	images->os.end = relocated_addr + image_size;
```

`booti_setup()` 算出来的目标不等于装载地址的话，整颗内核就被 `memmove` 过去了，咱们在屏幕上看到的是 `Moving Image ...`（第 82 到 86 行），入口、起址、末址分别记进了 `images->ep`、`images->os.start`、`images->os.end`（第 88 到 90 行）。第 92 到 99 行拿 `lmb_alloc_mem()`（它的本体在 `lib/lmb.c` 第 764 行起）把这段内存登记进了 LMB，LMB 是 U-Boot 用来管内存分配的结构，登记过的地方后面就不会分给设备树与 initrd 了，登记失败打的是 `Failed to allocate memory for the image at ...`。

`gd->dram[0]` 的值不是凭空来的，咱们查它的来路，它来自板子的 `dram_init_banksize()`，QEMU 板上的实现在 `board/emulation/qemu-arm/qemu-arm.c` 第 145 到 150 行，从 QEMU 传来的 DTB 里读出的是内存条目（`fdtdec_setup_memory_banksize()`）。`booti_setup()` 失败的话 `booti_start` 在第 78 到 79 行就返回 1 了，`do_booti` 在第 132 到 133 行把它接住了，命令收场的方式是回到 U-Boot 的提示符。

## initrd 与设备树在两轮之间认下地址

initrd 与设备树的地址是在 `bootm_find_images()` 里认下的，`booti` 调它的位置在 `cmd/booti.c` 第 101 到 107 行，那是两轮之间的活儿，相当于把 `BOOTM_STATE_FINDOTHER` 补做了。函数整体的落点是 `boot/bootm.c` 第 523 到 594 行，咱们要看的是它的两个半边，前半找的是 initrd，后半找的是设备树。

initrd 的门路有三条，咱们对着代码数。第二个参数是单个 `-` 的话就明确跳过（`boot/image-board.c` 第 470 到 477 行），给了地址的话就进第 478 到 486 行的 `select_ramdisk()`，它的本体在同文件第 302 行起，认得 FIT 的说明串（FIT 是一种打包格式的名字，U-Boot 用它装的是镜像与配置），也认得裸地址加 `:size` 的原始 initrd 写法，细节归讲 FIT 的那一篇。什么都没给的话就没有 initrd（第 498 到 505 行），`rd_start` 与 `rd_end` 保持的是入口处清好的 0（第 467 到 468 行）。找到了就填进 `images.rd_start` 与 `images.rd_end`，内容坏掉的话打的是 `Ramdisk image is corrupt or invalid` 返回 1（`boot/bootm.c` 第 546 到 549 行），initrd 与刚登记过的内核区间重叠的话，拦下它们的是 `check_overlap()`。

设备树一侧的路子是同构的，给足了第三参数就走 `select_fdt()`（`boot/image-fdt.c` 第 533 到 542 行，它的本体在同文件第 367 行起），没给的话就走后面的 legacy 与 Android 分支去认，全都认不出来的话就落到 `no_fdt` 收场。`boot_get_fdt()` 把结果写进的是 `images.ft_addr` 与 `images.ft_len`，第 571 到 572 行还把设备树的地址顺手写进了环境变量 `fdtaddr`，`fdt` 命令查看时用的就是它。收尾的几行咱们贴出来，`no_fdt` 的出口就在里面。

```c
	} else {
		debug("## No Flattened Device Tree\n");
		goto no_fdt;
	}

	*of_flat_tree = fdt_blob;
	*of_size = fdt_totalsize(fdt_blob);
	debug("   of_flat_tree at 0x%08lx size 0x%08lx\n",
	      (ulong)*of_flat_tree, *of_size);

	return 0;

no_fdt:
	debug("Continuing to boot without FDT\n");
	return 0;
error:
	return 1;
}
```

没有设备树的情形是走 `no_fdt` 出口的，它返回的是 0（第 621 到 623 行），`images.ft_addr` 保持的是 NULL，`ft_len` 保持的是 0（入口在第 530 到 531 行清的零），boot 就带着空的设备树描述往下走了，真正的报错推迟到了 `boot_prep_linux` 的 `panic`（下面一节咱们就到那里）。头内容坏掉才是返回非零的路，`boot/bootm.c` 第 562 行打出的 `Could not find a valid device tree` 就是在这样的路上成立的。

`-` 这个占位符的意思咱们再说全一点，它的用法是“这颗内核不用 initrd，但设备树要占第三个参数的位置”，帮助文本在 `cmd/booti.c` 第 167 到 172 行写的也是同一层意思。第 559 行还有个细节是咱们要看的，传给 `boot_get_fdt()` 的体系值是 `IH_ARCH_DEFAULT`，arm64 下取的是 `IH_ARCH_ARM64`（`arch/arm/include/asm/u-boot.h` 第 27 到 31 行的宏）。`CONFIG_ANDROID_BOOT_IMAGE` 的分支（第 531 到 538 行）在 `qemu_arm64` 上没编，没编的原因是 defconfig 里没有它，装选择串的变量 `select` 用的就是命令的第二个参数。

## 第二轮从命令行替换走到 boot_prep_linux

第二轮从 `bootm_run_states()` 的后半开始（`boot/bootm.c` 第 1300 到 1343 行），OS_PREP 这一轮做的头一件事是命令行替换。在第 1305 行被调到的函数是 `fit_verity_apply_bootargs()`，函数体咱们没有展开，跟在第 1311 行后面的是 `bootm_process_cmdline_env()`（它的本体在第 1079 到 1119 行），`qemu_arm64` 的 defconfig 里没有的是 `CONFIG_BOOTARGS_SUBST` 与 `CONFIG_SILENT_CONSOLE`，所以第 1090 到 1091 行的条件直接放它过了，环境变量 `bootargs` 是原样通过的。替换完的命令行在第 1317 行交给了 `boot_fn(BOOTM_STATE_OS_PREP, bmi)`。

`boot_fn` 是第 1283 行查出来的函数指针，咱们看它查表用的键，那是第 141 行记下的 `IH_OS_LINUX`，表项的位置是 `boot/bootm_os.c` 第 532 行，写的是 `[IH_OS_LINUX] = do_bootm_linux`，查不到的话第 1287 到 1293 行打的是 `ERROR: booting os ... is not supported`，那个分支 `booti` 是进不了的。OS_GO 到了以后（第 1338 行），走的也是 `boot_fn`，进的是同一个 `do_bootm_linux()`（`arch/arm/lib/bootm.c` 第 377 到 398 行），它按 flag 分流的路数是，OS_PREP 进的是 `boot_prep_linux()`，OS_GO 进的是 `boot_jump_linux()`。

PREP 的落点是 `boot_prep_linux()`（`arch/arm/lib/bootm.c` 第 158 行起），分三路走的是它，有设备树（`ft_len` 非 0）的话全交给 `image_setup_linux()`，没设备树但有 ATAGS 支持的话走老式的参数标签链（第 167 到 195 行，把命令行、内存、initrd 摆成一串 tag 给 arm32 的内核，细节本篇是不展开的），两样都没有的话就 `panic`。ATAGS 的路在 arm64 上永远不存在，`CONFIG_SUPPORT_PASSING_ATAGS` 的依赖写在 `arch/arm/Kconfig` 第 2262 到 2264 行，条件写的是 depends `!ARM64`，所以 `BOOTM_ENABLE_TAGS`（`arch/arm/include/asm/bootm.h` 第 11 到 15 行的宏）在 `qemu_arm64` 上恒为 0，剩下的路就只有 `panic` 了。咱们把它的收尾贴出来。

```c
	} else {
		panic("FDT and ATAGS support not compiled in\n");
	}

	board_prep_linux(images);
}
```

设备树路线里干活的函数是 `image_setup_linux()`（`boot/image-board.c` 第 913 到 947 行），它做的三件事是有次序的，头一件事是把 DTB 里的 memreserve 与 reserved-memory 区登记进 LMB（第 923 行，它的本体在 `boot/image-fdt.c` 第 136 到 198 行），接着的是把 DTB 本身重定位（第 934 到 938 行，下一节咱们看它），最后做的是内容修补（第 940 到 944 行调的是 `image_setup_libfdt`，它的细节也是下一节的）。返回非零的话 `boot_prep_linux` 直接 `panic`（第 164 到 166 行），`panic` 的输出是停机消息加重启，命令行是回不来的。第 160 行取的 `commandline` 只在 ATAGS 路线用得上，设备树路线的命令行是在 `fdt_chosen` 里取的。

## 内核参数写进 /chosen，设备树搬了家

修补的顺序在 `image_setup_libfdt()`（`boot/image-fdt.c` 第 650 到 786 行）里是固定的，咱们按它走的次序数，排在头一位的是根节点检查 `fdt_root`，它的本体在 `boot/fdt_support.c` 第 201 到 225 行里，顺手把环境变量 `serial#` 写成了 `serial-number` 属性，排在第二位的是 `/chosen` 的创建 `fdt_chosen`，排在第三位的是体系相关的修补 `arch_fixup_fdt`，它的弱符号默认实现是空的（`boot/image-fdt.c` 第 645 到 648 行）。排在第四位的是 OP-TEE 的节点搬运（OP-TEE 是一种跑在安全侧的可信操作系统），它在这块板上不发生（`qemu_arm64` 没开它的配置），排在第五位的是以太网的修补（第 699 行），排在第六位的是板级与系统级的 `ft_board_setup`、`ft_system_setup`（第 711 到 726 行，它们包在 `CONFIG_OF_BOARD_SETUP`、`CONFIG_OF_SYSTEM_SETUP` 的门里，defconfig 没开的就是这两项）。这些修补任何一步失败都走第 782 到 785 行的 err，打的是 ` - must RESET the board to recover.`，错误交回的就是上一节的 `panic`。

内核参数一路传下来的落点在 `fdt_chosen`（`boot/fdt_support.c` 第 337 行起），它用 `fdt_find_or_add_subnode()` 把 `/chosen` 节点找到了或者建了出来。kaslr-seed 的注入占的是第 360 到 363 行，开它的条件是 `CONFIG_DM_RNG`，`ARCH_QEMU` 给它的只是 imply（`arch/arm/Kconfig` 第 1106 行），而 defconfig 里是没有它的，所以注入不发生。写 `bootargs` 的几行咱们贴出来，篇名里的“内核参数”就是在这里交给内核的。

```c
	str = board_fdt_chosen_bootargs(fdt_get_property(fdt, nodeoffset,
							 "bootargs", NULL));

	if (str) {
		err = fdt_setprop(fdt, nodeoffset, "bootargs", str,
				  strlen(str) + 1);
		if (err < 0) {
			printf("WARNING: could not set bootargs %s.\n",
			       fdt_strerror(err));
			return err;
		}
	}
```

`board_fdt_chosen_bootargs()` 的身份是个弱符号（第 332 到 335 行），默认返回的是环境变量 `bootargs`，有内容就写进 `/chosen` 的 `bootargs` 属性，内核起来以后读命令行的地方就是它。第 390 到 396 行还写的属性是 `u-boot,version`。initrd 的落点在 `fdt_initrd()`（`boot/fdt_support.c` 第 227 到 285 行），initrd 的起止相等（没有 initrd）的话它直接返回（第 235 到 236 行），有的话头一步是给这段区间补一条 memreserve（第 257 行），再按根节点 `#address-cells` 的宽度把 `linux,initrd-start` 与 `linux,initrd-end` 两个属性写进 `/chosen`（第 263 到 282 行），咱们数到的是，内核找 initrd 读的就是这俩属性。

设备树自己的搬家发生在 `boot_relocate_fdt()`（`boot/image-fdt.c` 第 216 到 354 行），咱们读它的 doc 注释，意图写的是在 bootmap 里挑一块能把树搬过去的地方，尺寸加的是 `CONFIG_SYS_FDT_PAD` 的余量（第 239 行）。环境变量 `fdt_high` 设成全 1 的话树就留在原地不动（第 246 到 264 行的判断管的是原地不动，函数还打出了一段长长的警告），不然的话就是从 DRAM bank 里拿 `lmb_alloc_mem` 按对齐 0x1000 挑最高的空位（第 278 到 315 行），挑不到的话打的是 `device tree - allocation error`。搬家用的是 `fdt_open_into()`（第 337 行），新的地址与尺寸写回的是 `*of_flat_tree` 与 `*of_size` 也就是 `images.ft_addr` 与 `images.ft_len`。修补完成以前 DTB 待的是旧地址，内核拿到的一定是搬完的新地址（后面 `boot_jump_linux` 用的 `images->ft_addr` 就是它）。

## 交接以前 U-Boot 替内核做的三件事

交接前的准备咱们按顺序数。`bootm_final()`（`boot/bootm.c` 第 1442 到 1464 行）打的是 `Starting kernel ...`（第 1444 行），落了 bootstage 的打点，停设备的事交给了 `board_quiesce_devices`（第 1456 行），带移除标记的驱动在第 1463 行被 `dm_remove_devices_active` 逐个卸掉了，DMA 类设备的收尾就在这一层。

清缓存的活儿是 `cleanup_before_linux()` 干的（`arch/arm/cpu/armv8/cpu.c` 第 37 到 72 行），它关了中断，把 I-cache 与 D-cache 关了又作废了一遍，`dcache_disable()` 顺带把 MMU 也关了（第 64 到 65 行的注释交代的就是它），`qemu_arm64` 没开的是 `CONFIG_CMO_BY_VA_ONLY`，走的是 else 分支。再往后干活的函数是 `do_nonsec_virt_switch()`（`arch/arm/lib/bootm.c` 第 147 到 153 行），它把其余的核心唤醒了（`smp_kick_all_cpus()`），再把 D-cache 关了一次，注释写的意图是 `flush cache before switching to EL2`。准备工作到这里就齐了，摆寄存器的 `boot_jump_linux()` 就上场了，arm64 的本体在 `arch/arm/lib/bootm.c` 第 256 到 295 行，咱们把整段贴出来。

```c
#ifdef CONFIG_ARM64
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
#ifdef CONFIG_ARMV8_PSCI
		armv8_setup_psci();
#endif
		do_nonsec_virt_switch();

		update_os_arch_secondary_cores(images->os.arch);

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

`kernel_entry` 这个局部指针（第 259 到 262 行）只给第 264 行的 debug 打印用，真正传下去的入口是 `images->ep`。FAKE_GO 的位在 `qemu_arm64` 的实交路径上不置位（`CONFIG_TRACE` 是没开的，这一点前面说过了），`if` 里面的代码是全部执行的。`CONFIG_ARMV8_PSCI` 是未开的，`armv8_setup_psci()` 不参与编译（`arch/arm/cpu/armv8/Kconfig` 第 152 到 153 行的它没有 default）。分支的走向咱们对着条件数，`CONFIG_ARMV8_SWITCH_TO_EL1` 未开走的是 `#else`，`IH_ARCH_DEFAULT` 是 `IH_ARCH_ARM64` 而 `images->os.arch` 在前面记下的是 `IH_ARCH_ARM64` 不是 `IH_ARCH_ARM`，所以第 283 到 284 行的条件不成立，走的是第 290 到 292 行的 `armv8_switch_to_el2((u64)images->ft_addr, 0, 0, 0, images->ep, ES_TO_AARCH64)`。

## br x4 这一下，控制权离开 U-Boot

真正的交接发生在汇编里，它的位置在 `arch/arm/cpu/armv8/transition.S` 第 18 到 41 行，用的配置还是 `CONFIG_ARM64`。咱们把整段贴出来，终点就在里面的第 38 行。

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

到了这一步，x0 到 x3 已经是咱们摆好的四个参数，x4 放的是入口，x5 放的是目标执行状态。`switch_el` 宏（`arch/arm/include/asm/macro.h` 第 67 到 76 行）读的是 `CurrentEL` 寄存器，比的是它与 0x8 的大小，分流靠的就是这一比。大于的话（EL3 的情形）走的是 `1:` 这一路，调的是 `armv8_switch_to_el2_m` 宏（`macro.h` 第 157 行起）把 EL2 的系统寄存器配好，跟着 `msr elr_el3, x4` 加 `eret`（同文件第 210 到 211 行）就把入口落定了。等于或小于的话走的是 `0:` 这一路，目标是 AArch64 的话 `br x4` 就直接跳了。

`armv8_switch_to_el2_m` 的 doc 注释（`macro.h` 第 146 到 155 行）把约定写成了字，64 位的目标拿到的 x0 是设备树的物理地址。所以内核收到的四个寄存器是 x0 等于设备树而 x1 到 x3 全是 0，入口地址已经在程序计数器上了。AARCH32 的路（第 24 到 30 行）只对 32 位的内核走，`qemu_arm64` 的 `booti` 固定传的是 `ES_TO_AARCH64`。还有一处是咱们要照实说的，`qemu_arm64` 上 U-Boot 进入时待的是哪个异常等级，源码里是看不出来的，走的到底是 `br x4` 还是 EL3 路线的 `eret`，咱们按条件写它，实测的行为咱们不写。函数声明的是 `__noreturn`（`arch/arm/include/asm/system.h` 第 278 行），跳出去就不回来了。

## 走不通的时候

走不通的情形咱们挑三个说。头一个要说的情形是魔数对不上，`booti` 指向的内存不是 arm64 内核 Image 的话，头偏移 56 处的四字节就不是 “ARMd”，`arch/arm/lib/image.c` 第 42 到 45 行打出的就是 `Bad Linux ARM64 Image magic!`，跟着返回的是 1，`cmd/booti.c` 第 77 到 79 行接住了再返回 1，`do_booti` 在第 132 到 133 行也跟着返回了，命令收场的样子是回到提示符，内存与状态是没被动过的（`booti_setup` 在第 92 行的 LMB 登记以前就返回了，全局的 `images` 它还没来得及碰）。

第二个要说的情形是设备树没给，咱们看它的走向。`booti` 只带了两个参数、也没有 FIT 配置可回退的话，`boot/image-fdt.c` 第 621 到 623 行的 `no_fdt` 返回的是 0，这一点前面是交代过的，路也就继续往下走了，判断落在的是 `arch/arm/lib/bootm.c` 第 162 行，`ft_len` 为假的条件下转进的是第 167 行的 `BOOTM_ENABLE_TAGS` 分支，它是恒为 0 的（`asm/bootm.h` 第 11 到 15 行加 `arch/arm/Kconfig` 第 2262 到 2264 行的 depends `!ARM64`），落下去的地方是第 196 到 198 行。`panic("FDT and ATAGS support not compiled in")` 打出停机消息以后 U-Boot 就停住了，重试命令是救不回来的，通常伴随的是重启。

第三个情形是内核把控制权送了回来，交接完成了但入口立刻返回（入口的内容不是有效内核，或者内核极早出了错），咱们跟着代码走一遍。`boot/bootm_os.c` 第 587 行的 `boot_fn(state, bmi)` 往后的代码就重新跑了一遍，第 590 到 593 行的三个“预期返回”条件是不成立的（Linux 不是 standalone 或 sandbox 的情形，state 给的是 OS_GO），落到的是第 594 到 597 行的 `BOOTM_ERR_RESET`，`boot/bootm.c` 第 1355 到 1357 行打出的就是 `Resetting the board...`，跟着调的是 `reset_cpu()`。板子复位回去的是 U-Boot 的起点，中断与缓存已经被关掉了，复位是剩下的唯一出路。

## 终点与交接约定

终点咱们摆在这里。`br x4` 那一刻的寄存器是 x0 等于 `images->ft_addr`（设备树的物理地址，搬完以后的新地址），x1 到 x3 全是 0 而 x4 等于重定位后的 `images->ep`，程序计数器从此指着的是内核，控制权在物理上已经不在 U-Boot 手里了。

交接约定的四样咱们数全。寄存器的部分是 x0 到 x3 的值与入口地址（`transition.S` 第 38 行加 `arch/arm/include/asm/macro.h` 第 153 到 155 行的注释、`arch/arm/include/asm/system.h` 第 268 行的注释都对着它），异常等级给的是 EL2（未开的配置是 `CONFIG_ARMV8_SWITCH_TO_EL1`，开着的板子会在 `arch/arm/lib/bootm.c` 第 280 到 281 行就转进 `switch_to_el1`，它的本体在第 239 到 252 行），传递的通道是设备树属性，initrd 的位置与命令行都在树里不在寄存器里，这也是与 arm32 用寄存器传参数的差别。

这一路改掉的东西咱们也归拢一下。内核被搬到了 `ALIGN(dst, SZ_2M) + text_offset`（它是第 74 行的产物），登记进 LMB 的动作在 `cmd/booti.c` 第 82 到 99 行里，initrd 的地址记进了 `images` 并且写进了环境变量（`boot/bootm.c` 第 1261 到 1271 行的 `BOOTM_STATE_RAMDISK` 分支，`boot_ramdisk_high` 的本体从 `boot/image-board.c` 第 539 行起，它搬不搬、搬到什么位置的问题咱们没有核到），设备树搬了家，`/chosen` 里多出的是 `bootargs` 与 `u-boot,version`，给了 initrd 的话还多出 `linux,initrd-start` 与 `linux,initrd-end` 这俩属性，中断与 I-cache、D-cache、MMU 都被关了（关它们的位置在 `cmd/booti.c` 第 139 行与 `arch/arm/cpu/armv8/cpu.c` 第 48 到 69 行），`Starting kernel ...` 是在交接以前打出来的（`boot/bootm.c` 第 1444 行）。

证据的等级咱们照实报，本篇只看了源码，构建与运行咱们都没有做过。两处推定咱们标出来，U-Boot 的注释说 64 位目标的 x0 是设备树的物理地址（`arch/arm/include/asm/macro.h` 第 153 到 155 行），Linux 侧同方向的文档是 `Documentation/arch/arm64/booting.rst`，咱们没有核过它，QEMU 上进入时的异常等级在源码里也是核不到的，走的哪一支咱们按条件写了。本篇把启动程序交给 Linux 内核的路走完了，下一篇写的是[UEFI 怎样启动另一个加载器，固件启动服务由谁结束](37-uefi-loads-another-loader.md)的那一篇里，固件那一侧的交接怎么开始、启动服务由谁来收尾，就轮到它来讲了。
