---
title: "38 · 定时器、中断和设备的内存读写怎么停用或移交，缓存何时要处理"
description: "跟着 U-Boot 把跳内核以前的清理走完一遍，booti 直启与 EFI 两条路各走各的，读完能说出定时器、中断、设备内存读写与缓存各在哪一步被停用或移交。"
chapter: 7
order: 38
platform: uboot
difficulty: advanced
language: c
tags:
  - uboot
  - arm64
  - dma
  - cache
---

# 定时器、中断和设备的内存读写怎么停用或移交，缓存何时要处理

上一篇咱们停在[UEFI 怎样启动另一个加载器，固件启动服务由谁结束](37-uefi-loads-another-loader.md)的那一篇里，GRUB 把另一个 EFI 程序送了起来，收尾的活留给固件去做。本篇咱们回到 U-Boot，看它跳内核以前怎么把定时器、中断和设备的内存读写停用或者移交出去，缓存的处理排在哪一拍。

本篇假设咱们会 C 的基本语法，编七以前的几篇都走下来了，[U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](36-u-boot-boots-arm64-linux.md)的那一篇里咱们跟过 booti 一趟，直启路的清理就接在它的终点后面。手边要有 U-Boot 提交 `40bafcab3bea` 的工作副本，它是浅克隆的，也就是只取提交本身、不带完整历史的一份副本，笔者用 `sed -n` 与 `nl -ba` 现取引文和行号，构建是没有做过的，行号都是对着它数的。

咱们读的项目是 U-Boot，它是嵌入式板子上常用的启动程序，常干的活是把 Linux 内核带起来。取的提交是 `40bafcab3bea`，全篇的行号都对着它数，目标配置用的还是 `qemu_arm64_defconfig`，也就是启动 ARM64 Linux 的那篇用过的默认配置。本篇要看的清理动作有两条路，U-Boot 用 `booti` 命令直启 Linux 内核的时候做一遍，U-Boot 当固件、EFI 应用调 `ExitBootServices` 交还控制权的时候再做一遍，两条路用到的函数咱们在后文逐个对上。

## 起点：两条路各拿到什么状态

直启路进清理段的时候，内存里的活已经备齐了，内核镜像搬到了运行地址，设备树（device tree）修补完了，它描述的是板上有什么硬件，内核命令行也写进了它的 `/chosen` 节点，这些都是启动 ARM64 Linux 的那篇做下来的事。处理器这一侧咱们已经见过，U-Boot 自己的 I-cache、D-cache 与 MMU 都开着，打开它们的代码在 `board/emulation/qemu-arm/qemu-arm.c` 第 160 到 164 行的 `enable_caches()` 里，启动 ARM64 Linux 的那篇在交接节里引过它。

设备这一侧咱们要看的是 U-Boot 的驱动模型（DM，管设备的一套框架），它登记的设备多数处于激活状态，依据是 `device_remove()` 开头按 `DM_FLAG_ACTIVATED` 跳过没激活的设备（`drivers/core/device-remove.c` 第 206 到 207 行）。有 DMA 在跑的驱动更要紧，DMA 就是设备不经 CPU、自己搬内存的动作，驱动声明 `DM_FLAG_ACTIVE_DMA` 就是告诉框架还有这样的活没停，`include/dm/device.h` 第 51 到 57 行的注释把这层意思写全了。

EFI 路进来的状态不一样，事件队列里挂着 EFI 应用注册的事件，应用用 `SetWatchdogTimer` 设过秒数的话，计时的就是看门狗，计时事件的注册在 `lib/efi_loader/efi_watchdog.c` 第 44 到 56 行。看门狗是倒计时到点就复位板子的机制。停定时器的动作咱们在直启路上找不到对应物，因为 U-Boot 的延时靠读计数器轮询，周期中断在这套流程里是不存在的，所以停定时器只出现在 EFI 路上。

## 关中断在 arm64 上是个空壳

