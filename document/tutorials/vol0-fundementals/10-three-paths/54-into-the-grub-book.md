---
title: "54 · 接 GRUB 册：从 PC 固件或 U-Boot 的 bootefi 读到 Linux 入口"
description: "跟着 GRUB 走启动链的最后一段，两条腿进门，PC 固件直接装它，或者 U-Boot 用 bootefi 当一次固件，两条路出门，arm64 走 EFI stub，x86_64-efi 的常规也是它，旧内核或关了 LoadFile2 才走旧式装载器。"
chapter: 10
order: 54
platform: grub
difficulty: intermediate
language: c
tags:
  - grub
  - u-boot
  - efi
  - linux
---

# 接 GRUB 册：从 PC 固件或 U-Boot 的 bootefi 读到 Linux 入口

本篇假设咱们会 C 的基本语法，命令行也用熟了，本册前面几篇里的划段咱们做过，启动链指的是复位以后依次把处理器交下去的一串程序，划段的界线在谁把处理器交给谁那里。手边要有 GRUB 与 U-Boot 的工作副本，GRUB 的对提交 `b07cc37ca64f`，U-Boot 的对提交 `40bafcab3bea`，两份都是浅克隆的工作副本，仓库里只有抓取时的提交而没有历史，子模块咱们也没有拉，所以咱们只读它们而不构建。

上一篇[接 U-Boot 册：从早期内存和驱动一路读到启动项被选中](53-into-the-u-boot-book.md)把 U-Boot 从早期内存一路读到了启动项被选中，arm64 内核的现场也摆到了入口拿地址为止，编十串读的三条路径走到了 GRUB 这一段。轮到 GRUB 上场了，方向倒了一半，GRUB 是被固件启动的那一方，而它自己还要把 Linux 内核启动起来，本篇咱们沿着一进一出把启动链的最后一段读完。

本篇读的路径从 GRUB 进门起到内核被启动为止。进门的两条腿咱们这样分，一条腿走的是 PC 固件，这里的 PC 固件按 UEFI 固件走，传统 BIOS 的老腿本篇不走，固件直接把 GRUB 装了起来，另一条腿走的是 U-Boot，它用 `bootefi` 命令当了一次 UEFI（统一可扩展固件接口，主板上的那一段程序）固件，bootefi 指的就是 U-Boot 里的一种命令，它把内存中的 EFI 程序当固件来启动。出门的两条路也分开写，arm64 上的内核自己就是一份被固件启动的 EFI 程序，GRUB 用启动别人的办法把它送出去，x86_64-efi 的新内核走的也是同一个办法，旧内核或关了 LoadFile2 的时候才换旧式装载器，由 GRUB 结束了启动服务以后自己跳。行号是笔者对着提交现取的，本篇只读了源码，构建与运行咱们都没有做。

## 起点：配置与两条腿进门前的状态

U-Boot 这一侧咱们用 `qemu_arm64_defconfig`，跟上一篇用的是同一块板子。`cmd/Kconfig` 第 488 到 494 行给 `CONFIG_CMD_BOOTEFI` 写了 `depends on EFI_LOADER` 与 `default y`，而 `CONFIG_EFI_LOADER` 住在 `lib/efi_loader/Kconfig` 第 3 到 40 行，`default y if !ARM || SYS_CPU = armv7 || SYS_CPU = armv8` 就写在它的正文里。板子那一侧由 `arch/arm/mach-qemu/Kconfig` 第 17 到 19 行的 `TARGET_QEMU_ARM_64BIT` 选了 `ARM64`，`SYS_CPU` 于是落到 `arch/arm/Kconfig` 第 402 行的默认值 `armv8`。取值链咱们没有跑过展开，照源码字面算的是推定，读者要复核就按这几行去查。GRUB 这一侧的配置走两层，外层的目标三元组定架构，里层的条件编译门定代码块，这套讲法咱们在[UEFI 怎样启动另一个加载器，固件启动服务由谁结束](../07-handing-over/37-uefi-loads-another-loader.md)的那一篇里交过底，U-Boot 腿对应的是 `arm64-efi`，PC 固件腿对应的是 `x86_64-efi`。