咱们从直启路的调用点看起，它在 `cmd/booti.c` 的第 139 行，项目还是交过底的 U-Boot，提交还是开头取下的 `40bafcab3bea`，让它生效的配置是 `CONFIG_CMD_BOOTI`（`cmd/Kconfig` 第 406 到 412 行 `default y`）。咱们对着这段源码还能读到调用点上方的注释，它自述装镜像的活是 booti 自己做的。booti 的活分两轮，头一轮干的是备好镜像与设备树，第二轮干的是送处理器进内核入口，所以 `do_booti` 在两轮之间补上了对 `bootm_disable_interrupts()` 的调用。

函数本体的位置是 `boot/bootm.c` 第 936 到 952 行，它一进来就把 `disable_interrupts()` 的返回值记下来，当的是进门的开关状态，`CONFIG_NETCONSOLE`（把控制台的输入输出经网络送出去的功能）打开的时候还会调 `eth_halt()` 停网络栈，不过 `net/Kconfig` 第 42 到 46 行没有 default 行，select 链是没核到的，所以 qemu_arm64 上这个分支咱们按推定当成不编译。被调的 `disable_interrupts()` 在 arm64 上的实现出自 `arch/arm/lib/interrupts_64.c` 第 17 到 32 行，咱们原样引在下面：

```c
int interrupt_init(void)
{
	enable_interrupts();

	return 0;
}

void enable_interrupts(void)
{
	return;
}

int disable_interrupts(void)
{
	return 0;
}
```

三个函数全是不动硬件的空壳，咱们看到的 `interrupt_init`、`enable_interrupts`、`disable_interrupts` 一个寄存器都没碰。编译单元的选择在 `arch/arm/lib/Makefile` 第 65 到 77 行，`CONFIG_ARM64` 成立时编进的是 `interrupts_64.o`，所以咱们读到的就是上面的空壳。`bootm_disable_interrupts()` 记下的开关状态因此恒为 0，IRQ 异常真来了走的是 `do_irq`（`arch/arm/lib/interrupts_64.c` 第 212 到 219 行），打印了寄存器然后调 `panic()` 来复位，这从侧面印证了 U-Boot 在 arm64 上从没使能过中断，调用 `bootm_disable_interrupts()` 的意义是把约定写成代码事实，处理器上其实没有中断开关被它动过。

整个启动路径上唯一的 DAIF 操作在 `arch/arm/cpu/armv8/start.S` 第 138 到 139 行，DAIF 是 ARM64 的中断掩码寄存器，注释自述只碰 SError 的掩码，SError 则是异步的系统错误，注释与 ARM 架构手册的编码对不对得上，笔者没有核过，所以这里只报到位置为止。`bootm` 命令的路线上有个同样的调用点（`boot/bootm.c` 第 1250 到 1251 行），两条命令的分工在启动 ARM64 Linux 的那篇里有过交代，本篇跟的是 booti。

## 打完 Starting kernel 就按标志停设备

停设备的活集中在 `bootm_final()` 里，调用点在 `arch/arm/lib/bootm.c` 第 268 行的 `boot_jump_linux()` 内，qemu_arm64 的实交路径只此一处，配置门用的是 `CONFIG_DM_DEVICE_REMOVE`（`drivers/core/Kconfig` 第 98 到 102 行 `default y`）。函数本体在 `boot/bootm.c` 的第 1442 到 1464 行，咱们整个引下来：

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

	board_quiesce_devices();

	/*
	 * Call remove function of all devices with a removal flag set.
	 * This may be useful for last-stage operations, like cancelling
	 * of DMA operation or releasing device internal buffers.
	 */
	dm_remove_devices_active();
}
```

它打的第一句是 `Starting kernel ...`（第 1444 行），再收 bootstage 的耗时打点（第 1448 到 1454 行），bootstage 是 U-Boot 里的耗时统计框架，它带的配置分支在 qemu_arm64 不成立，细节本篇就不展开了。然后就到了停设备这一拍，`board_quiesce_devices()` 占的是第 1456 行，它带的是弱符号标记，弱符号就是别的文件可以覆写的默认实现，默认体是空的（`boot/bootm.c` 第 54 到 56 行），板子想停 DM 框架之外的设备，比如平台自己的看门狗，覆写的入口就在这里。收尾的 `dm_remove_devices_active()` 占的是第 1463 行，真正停设备的循环在它里面，实现在 `drivers/core/root.c` 的第 142 到 156 行，咱们接着往下引：

```c
#if CONFIG_IS_ENABLED(DM_DEVICE_REMOVE)
int dm_remove_devices_flags(uint flags)
{
	device_remove(dm_root(), flags);

	return 0;
}

void dm_remove_devices_active(void)
{
	/* Remove non-vital devices first */
	device_remove(dm_root(), DM_REMOVE_ACTIVE_ALL | DM_REMOVE_NON_VITAL);
	device_remove(dm_root(), DM_REMOVE_ACTIVE_ALL);
}
#endif
```

两轮 `device_remove()` 的分工不一样，第一轮带的是 `DM_REMOVE_ACTIVE_ALL | DM_REMOVE_NON_VITAL`，标记了 vital 的设备这一轮不动，第二轮把这个后缀撤了，剩下的活跃设备也一并停掉。咱们判哪个设备算活跃，看的是驱动自己声明的标志，`DM_FLAG_ACTIVE_DMA` 就是其中的一个，挑设备的判定在 `flags_remove()`（`drivers/core/device-remove.c` 第 179 到 196 行），没激活的设备直接跳过，匹配不上的就返回 `-EKEYREJECTED`。

咱们跟着 `device_remove()` 再往里走一层，接下来干的是递归处理子设备（第 232 到 236 行），然后调驱动的 `remove` 回调（第 248 到 251 行），驱动在这里停掉自己的 DMA、收回缓冲，remove 失败了也不回滚，第 280 行打的只是一句警告，因为子设备已经停了回不去。

这一步就是篇名里问的“设备的内存读写怎么停用”的落点，U-Boot 按标志把设备挑了出来，逐个调它们的 `remove` 回调，DMA 的停止交给驱动自己。不过停用不是移交，内核接手了以后会自己重新探测这些设备，把东西继续留给别人用的写法在后面讲 EFI 路的小节里，咱们到那时再对。

## 缓存与 MMU 关在哪一步、按什么次序

设备停完就该动处理器状态了，咱们顺着 `boot_jump_linux()` 里清理的次序走，它是固定的三步（`arch/arm/lib/bootm.c` 第 264 到 275 行）：第一步 `bootm_final()` 干的是停设备，第二步 `cleanup_before_linux()` 动的是处理器状态，第三步 `do_nonsec_virt_switch()` 唤醒的是其余核心并再关一次 D-cache。第三步的实现很短（第 147 到 153 行），里面干的是 `smp_kick_all_cpus()` 加一次 `dcache_disable()`，注释自述是为了切到 EL2 以前把缓存刷干净，EL2 是 ARM64 的异常级别之一。

`cleanup_before_linux()` 咱们要看的本体在 `arch/arm/cpu/armv8/cpu.c` 第 35 到 72 行，管编译的还是 `CONFIG_ARM64`：

```c
void __weak board_cleanup_before_linux(void){}