进门的时候两条腿手里都已经有货了。PC 固件的腿上，固件把 GRUB 的 PE 镜像装进了内存，PE 指 EFI 程序采用的镜像格式，随后递出来的是镜像句柄与系统表这两样，镜像句柄是固件指认镜像用的编号，系统表是固件提供各项服务的总入口，固件侧的源码不在本仓，讲 UEFI 启动另一份加载器的那一篇记过同样的限制。U-Boot 的腿上，咱们在提示符敲 `bootefi`，地址、initrd 与 fdt 全由命令的参数给定，上一篇串到的 bootflow 流程怎样自动走到 bootefi，咱们两边都没核到，本篇按手工敲命令的路子写。

## 进门：入口汇编把固件递来的两样东西放进全局变量

GRUB 的提交 `b07cc37ca64f` 里，arm64-efi 目标的入口在 `grub-core/kern/arm64/efi/startup.S` 第 23 到 38 行，PC 固件腿用的 `x86_64-efi` 与 `i386-efi` 共用的入口是 `grub-core/kern/i386/efi/startup.S`，同一段的位置在第 26 到 36 行，咱们把 arm64 的原文抄在下面，i386 的原文在讲 UEFI 启动另一份加载器的那一篇贴过，本篇只重对了行号。

```asm
FUNCTION(_start)
	/*
	 *  EFI_SYSTEM_TABLE and EFI_HANDLE are passed in x1/x0.
	 */
	ldr	x2, efi_image_handle_val
	str	x0, [x2]
	ldr	x2, efi_system_table_val
	str	x1, [x2]
	ldr	x2, grub_main_val
	br	x2
grub_main_val:
	.quad	EXT_C(grub_main)
efi_system_table_val:
	.quad	EXT_C(grub_efi_system_table)
efi_image_handle_val:
	.quad	EXT_C(grub_efi_image_handle)
```

固件把 GRUB 装进了内存以后跳到 `_start`，GRUB 在 EFI 上没有可查的向量表，向量表指硬件从它取栈指针和第一条指令地址的表，固件跳进来的 `_start` 就当复位向量用。x0 里装的是镜像句柄，x1 里装的是系统表的地址，这段汇编干的就两件事，咱们看着两条 `str` 指令把 x0 与 x1 分别存进 `grub_efi_image_handle` 与 `grub_efi_system_table`（`grub-core/kern/efi/efi.c` 第 33 与 36 行定义，注释写的是由启动代码填入），随后的 `br x2` 落进 `grub_main`。

i386 版同样的活儿由栈完成，参数是从栈里递进来的，第 28 到 30 行的注释写明了递法，第 35 行的 `call grub_main` 接着把控制权交了出去。`grub_main` 的定义在 `grub-core/kern/main.c` 第 304 行，`grub_efi_init` 在 `grub-core/kern/efi/init.c` 第 118 行把固件的看门狗关掉了，这几处咱们在讲 UEFI 启动另一份加载器的那一篇都核过全程，本篇就不再贴它们的原文了。

## U-Boot 的 bootefi 命令把 GRUB 装成 EFI 镜像

bootefi 的本体咱们从 `do_bootefi` 看起，它在 U-Boot 提交 `40bafcab3bea` 的 `cmd/bootefi.c` 第 131 到 235 行，命令登记在它的第 259 到 263 行，生效靠的是 `CONFIG_CMD_BOOTEFI`，它的定义在 `cmd/Kconfig` 第 488 到 494 行。命令一进来咱们看见第 146 行的 `efi_init_obj_list()`，EFI 子系统的对象表由它初始化，它的本体在 `lib/efi_loader/efi_setup.c` 第 236 行起。

普通的用法按帮助文本收地址，它的写法是 `<image address>[:<size>] [<initrd address>:<size>] [<fdt address>]`，帮助文本的位置在第 237 到 257 行。`cmd/bootefi.c` 的第 204 到 208 行把十六进制的地址换算成内存指针，不带 `:size` 时它的第 218 行向 `efi_get_image_parameters` 要装载命令登记过的尺寸，装载命令指把镜像登记进对象表的那类命令，对不上就报错了，走不通的地方咱们回头看。

带地址的路还要过 `CONFIG_CMD_BOOTEFI_BINARY` 的运行时门（`cmd/bootefi.c` 第 194 行），咱们得知道门不开的话命令什么都不做、静默回了 `CMD_RET_SUCCESS`，这个开关的登记在 `cmd/Kconfig` 第 496 到 503 行。三个名字 `bootmgr`、`selftest` 与 `hello` 的分支在第 175 到 202 行里各占一段，`argc` 不够用的时候回的是用法提示，咱们只报位置。