int cleanup_before_linux(void)
{
	/*
	 * this function is called just before we call linux
	 * it prepares the processor for linux
	 *
	 * disable interrupt and turn off caches etc ...
	 */

	board_cleanup_before_linux();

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

它开头调的是 `board_cleanup_before_linux()`，弱符号默认是空的（第 35 行），然后调了一次 `disable_interrupts()`（第 48 行），在 arm64 上它仍是咱们见过的空壳，再往下按 `CONFIG_CMO_BY_VA_ONLY` 分成了两支，配置名里的 CMO 是缓存维护操作，开了它缓存维护就只按虚拟地址做，而 qemu_arm64 没开这个配置，走的是 else 支：I-cache 关掉再全量作废（第 59 到 60 行），D-cache 的关闭交给 `dcache_disable()`，再补了一次 `invalidate_dcache_all()`（第 67 到 68 行）。

D-cache 的关闭与 MMU 的关闭是绑在一起的，“缓存何时要处理”这个问题的答案就在 `dcache_disable()` 里，它的实现在 `arch/arm/cpu/armv8/cache_v8.c` 第 957 到 981 行，咱们挑核心的一段（第 975 到 980 行）引出来：

```c
	set_sctlr(sctlr & ~(CR_C|CR_M));

	if (!IS_ENABLED(CONFIG_CMO_BY_VA_ONLY))
		flush_dcache_all();

	__asm_invalidate_tlb_all();
```

`set_sctlr()` 把 SCTLR（ARM64 的系统控制寄存器）里的 `CR_C` 与 `CR_M` 一起清掉，D-cache 与 MMU 就一并关闭了（第 975 行），然后全量 flush 了一遍 D-cache（第 978 行），最后作废掉的是整个 TLB，也就是处理器存放地址翻译结果的缓存（第 980 行）。flush 与 invalidate 的差别在 `arch/arm/cpu/armv8/cache.S` 第 69 到 75 行的注释里写明，x0 传 0 是 clean 加 invalidate 的组合，x0 传 1 是只 invalidate 的写法，换成咱们自己的白话就是写回并作废与只作废的分别，写回指的是脏行存回内存再作废。

函数的开头还有一道检查（第 964 到 965 行），缓存没开的话就直接返回，所以第三步 `do_nonsec_virt_switch()` 里的重复调用是空转，写回是不会重复的。I-cache 侧没有 flush 的说法（`arch/arm/cpu/armv8/cache_v8.c` 第 1210 到 1213 行与第 1220 到 1224 行），关掉加作废就完了。这些都是正常的实现，因为 `CONFIG_SYS_DCACHE_OFF` 与 `CONFIG_SYS_ICACHE_OFF` 都处于没开的状态，预处理门的位置在第 1200 与 1202 行。咱们交给内核的内存状态是缓存全关，TLB 是全空的，脏行也全都写回了，内核从头使能自己的缓存。

## EFI 路上同一组清理装进 ExitBootServices

EFI 路的起点在 `lib/efi_loader/efi_boottime.c` 第 2185 行的 `efi_exit_boot_services()`，配置门用的是 `CONFIG_EFI_LOADER`（`lib/efi_loader/Kconfig` 第 3 到 30 行），第 20 行写的是 `default y if !ARM || SYS_CPU = armv7 || SYS_CPU = armv8`，qemu_arm64 的 `SYS_CPU` 是 armv8（`arch/arm/Kconfig` 第 402 行给的是 `default "armv8" if ARM64`），条件是满足的，所以 qemu_arm64 上 `CONFIG_EFI_LOADER` 是默认开的。U-Boot 当固件、EFI 应用比如 GRUB 决定进内核的时候，应用调的是 `ExitBootServices`，同一组清理就由 U-Boot 在里面替它做了，两路用到的函数同名同体，咱们马上就能看到。

咱们得把定时器一侧的机制放在前面交代，EFI 的事件计时器不靠中断，`efi_timer_check()` 在按键和读写盘的间隙被调，第 856 到 857 行的注释自述计时器在不靠中断的条件下工作，轮询里 `timers_enabled` 为假的事件直接跳过（第 865 到 866 行）。`timers_enabled` 是 EFI 事件计时器的总开关，它的定义在第 42 到 43 行。

函数的入口有两道检查，咱们照着调用的顺序过一遍，`map_key` 参数得对上 U-Boot 记的内存映射版本号，对不上时返回的是 `EFI_INVALID_PARAMETER`（第 2193 到 2197 行），已经成功调用过一次的话 `systab.boottime` 是 NULL，就直接跳到出口了（第 2199 到 2201 行）。检查都过了，U-Boot 接着通知的是 `BEFORE_EXIT_BOOT_SERVICES` 事件组（第 2203 到 2211 行），然后把总开关拨到了 false（第 2213 到 2214 行），从此事件在轮询里全部被跳过了。再往后是收尾的登记动作，TPL 抬到了 `TPL_HIGH_LEVEL`（第 2231 到 2232 行），TPL 是 EFI 给事件回调排高低用的等级，抬到顶等于通知函数别再调了，除虚拟地址变更通知以外的事件全删（第 2237 到 2241 行），留着它是因为运行时服务 `SetVirtualAddressMap` 后面的活还要用它。

事件清单处理完了，中段有一段咱们在直启路全见过的代码（`lib/efi_loader/efi_boottime.c` 第 2243 到 2249 行）：

```c
	if (!efi_st_keep_devices) {
		bootm_disable_interrupts();
		if (IS_ENABLED(CONFIG_DM_ETH))
			eth_halt();
		board_quiesce_devices();
		dm_remove_devices_active();
	}
```

门里调的正是咱们在直启路上见过的三个同名函数：`bootm_disable_interrupts()`、`board_quiesce_devices()`、`dm_remove_devices_active()`，外加的是 `CONFIG_DM_ETH` 门里的 `eth_halt()`，两条路在这一段跑的是同一批代码。`efi_st_keep_devices` 会置位它的只有 EFI 自测代码（`lib/efi_selftest/efi_selftest.c` 第 42 行），正常的应用不走这个分支，所以设备停用对两条路一样有效。

设备停完以后是收尾的几步（`lib/efi_loader/efi_boottime.c` 第 2251 到 2271 行），咱们把它引在这里：

```c
	/* Patch out unsupported runtime function */
	efi_runtime_detach();

	/* Fix up caches for EFI payloads if necessary */
	efi_exit_caches();

	/* Disable boot time services */
	systab.con_in_handle = NULL;
	systab.con_in = NULL;
	systab.con_out_handle = NULL;
	systab.con_out = NULL;
	systab.stderr_handle = NULL;
	systab.std_err = NULL;
	systab.boottime = NULL;

	/* Recalculate CRC32 */
	efi_update_table_header_crc32(&systab.hdr);

	/* Give the payload some time to boot */
	efi_set_watchdog(0);
	schedule();
```

缓存一侧是两条路的分岔点，咱们把 `efi_exit_caches()` 的函数体看一遍，它整个包在 `CONFIG_EFI_GRUB_ARM32_WORKAROUND` 的预处理门里（第 2149 到 2167 行），它的依赖写的是 `depends on ARM && !ARM64`（`lib/efi_loader/Kconfig` 第 543 到 547 行），qemu_arm64 上函数体就编译成空了，所以 ExitBootServices 不关缓存。门里包着的 `cleanup_before_linux()` 是给 32 位 ARM 旧版 GRUB 的兼容处理，平常的 arm64 应用碰不到它。U-Boot 当固件的时候不替 EFI 应用关缓存，缓存的处理留给应用装载的内核自己，这就是移交跟停用的分别。

服务这一侧咱们接着往下看，第 2257 到 2264 行把启动服务表逐项置成了 NULL，第 2267 行重算表头的 CRC，CRC 的全名是循环冗余校验，属于校验和的一种，第 2270 行的 `efi_set_watchdog(0)` 把 EFI 看门狗停掉了，0 走的是停表分支（`lib/efi_loader/efi_watchdog.c` 第 52 到 54 行）。启动服务清空了，运行时服务倒是保留着，`efi_runtime_detach()`（第 2251 到 2252 行）只摘运行时不支持的函数，移交的落点就在服务表上，控制权回到了 EFI 应用的手里。

## 四个失败场景，直启路没有失败出口

咱们碰到的头一个场景在 EFI 路的入口。EFI 应用调 `GetMemoryMap` 之后又做了分配或者释放，内存映射变了，它拿着旧的 `map_key` 去调 `ExitBootServices`，代码返回的是 `EFI_INVALID_PARAMETER`（`lib/efi_loader/efi_boottime.c` 第 2194 到 2197 行），然后走的是 `goto out`，第 2203 行起的全部清理都被跳过了，该删的事件没删，该停的设备没停，该清空的服务表没清空，该停的看门狗也没停，启动服务原样可用的状态没变。应用重拿内存映射再调一次就能过了，不过重试的做法出自 UEFI 规范，本提交的源码只能证明返回错误码而且状态没动。

咱们要碰到的第二个场景，是同一个会话里的第二次调用。第一次成功返回时第 2264 行已经把 `systab.boottime` 置了 NULL，第二次调用在第 2199 到 2201 行就直接跳到出口了，`ret` 保持入口处的 `EFI_SUCCESS`，结果是成功，但是它什么都不做，设备没有停第二遍的机会，事件也没有删第二遍的机会。它的反直觉之处是第二次调用不报错，返回的还是成功。

看门狗到期是咱们要说的第三种走法。应用用 `SetWatchdogTimer` 设了正的秒数，到期以前调 `ExitBootServices` 的没有，续设的也没有，`efi_watchdog_timer_notify()` 打印了超时提示，然后调的是 `do_reset()`（`lib/efi_loader/efi_watchdog.c` 第 25 到 34 行），板子整个复位了，回到 U-Boot 的起点。这个看门狗事件也在 `timers_enabled` 的体系里，`ExitBootServices` 成功返回以后它已经被 `efi_set_watchdog(0)` 停掉了，不会再响了。

第四个场景是直启路的，它的特别之处是压根找不到失败出口。`cleanup_before_linux()` 恒返的是 0（`arch/arm/cpu/armv8/cpu.c` 第 71 到 72 行），返回值在调用处是没人接的（`arch/arm/lib/bootm.c` 第 269 行），`dm_remove_devices_active()` 返回的是 void（`drivers/core/root.c` 第 150 到 155 行），`device_remove()` 内部失败了只打警告、不回滚（`drivers/core/device-remove.c` 第 278 到 280 行），`board_quiesce_devices()` 返回的是空。所以直启路的失败分支全部在更早的装载与修补阶段，启动 ARM64 Linux 的那篇第 3 节咱们已经列过四个，进入了清理段，能走的就只有一路走完。

## 终点：两条路各交出什么状态

咱们跟到直启路的终点，第三步走完以后就轮到 `armv8_switch_to_el2()` 去跳了，它落进 `arch/arm/cpu/armv8/transition.S` 第 38 行 `br x4` 的那一刻，x4 里装的是内核入口，此刻缓存是全关的，MMU 也关了，TLB 全部作废了，脏行也都写回了，按标志挑出的活跃设备已经 remove。

中断一侧咱们照实说，arm64 的 U-Boot 从没使能过中断，`disable_interrupts` 是恒返 0 的空实现，所以说法落在软件一侧，硬件层 IRQ 的掩码初值由更底层决定，源码是看不全的，笔者不敢替它打包票。设备停了，内存的归属靠设备树与 LMB 登记，LMB 是 U-Boot 里登记内存占用的结构，这些归属与交接的约定该去哪里查，讲交接约定从哪里查的那篇里有细说。

咱们给 EFI 路收的尾，落在第 2264 行的 `systab.boottime = NULL` 加第 2270 行的 `efi_set_watchdog(0)` 这两笔上，函数返回的是 `EFI_SUCCESS`，控制权回到了 EFI 应用的手里，此刻启动服务是不可再调的，运行时服务表倒是还在，设备已经停用了，缓存还是原来的样子。内核进来以后自己会在重定位的时候处理缓存，本篇就不展开了。

## 证据与没核完的事

本篇只看了源码，构建是没有做过的，也没有在 QEMU 或真正的开发板上运行过，引文全部是现取的，行号用 `grep -n` 与带行号的 `sed` 核过，笔者写完以后又用 `nl -ba` 抽查了三处。

五件事笔者没能核到位，正文里都带了保留意见。DAIF 指令的注释与手册编码对不对得上，笔者没有核。qemu_arm64 的最终 `.config` 没能生成，`CONFIG_DM_ETH`、`CONFIG_NETCONSOLE` 与以太网驱动编没编进去的事只能停在 Kconfig 推定链上，所以 `eth_halt()` 咱们写成带门的分支，NETCONSOLE 停网络栈的分支也是按推定读的。声明了 `DM_FLAG_ACTIVE_DMA` 的驱动有哪些，笔者没有逐个清点，网卡控制器、USB 控制器这类设备是笔者按这一标记的用途想的例子，源码里具体哪些驱动声明了它，咱们没有核到。arm64 进入时的中断掩码初值由更底层决定，源码是看不全的。ExitBootServices 失败后应用重试的做法出自 UEFI 规范，源码能证明的只有返回了错误码。

本篇是编七的末篇。编八讲的是固件升级、掉电与救援，接手的问题是镜像写进介质以后怎么管理版本与意外，MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版）把收到镜像、写完镜像、同意启动新版拆成了各有时机的几步，编八的头一篇是[收到镜像、写完镜像和同意启动新版为什么要分开](../08-update-power-loss-recovery/39-receive-write-confirm.md)，咱们到那里接着看。