咱们把参数交代全，initrd 指内核早期用的内存盘镜像，它的地址与 fdt 的地址在 `cmd/bootefi.c` 第 150 到 173 行解析，fdt 指的是设备树（device tree），内核要用的硬件描述由它带进来。收齐以后 `cmd/bootefi.c` 第 229 行的 `efi_binary_run(image_buf, size, fdt, initrd, rd_len)` 把五样一起交出去，镜像地址与尺寸、设备树、initrd 与它的长度都在参数里，它的本体在 `lib/efi_loader/efi_bootbin.c` 第 255 行起。命令交出来的东西由 `efi_binary_run_dp` 接手，它的代码同样住在 `lib/efi_loader/efi_bootbin.c` 里，咱们抄它的后半段（第 225 到 239 行）。

```c
	/* Initialize EFI drivers */
	ret = efi_init_obj_list();
	if (ret != EFI_SUCCESS)
		return ret;

	ret = efi_install_fdt(fdt);
	if (ret != EFI_SUCCESS)
		return ret;

	ret = efi_install_initrd(initrd, initrd_sz);
	if (ret != EFI_SUCCESS)
		return ret;

	return efi_run_image(image, size, dp_dev, dp_img);
}
```

它做的几步咱们按顺序读，`efi_init_obj_list()` 初始化好了对象表，`efi_install_fdt` 把设备树挂进了 EFI 配置表（本体在 `efi_helper.c` 第 545 行起），`efi_install_initrd` 把 initrd 装好了（第 636 行起），然后 `efi_run_image` 接管了剩下的流程。配置表是固件给被启动镜像预备的一张指针表，设备树挂了上去，被启动的镜像就找得到。`efi_run_image` 的核心在 `lib/efi_loader/efi_bootbin.c` 第 181 到 195 行，咱们抄下来。

```c
	log_info("Booting %pD\n", msg_path);

	ret = EFI_CALL(efi_load_image(false, efi_root, file_path, source_buffer,
				      source_size, &handle));
	if (ret != EFI_SUCCESS) {
		log_err("Loading image failed\n");
		goto out;
	}

	/* Transfer environment variable as load options */
	ret = efi_env_set_load_options(handle, "bootargs", &load_options);
	if (ret != EFI_SUCCESS)
		goto out;

	ret = do_bootefi_exec(handle, load_options);
```

第 183 行调的是 U-Boot 自己的 `efi_load_image`，它的本体在 `efi_boottime.c` 第 2082 行起。PE 的解译、重定位与入口指认，咱们跟着它调用的 `efi_load_pe` 看（`efi_image_loader.c` 第 895 行起）。

入口的指认做得直白，第 972 与 988 行的两处赋值写的是 `handle->entry = efi_reloc + opt->AddressOfEntryPoint`，咱们把这一算式读开，重定位后的地址加上 PE 头里声明的入口偏移，第 887 行的注释也写明了成功时入口放在 `handle->entry`。挂参数的活儿由 `efi_bootbin.c` 第 191 行完成，环境变量 `bootargs` 被转成了 load options 挂到镜像上，load options 指挂给镜像的那串启动参数，随后第 195 行进的是 `do_bootefi_exec`。

`efi_binary_run` 的本体在第 255 行起，没有盘上装载记录的时候，它造的是一个内存设备路径，这件事做在函数的后半段，`efi_bootbin.c` 第 270 到 273 行的注释交代了缘由，原文写的是 shell 与 grub 会因此失败。咱们回头看一眼，U-Boot 做的事与 PC 固件装 GRUB 是一个路数，把 PE 镜像登记成了 EFI 对象并发出句柄，剩下的都交给了 StartImage。

## StartImage：U-Boot 把控制权递进 GRUB

装好的镜像由 `do_bootefi_exec` 送出去，它的位置在 `lib/efi_loader/efi_helper.c` 第 668 到 720 行，咱们抄它的开头一段（第 675 到 692 行）。

```c
	/* On ARM switch from EL3 or secure mode to EL2 or non-secure mode */
	switch_to_non_secure_mode();

	/*
	 * The UEFI standard requires that the watchdog timer is set to five
	 * minutes when invoking an EFI boot option.
	 *
	 * Unified Extensible Firmware Interface (UEFI), version 2.7 Errata A
	 * 7.5. Miscellaneous Boot Services - EFI_BOOT_SERVICES.SetWatchdogTimer
	 */
	ret = efi_set_watchdog(300);
	if (ret != EFI_SUCCESS) {
		log_err("failed to set watchdog timer\n");
		goto out;
	}

	/* Call our payload! */
	ret = EFI_CALL(efi_start_image(handle, &exit_data_size, &exit_data));
```

第 676 行的 `switch_to_non_secure_mode()` 在 ARM 上把异常级（ARM64 里的特权级别）从安全态切到非安全态，它的本体在 `arch/arm/cpu/armv8/exception_level.c` 第 43 行。第 685 行的 `efi_set_watchdog(300)` 把看门狗设成了五分钟，注释引用的是 UEFI 2.7 Errata A 的 7.5 节，规范原文笔者没核到，出处只能算 U-Boot 注释的转述，随后第 692 行进的是 `efi_start_image`。

`efi_start_image` 的本体在 `lib/efi_loader/efi_boottime.c` 第 3201 到 3290 行，进正题以前它做了两件保障的活儿，第 3215 到 3223 行查的是句柄与 `auth_status`，`auth_status` 记的是镜像的启动认证状态，PASSED 是它的通过标记，没有到 PASSED 的话，回给调用方的是 `EFI_SECURITY_VIOLATION`，第 3250 到 3275 行用 `setjmp` 接住镜像调 `Exit()` 时的长跳。setjmp 指 C 的跨函数长跳转，U-Boot 用它把 Exit 的返回接回自己的流程，这两段咱们只报位置。

```c
	current_image = image_handle;
	image_obj->header.type = EFI_OBJECT_TYPE_STARTED_IMAGE;
	EFI_PRINT("Starting image loaded at 0x%p, entry point 0x%p\n",
		  info->image_base, image_obj->entry);
	ret = EFI_CALL(image_obj->entry(image_handle, &systab));

	/*
	 * Control is returned from a started UEFI image either by calling
	 * Exit() (where exit data can be provided) or by simply returning from
	 * the entry point. In the latter case call Exit() on behalf of the
	 * image.
	 */
	return EFI_CALL(systab.boottime->exit(image_handle, ret, 0, NULL));
}
```

交接就发生在第 3281 行的 `image_obj->entry(image_handle, &systab)`，镜像句柄走的是 x0，系统表的地址走 x1，`systab` 的 extern 声明在 `include/efi_loader.h` 第 302 行，跳以前镜像对象已被上面那句 `header.type` 的赋值标成 STARTED。递法与 GRUB arm64 startup.S 第 25 行的注释对得上，注释自述的是两个参数从 x1 与 x0 进来，两边就算互证了，`EFI_CALL` 宏怎样切换调用约定笔者没核，咱们就引注释当源码依据。镜像正常返回了的话，第 3283 到 3288 行的注释写明 U-Boot 会替它调 `exit`。

## GRUB 的 linux 命令与出门的两条路

GRUB 侧的起点是 `linux` 命令，咱们从登记看起，`GRUB_MOD_INIT (linux)` 的位置在 `grub-core/loader/efi/linux.c` 第 601 到 608 行，`linux` 命令的登记在第 603 到 604 行，`initrd` 命令在随后的 605 到 606 行，`grub_cmd_linux` 的本体在第 476 到 596 行。

```c
  if (grub_arch_efi_linux_load_image_header (file, &lh) != GRUB_ERR_NONE)
#if !defined(__i386__) && !defined(__x86_64__)
    goto fail;
#else
    goto fallback;

  if (!initrd_use_loadfile2)
    {
      /*
       * This is a EFI stub image but it is too old to implement the LoadFile2
       * based initrd loading scheme, and Linux/x86 does not support the DT
       * based method either. So fall back to the x86-specific loader that
       * enters Linux in EFI mode but without going through its EFI stub.
       */
fallback:
      grub_file_close (file);
      return grub_cmd_linux_x86_legacy (cmd, argc, argv);
    }
```

咱们抄下的这一段管回退。第 516 行的 `grub_arch_efi_linux_load_image_header` 查 EFI stub 头，它的本体在第 98 到 144 行，错误文本的位置在第 107 到 108 行，EFI stub 指内核自带的 EFI 启动入口段，有了它内核镜像本身就是一份 EFI 程序，报的是内核没带 EFI stub、得重编一份。x86 上查不过就走 `fallback` 标号转 `grub_cmd_linux_x86_legacy`，非 x86 架构查不过只能 `goto fail`。

开头还有一处回退咱们交代一下，第 486 到 500 行查 legacy 的 shim_lock 协议，shim 指 Secure Boot 模式下排在最前头的一段程序，这个协议是它提供给内核验证用的，x86 上查到了就转旧式装载器，非 x86 只打的是调试信息。头检查通过时第 574 行的 `grub_loader_set (grub_linux_boot, grub_linux_unload, 0)` 把装载器登记好，`boot` 命令经 `grub_loader_boot` 开了火，位置在 `grub-core/commands/boot.c` 的第 146 与 190 行，讲 UEFI 启动另一份加载器的那一篇核过机制。

出门的路从 `grub_linux_boot` 分岔，两个文件里都有这个名字的定义，arm64-efi 走 `grub-core/loader/efi/linux.c` 第 269 到 279 行的那个，x86 侧走别名的是 `grub_cmd_linux_x86_legacy`，它由 `loader/i386/linux.c` 第 1185 到 1190 行的 `__attribute__((alias))` 接到 x86 平台自己的 `grub_cmd_linux` 上，那边的 `GRUB_MOD_INIT(linux)` 藏在第 1168 行的 `#ifndef GRUB_MACHINE_EFI` 门里，EFI 平台是不编译它的，咱们抄 arm64 的原文。

```c
static grub_err_t
grub_linux_boot (void)
{
#if !defined(__i386__) && !defined(__x86_64__)
  if (finalize_params_linux () != GRUB_ERR_NONE)
    return grub_errno;
#endif

  return grub_arch_efi_linux_boot_image ((grub_addr_t) kernel_addr,
					 kernel_size, linux_args);
}
```

非 x86 平台出门以前的准备咱们跟着 `finalize_params_linux` 看，initrd 的地址写进设备树的 `/chosen`，约好放启动参数的节点就是它（属性写入在第 172 到 179 行），随后的 `grub_arch_efi_linux_boot_image`（第 194 到 267 行）造好了内存设备路径，跑了 LoadImage，把命令行转成 UTF-16 挂上了 load options，第 256 行的 `grub_efi_start_image (image_handle, 0, NULL)` 收尾。

U-Boot 腿上这一调落回 U-Boot 的 `efi_start_image`，交接代码还是 `efi_boottime.c` 里第 3281 行的那一行，这一次的 entry 换成了内核的 EFI stub，等于同一行交接被走了两遍，头一遍递的是 GRUB，这一遍递的是内核。成功的时候 GRUB 就不再返回了，`efi/linux.c` 第 258 行的注释写明。stub 出错返回的话就落到 `efi/linux.c` 的第 259 到 264 行，报出 `start_image() returned 0x...` 一类的错，更早的出口咱们放到走不通的地方看。

x86_64-efi 上的常规路是 EFI stub，内核头检查没过的、带 shim_lock 协议要过验的，或者 `initrd_use_loadfile2` 是假的时候，走的是 fallback 进来的旧式装载器，`grub_linux_boot` 从 `grub-core/loader/i386/linux.c` 的第 418 行起，实模式参数页（内核在低地址约好的一页启动参数）、命令行与 e820 表（内存布局表）都由它备好了，讲 UEFI 启动另一份加载器的那一篇核过细节。EFI 段的位置在第 598 到 641 行，调 `grub_efi_finish_boot_services` 结束固件的启动服务，启动服务指固件开放给被启动镜像的内存与外设调用，结束之后固件就不再管这些事了，内存图的地址按内核头版本写进 `efi_info`（内核参数里放 EFI 信息的字段），失败时第 608 到 609 行把错误交了回去，`boot` 失败了 GRUB 也还活着。交接出口集中在 `i386/linux.c` 第 643 到 661 行的范围里，原文咱们抄下来。

```c
#if defined (__x86_64__) && defined (GRUB_MACHINE_EFI)
  if (grub_le_to_cpu16 (ctx.params->hdr.version) >= 0x020c &&
      (linux_params.hdr.xloadflags & LINUX_X86_XLF_KERNEL_64) != 0)
    {
      struct grub_relocator64_efi_state state64;

      state64.rsi = ctx.real_mode_target;
      state64.rip = ctx.params->hdr.code32_start + LINUX_X86_STARTUP64_OFFSET;
      return grub_relocator64_efi_boot (relocator, state64);
    }
#endif

  /* FIXME.  */
  /*  asm volatile ("lidt %0" : : "m" (idt_desc)); */
  state.ebp = state.edi = state.ebx = 0;
  state.esi = ctx.real_mode_target;
  state.esp = ctx.real_mode_target;
  state.eip = ctx.params->hdr.code32_start;
  return grub_relocator32_boot (relocator, state, 0);
```

出口怎么分，咱们按内核的位宽看。64 位内核的判定写在第 643 行的头版本检查里，0x020c 以上并且带 `LINUX_X86_XLF_KERNEL_64` 标志的走第 651 行的 `grub_relocator64_efi_boot`，relocator 指 GRUB 里管摆跳转前现场的那部分代码，rsi 指的是实模式参数页，rip 是 `code32_start` 加上 `LINUX_X86_STARTUP64_OFFSET` 的和。其余的内核走第 661 行的 `grub_relocator32_boot`，esi 与 esp 指的都是参数页，eip 指向的是 `code32_start`。x86 的路是 GRUB 亲手结束了启动服务再跳内核，与 stub 路上被启动方自己收尾正好构成了两种收尾方式，咱们在讲 UEFI 启动另一份加载器的那一篇里见过它们。

## 走不通的时候

咱们碰上的走不通有四处，第一处是 `bootefi` 给了地址却没给尺寸，而地址上又没有被装载命令登记过的镜像，报错就在 `cmd/bootefi.c` 的第 218 到 224 行出现，`efi_get_image_parameters` 给出的地址对不上，U-Boot 打出的是 `No UEFI binary known at %s`，返回值落在了 `CMD_RET_FAILURE` 上。命令失败以后回的是提示符，EFI 对象表还是好的，所以换一个地址就能重来，带 `:size` 的时候第 210 到 215 行直接认尺寸，坏的 PE 要到 LoadImage 那一步才暴露。

LoadImage 的失败是第二处。地址上的数据不是可辨认的 PE 镜像，或者重定位出了错，`efi_bootbin.c` 的第 183 到 188 行打了 `Loading image failed` 以后 `goto out`，深处的出错点咱们分开数，重定位的错归 `efi_loader_relocate`（`efi_image_loader.c` 第 114 行起），第 133 到 224 行里多处返回的是 `EFI_LOAD_ERROR`。

`efi_load_pe` 自己也有认不得的头要拦，在第 916、928、938 与 994 行返回的是 `EFI_LOAD_ERROR`，`do_bootefi` 的第 231 到 232 行把 `CMD_RET_FAILURE` 交了回去，咱们又回到提示符。

咱们碰到的第三处走不通在看门狗上，它的时限是固件自己设的，咱们谁也拦不住它到点。被启动的镜像五分钟内既没完成也没刷新看门狗，`efi_helper.c` 第 685 行设的定时器到点，进的是 `efi_watchdog_timer_notify`（`lib/efi_loader/efi_watchdog.c` 第 25 到 34 行），打出的是 `EFI: Watchdog timeout`，随后的 `do_reset(NULL, 0, 0, NULL)` 让整板复位。镜像正常退出而不是挂住的话，控制权回到了 U-Boot，`efi_helper.c` 第 716 到 717 行把看门狗清了零，注释写的是 `Control is returned to U-Boot, disable EFI watchdog`。

第四处走不通的是 arm64 上内核没带 EFI stub 的情形，它由 GRUB 侧拦了下来，咱们看它的经过。`linux` 命令给的文件头不是 stub 认的形态，`efi/linux.c` 的第 516 到 518 行对非 x86 架构走 `goto fail`，错误文本还是第 107 到 108 行的那两行。命令带着错回到了 GRUB，因为装载器是没有登记成的，此时再敲 `boot` 的话，报的是 `you need to load the kernel first`（`grub-core/commands/boot.c`，讲 UEFI 启动另一份加载器的那一篇引过这段报错）。

## 终点与交接

两条腿与两条路都走完了，咱们把交接按三个问题清点一遍，接到什么、改了什么、给下一段留下什么。

- 接到的，PC 固件腿：固件装好了 GRUB 的 PE 并递出镜像句柄与系统表，startup.S 的注释自述了这两样，控制台、启动服务、磁盘服务这些都能用，看门狗随后也被 GRUB 关掉了（`grub-core/kern/efi/init.c` 第 118 行）。
- 接到的，U-Boot 腿：U-Boot 已初始化了 EFI 对象表（`cmd/bootefi.c` 第 146 行），设备树挂进了配置表（`efi_bootbin.c` 第 230 行），initrd 装好了（第 234 行），`bootargs` 转成了 load options（第 191 行），GRUB 拿到的两样东西与 PC 固件腿相同。
- 改了的，U-Boot 腿：镜像经 `efi_load_pe` 做了重定位与入口指认（`efi_image_loader.c` 第 972 与 988 行），异常级被切到了非安全态（`efi_helper.c` 第 676 行），看门狗设了五分钟（第 685 行）。
- 改了的，GRUB 侧：GRUB 按 `linux` 命令分了路，arm64 腿上 GRUB 只备了参数，收尾交给了内核，这一句沿用讲 UEFI 启动另一份加载器的那一篇的口径，笔者还没核到。x86_64-efi 腿上常规也是收尾交给内核，走了旧式装载器的时候 GRUB 才亲手结束启动服务再跳。
- 留给下一段的，arm64 腿：控制权沿 `efi_boottime.c` 第 3281 行递进了内核 EFI stub，内核拿到了句柄、系统表与 load options。
- 留给下一段的，x86_64-efi 腿：走了旧式装载器的时候，relocator 跳出以后，rsi 或 esi 指的是实模式参数页（`i386/linux.c` 第 651 与 661 行），内核按 Linux 启动协议（内核与启动程序约好的寄存器与参数摆法）接了手。
- 留给下一段的，U-Boot 腿的回头路：GRUB 如果退出返回，报错回提示符的话走的是 `efi_helper.c` 第 693 到 699 行，第 717 行把看门狗清了零。

## 证据与没核到的事

这一篇的证据咱们照实交代，咱们只看了源码，构建是没有做的，QEMU 与开发板上的运行也没有过，引文与行号都是笔者用 `sed -n` 与 `grep -n` 现取的。

- U-Boot 的 Kconfig 取值链没有跑展开，`CONFIG_CMD_BOOTEFI` 与 `CONFIG_EFI_LOADER` 的默认值按源码字面推定，谁要复核就照起点小节里的行号去查。
- 看门狗五分钟的要求，出处是 `efi_helper.c` 第 678 到 684 行注释转述的 UEFI 2.7 Errata A 7.5，规范原文笔者没核。
- `EFI_CALL` 宏怎样切换调用约定没核，第 3281 行的 x0 与 x1 递法靠 GRUB startup.S 第 25 行的注释互证。
- 内核 EFI stub 在 StartImage 里自己调 ExitBootServices 的说法，内核源码不在本仓，咱们沿用讲 UEFI 启动另一份加载器的那一篇的待核口径。
- x86_64-efi 镜像里 `efi/linux.c` 与 `i386/linux.c` 是否同时编入没核，alias 机制要求两个文件都在，构建系统怎么安排，工作副本答不了。
- 传统 BIOS 腿没有走，进门分腿的地方交代过了，`i386-pc` 目标的入口在 `grub-core/kern/i386/pc/startup.S`，本篇没有采它。

## 全册收束

全册到这里收尾了，咱们把十编的路并成一段话再走一遍，编一带咱们把启动链划段并对照三条链，编二看复位、取指和最早能用的内存，编三从汇编入口走进了 C 与 C++，编四管外设的初始化，编五管镜像从介质到能运行的位置，编六决定启动的是哪一份镜像，检查与校验都排在了这一编，编七把处理器交给了应用或操作系统，编八管固件升级、掉电与救援的全程，编九教咱们核对代码、定位故障和验证结果，编十把三条路径串了起来，通向的是三册源码讲解。

十编走完了，咱们手里的东西落定了，往后咱们拿到一条启动链，咱们会把它划成几段，找得到每一段在源码里的起点与终点，说得出每一段交接时接到什么、改了什么、给下一段留下什么，全册立下的目标就是这个。

总纲管不了的变体也交代一句，各板型、配置与驱动的细节归三册专题，实时操作系统（RTOS）册接的是移植与接手，U-Boot 册接的是板型与驱动，GRUB 册接的是 PC 固件与 GRUB 内部，本篇收住的地方就是 GRUB 册开工的地方，全册收在了这里，咱们 GRUB 册见。
