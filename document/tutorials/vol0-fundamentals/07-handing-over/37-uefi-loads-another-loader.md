---
title: "37 · UEFI 怎样启动另一个加载器，固件启动服务由谁结束"
description: "跟着 GRUB 从固件递进来的入口走到它把另一个 EFI 程序送起来的那一刻，读完能说出 chainloader 与 EFI stub 两条路上固件的启动服务由谁来收尾。"
chapter: 7
order: 37
platform: grub
difficulty: advanced
language: c
tags:
  - grub
  - uefi
  - chainloader
  - efi-stub
---

# UEFI 怎样启动另一个加载器，固件启动服务由谁结束

上一篇咱们跟着 `booti` 走的是[U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](36-u-boot-boots-arm64-linux.md)的那一篇里，U-Boot 把设备树（device tree）、内核参数和 initrd（内核早期要用的文件系统镜像，上一篇标题里的早期文件系统说的就是它）一件件摆好了，最后才把处理器交进内核的入口。本篇咱们换到 UEFI（统一可扩展固件接口，主板上的那一段程序）这一侧，看 GRUB 作为被固件启动的 EFI 程序怎么送起另一个加载器，还有固件的启动服务（UEFI 系统表里装启动期服务的函数表）由谁来结束。

本篇假设咱们会 C 的基本语法，编七以前的几篇都走下来了，汇编咱们只用到取数、存数加一次跳转，读到 `br x2` 的时候笔者把每一步都摆出来。手边要有的是 GRUB 提交 `b07cc37ca64f` 的工作副本，它是浅克隆的，也就是只取提交本身、不带完整历史的一份副本，笔者在它的基础上拿 `sed -n` 与 `nl -ba` 现取引文和行号，构建这件事咱们没有做过，下面的话都来自读源码。

咱们读的项目是 GRUB，它是 PC 上常用的启动程序，管的是启动菜单，常干的活是把操作系统内核带起来。取的提交是 `b07cc37ca64f`，全篇的行号都对着它数，目标三元组里的 `x86_64-efi` 与 `arm64-efi` 各对应一份汇编入口，而两份入口共用同一套 C 代码。本篇只看了源码，构建与运行笔者都没做，引文与行号是对着工作副本现核出来的。

配置这一层咱们要交个底。GRUB 没有 U-Boot 那样的 defconfig，一段代码能不能生效靠的是两层，一层是 configure 的目标三元组，另一层是源码里的条件编译门 `GRUB_MACHINE_EFI`，它是把只该在 EFI 平台编译的代码圈起来的编译期开关。命令的分工按模块来，chainloader 模块装的是 `chainloader` 命令，干的是把另一个 EFI 文件交给固件装载再启动的活儿，linux 模块装的是 `linux` 命令与 `initrd` 命令，至于模块编进核心镜像还是运行时才从 `prefix` 指的目录加载，那是构建时的选择，咱们手里的工作副本是不能构建的，这一步笔者没有核实过，所以目标三元组怎么决定平台目录进镜像，笔者按目录布局推定，没有把它当作已验证的。

## 起点：固件递进来两样东西，入口汇编只做搬运

固件在跳过来以前做了什么，GRUB 的源码里是没有的，`\EFI\BOOT\BOOTX64.EFI` 一类的回退盘约定属固件一侧的知识，所以本篇从 `_start` 接手的地方讲起，固件那一侧只按常识带了一句，规范原文笔者没有核过。咱们要看的入口在 GRUB 提交 `b07cc37ca64f` 的 `grub-core/kern/arm64/efi/startup.S` 第 23 行，`_start` 就是 GRUB 在 EFI 上的复位向量，它做的全是搬运，固件把 GRUB 的 PE 镜像装进内存以后跳到这里（PE 的样子在[裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口](../05-loading-images/25-binary-elf-and-pe-images.md)的那一篇里专门拆过，UEFI 世界通行的就是这个格式），镜像句柄已经放在了 x0，系统表指针放在了 x1，这两件事是第 25 到 26 行的注释自述的，规范口径笔者没有另外核过。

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

这几行咱们逐条认，`ldr x2, efi_image_handle_val` 把存镜像句柄的地址取进 x2，`str x0, [x2]` 把 x0 存了进去，接着的两行用同样两下对付系统表指针，然后取出 `grub_main` 的地址，末尾的 `br x2` 跳了过去，因为这一跳是不打算回来的，栈帧与返回地址就都省了。i386 与 x86_64 的入口在 `grub-core/kern/i386/efi/startup.S` 第 27 行，干的活相同，两个参数改放在栈上的 `4(%esp)` 与 `8(%esp)`，第 29 到 30 行的注释自述了这一点，第 35 行的 `call EXT_C(grub_main)` 把控制权交进 C 世界，后面跟着的 `ret` 平常轮不到执行，原因下一节讲 `grub_main` 的时候说。

两个全局变量的老家在 `grub-core/kern/efi/efi.c`，咱们把它们的住处报一下，第 33 行放的是 `grub_efi_image_handle`，第 36 行放的是 `grub_efi_system_table`，注释写的是 “Filled in by the startup code”，也就是由入口的汇编代码来填。同一段的第 38 到 40 行备着三个协议的 GUID 副本，协议说的是 UEFI 里靠 GUID 认出来的接口表，GUID 是全局唯一的编号，控制台、Loaded Image 与 Device Path 三份各有各的编号，后面要用的 `grub_efi_locate_protocol` 与 `grub_efi_open_protocol` 用的是它们。

## grub_main 接手：模块基址、内嵌配置与关掉的看门狗

咱们进了 C 世界以后，头一个接手的是 `grub_main`，它的本体在 GRUB 提交 `b07cc37ca64f` 的 `grub-core/kern/main.c` 第 303 到 370 行，它的声明带着 `noreturn` 属性，意思是这个函数不按正常的路返回。第 317 行的 `grub_machine_init ()` 在 EFI 平台上落到各架构自己的 init.c，arm64 的在 `grub-core/kern/arm64/efi/init.c` 第 40 到 63 行，i386 的对应实现在 `grub-core/kern/i386/efi/init.c`，结构与它是相同的，只多调了一个 `grub_tsc_init ()`，两边都转手调了 `grub_efi_init ()`，arm64 的版本随后读 `cntfrq_el0` 寄存器，把计时器装了起来（第 47 到 50 行）。

咱们要贴的 `grub_efi_init` 在 `grub-core/kern/efi/init.c` 第 97 到 123 行（提交 `b07cc37ca64f`），整个函数咱们贴出来。

```c
void
grub_efi_init (void)
{
  grub_modbase = grub_efi_section_addr ("mods");
  /* First of all, initialize the console so that GRUB can display
     messages.  */
  grub_console_init ();

  /* Initialize the memory management system.  */
  grub_efi_mm_init ();

  /*
   * Lockdown the GRUB and register the shim_lock verifier
   * if the UEFI Secure Boot is enabled.
   */
  if (grub_efi_get_secureboot () == GRUB_EFI_SECUREBOOT_MODE_ENABLED)
    {
      grub_lockdown ();
      grub_shim_lock_verifier_setup ();
    }

  grub_efi_system_table->boot_services->set_watchdog_timer (0, 0, 0, NULL);

  grub_efidisk_init ();

  grub_efi_register_debug_commands ();
}
```

这个函数做的事咱们挨个认，开头的一件落在第 100 行，节的定位由 `grub_efi_section_addr` 完成，它的本体在 `efi.c` 第 322 到 375 行，从 PE 镜像的节表里找 `mods` 节，基址记进了 `grub_modbase`。第 103 行与第 106 行分别把控制台和内存管理带了起来，咱们在后文里到处能碰到它们的成果。Secure Boot（固件的安全启动机制，跑镜像以前是要过验签的）开着的话，上锁与注册 shim_lock 验证器的活由第 112 到 116 行来做，验证器管的是签名检查，签名是怎么验的，本篇只带到了名字。

第 118 行是咱们最要紧的一行，`set_watchdog_timer (0, 0, 0, NULL)` 把固件的看门狗清了零，看门狗本来是固件开着的计时器，到了期限就会复位机器，GRUB 把它关了，以后 GRUB 哪怕自己挂住了，固件也是不会来复位的。末尾的第 120 与 122 行初始化 EFI 磁盘和调试命令。

咱们回到 `grub_main`，它的中段还有两处值得记，EFI 平台上的欢迎语是不打印的，第 321 到 327 行的 `#ifndef GRUB_MACHINE_EFI` 门把它圈在了外面，注释交代的原因是它会破坏 EFI 上的无闪烁启动。然后模块装好了，`prefix` 与 `root` 也设好了，接着执行内嵌的配置。回到 `grub_main` 的末段，第 359 行的 `grub_register_core_commands ()` 把核心命令登记了，内嵌的配置交给第 363 到 364 行的 `grub_parser_execute`，`load_config` 有内容的时候它才执行，然后第 368 行的 `grub_load_normal_mode ()` 把 normal 模式带起来，菜单与命令行都是它拉起来的，normal 起不来的话，第 369 行的 `grub_rescue_run ()` 让咱们在救援模式里打转。平台侧还挂着一个 `grub_machine_fini`（arm64 的在 init.c 第 53 到 63 行），flags 带 `GRUB_LOADER_FLAG_NORETURN` 的时候它才做事，flags 是 0 的话第 56 到 57 行直接返回。本篇几条主路注册装载器的时候 flags 传的都是 0，x86 旧式路（GRUB 亲手备参数再跳的旧式 Linux 启动路，下面有一节专门走它的）的登记处还留着行内注释，写的是要避开 `grub_console_fini ()`。也就是说 GRUB 跳走以前不拆自己的控制台和磁盘，与下一篇要讲的 U-Boot 跳内核前的清理恰好相反，那边是专门清理过的，宏 `GRUB_LOADER_FLAG_NORETURN` 的值 1 在 `include/grub/loader.h` 第 34 行。

## 三个包装：GRUB 不裸调启动服务表

启动服务的类型定义在 GRUB 提交 `b07cc37ca64f` 的 `include/grub/efi/api.h` 里，第 1342 行定义了 `grub_efi_boot_services_t` 这个类型，系统表结构 `grub_efi_system_table` 占的是第 1603 到 1618 行，第 1615 行的 `boot_services` 指针指向咱们要找的函数表。

成员名是小写的，`load_image` 的签名占第 1240 到 1245 行，往下是 `start_image` 的（第 1248 到 1250 行），再往下第 1262 到 1263 行轮到 `exit_boot_services` 的。咱们正文里写大写的惯用名 LoadImage、StartImage、ExitBootServices，指到代码的时候写小写的成员名，两个说的是一样的东西。

不过 GRUB 的代码不直接打表，三个包装函数的老家在 `grub-core/kern/efi/efi.c` 第 1074 到 1108 行，咱们把 `grub_efi_start_image`（第 1090 到 1100 行）贴出来，它跟 `grub_efi_load_image`（第 1074 到 1088 行）是同构的，成员名与参数表是仅有的两处差别，咱们一眼就能认出来。

```c
grub_efi_status_t
grub_efi_start_image (grub_efi_handle_t image_handle,
		      grub_efi_uintn_t *exit_data_size,
		      grub_efi_char16_t **exit_data)
{
  if (override_loader != NULL)
    return override_loader->start_image (image_handle, exit_data_size,
					 exit_data);
  return grub_efi_system_table->boot_services->start_image (
      image_handle, exit_data_size, exit_data);
}
```

三个包装的形状是一样的，咱们盯着 `override_loader` 看分岔，里面装着注册进来的替身就走替身，指针空着就取 `grub_efi_system_table->boot_services` 的成员直接调固件。替身机制是给 Secure Boot 下的 shim 用的，`override_loader` 的本体在第 1053 行，注册的入口 `grub_efi_register_loader` 占第 1055 到 1062 行，`unload_image` 的包装在 `efi.c` 第 1102 到 1108 行。本篇的两条主路不带 shim，所以 `override_loader` 一直是 NULL，结果每一下都直达固件。按 `api.h` 的签名，`load_image` 收的是六个参数，设备路径、源缓冲、大小与出参的句柄都在里面，PE 镜像怎么解释是固件的事，咱们不用替它操心。

## chainloader 命令：装载这一步交给固件的 LoadImage

咱们看 chainloader 模块，它把 `chainloader` 命令登记在 GRUB 提交 `b07cc37ca64f` 的 `grub-core/loader/efi/chainloader.c` 第 432 到 437 行，命令的正文 `grub_cmd_chainloader` 占的是同文件第 210 到 428 行，参数是要启动的那个 EFI 文件。第 237 行的 `grub_file_open` 按类型 `GRUB_FILE_TYPE_EFI_CHAINLOADED_IMAGE` 把文件打开。

文件打开了，接着咱们要看设备从哪来，第 242 到 273 行拿的是装载设备的 EFI 设备路径，`make_file_path`（第 132 到 208 行）把 GRUB 的 `(hd0,gpt1)/efi/boot/x.efi` 说法翻成 EFI 的设备路径节点串，第 275 到 281 行还查了文件非空。文件的内容要进一块可执行的内存，第 284 到 286 行用启动服务的 `allocate_pages` 按 `GRUB_EFI_LOADER_CODE` 类型分页，第 296 到 303 行把文件读了进去。x86 上第 305 到 339 行有个 Mach-O fat 二进制的分支，挑的是当前架构的片，普通的 EFI 文件不命中，整段跳了过去。

到了第 341 行，路分了岔，咱们把这几行贴出来。

```c
  image_handle = grub_efi_get_last_verified_image_handle ();
  if (image_handle == NULL)
    {
      status = grub_efi_load_image (0, grub_efi_image_handle, file_path,
				boot_image, size, &image_handle);
      if (status != GRUB_EFI_SUCCESS)
	{
	  if (status == GRUB_EFI_OUT_OF_RESOURCES)
	    grub_error (GRUB_ERR_OUT_OF_MEMORY, "out of resources");
	  else
	    grub_error (GRUB_ERR_BAD_OS, "cannot load image");

	  goto fail;
	}
    }
```

这一段咱们对着代码认，`grub_efi_get_last_verified_image_handle` 是问验证器有没有留下的已验证镜像句柄，Secure Boot 验证过的内核走到这一步的时候句柄已经备好了（`grub-core/kern/efi/sb.c` 第 265 到 277 行的函数，取走一次就清了空，注释自述的是移交所有权）。句柄是 NULL 的话才走第 344 到 345 行的 `grub_efi_load_image`，这一下就是固件的 LoadImage，源缓冲与大小是直接递过去的，PE 怎么解释是固件的事。失败的出口在第 346 到 354 行，状态码是 `GRUB_EFI_OUT_OF_RESOURCES` 的话报 “out of resources”，其余的报 “cannot load image”，两路最后的去向都是 `goto fail`。

装载成功以后还有两件收尾的事，第 360 到 366 行取回的是 `loaded_image`，`device_handle` 由它补上了，第 357 到 359 行的注释解释了原因，从内存装载的时候 LoadImage 不替咱们设设备句柄。命令行参数转成 UTF-16 填进了 `load_options`，第 398 到 403 行把源缓冲的页释放掉，因为固件在 LoadImage 的时候就复制过了，然后第 405 行的 `grub_loader_set_ex` 把启动函数与镜像句柄登记进装载器，命令就返回了。到这里被启动的镜像还没有运行，它在等的是 `boot` 命令。

## boot 命令与 grub_loader_boot：交接的统一入口

装载器的登记与触发分在两个文件里。登记函数 `grub_loader_set_ex` 在 GRUB 提交 `b07cc37ca64f` 的 `grub-core/commands/boot.c` 第 145 到 160 行，收的是 boot、unload 两个函数指针加一个 context，要是登记过旧的装载器，就卸掉旧的再存新的（第 151 到 152 行），`boot` 命令的正文 `grub_loader_boot` 占的是同文件第 189 到 220 行，咱们把开头的部分贴出来。

```c
grub_err_t
grub_loader_boot (void)
{
  grub_err_t err = GRUB_ERR_NONE;
  struct grub_preboot *cur;

  if (! grub_loader_loaded)
    return grub_error (GRUB_ERR_NO_KERNEL,
		       N_("you need to load the kernel first"));

  grub_machine_fini (grub_loader_flags);

  for (cur = preboots_head; cur; cur = cur->next)
    {
      err = cur->preboot_func (grub_loader_flags);
      if (err)
	{
	  for (cur = cur->prev; cur; cur = cur->prev)
	    cur->preboot_rest_func ();
	  return err;
	}
    }
  err = (grub_loader_boot_func) (grub_loader_context);
```

这一段咱们逐句认，没装载镜像的话第 195 到 197 行就报 “you need to load the kernel first”，第 199 行的 `grub_machine_fini (grub_loader_flags)` 因为 flags 传的是 0，在 EFI 平台上立即返回了。第 201 到 210 行按的是次序，preboot 钩子是一个一个跑的，谁失败就倒回去让前面的钩子恢复现场，第 211 行的 `(grub_loader_boot_func) (grub_loader_context)` 才是真正的交接，chainloader 路上登记的是 `grub_chainloader_boot`，EFI stub 路上登记的是 `grub_linux_boot`。这一行不返回的话 GRUB 的使命就结束了，返回的话就接着跑钩子的恢复函数，把错误带回了命令层。

咱们接着看 chainloader 这一路，它的启动函数在 GRUB 提交 `b07cc37ca64f` 的 `grub-core/loader/efi/chainloader.c` 第 65 到 102 行，镜像句柄是 `grub_chainloader_boot` 从 context 里取回来的，第 75 行的 `grub_efi_start_image (image_handle, &exit_data_size, &exit_data)` 就是 StartImage，固件跳进被启动镜像的入口，把镜像句柄与系统表递了过去。按 UEFI 的交接约定，被启动的镜像是不返回的，要返回的话带状态码与 exit data。

返回的是非成功状态码的话，第 78 到 93 行把 UTF-16 的 exit data 转成 UTF-8 报成 GRUB 的错误，有内容的转码报出，空的报 “unknown error”，第 96 到 97 行释放 exit data 的池内存，第 99 行的 `grub_loader_unset ()` 把装载器的登记清掉。之后控制权沿着 `grub_loader_boot` 的恢复路径回到命令层，GRUB 还是活的，咱们换一个启动项再试的路也还留着。

要紧的事咱们在这里记一笔，chainloader 这一路上 GRUB 自己是不调 ExitBootServices 的，启动服务的结束归被启动的那一方。要是它调过了再退回来，启动服务就已经失效了，对面退回来以后 GRUB 的处境，源码里是没有防护代码的，这件事咱们照实记下，也不会把它写成有防护的样子。

## EFI stub 内核：linux 命令走的是同一条 StartImage 路

咱们要看的第二条路是 EFI stub，linux 模块把 `linux` 与 `initrd` 命令登记在 GRUB 提交 `b07cc37ca64f` 的 `grub-core/loader/efi/linux.c` 第 601 到 608 行，这一路启动的内核自己就是 EFI 程序，这类内核的行话叫 EFI stub，意思是内核镜像里自带了一段当 EFI 程序用的入口。`linux` 命令要求内核是带 stub 的 PE 镜像，第 106 到 108 行查的是文件头 `code0` 的头两个字节是不是 `GRUB_PE32_MAGIC`，对不上的话就报 `plain image kernel not supported - rebuild with CONFIG_(U)EFI_STUB enabled`。第 537 行分了内存把整颗内核读进去，命令行存进了 `linux_args`，登记装载器的位置在第 572 到 576 行，flags 传的是 0。

boot 命令接进来的是 `grub-core/loader/efi/linux.c` 里的 `grub_linux_boot`（第 269 到 279 行），x86 以外的平台上它调的是同文件的 `finalize_params_linux`，把 initrd 的地址写进设备树（device tree）里 `/chosen` 底下的 `linux,initrd-start` 与 `linux,initrd-end`（属性写入在同文件第 172 到 179 行），设备树是描述板上有什么硬件的那棵数据结构，内核回头来取的就是它们。然后的事在同文件的 `grub_arch_efi_linux_boot_image`（第 193 到 267 行）里，咱们看它的核心段。

```c
  grub_dprintf ("linux", "linux command line: '%s'\n", args);

  /* Convert command line to UTF-16. */
  loaded_image = grub_efi_get_loaded_image (image_handle);
  if (loaded_image == NULL)
    {
      grub_error (GRUB_ERR_BAD_FIRMWARE, "missing loaded_image proto");
      goto unload;
    }
  args_len = grub_strlen (args);
  len = (args_len + 1) * sizeof (grub_efi_char16_t);
  loaded_image->load_options =
    grub_efi_allocate_any_pages (GRUB_EFI_BYTES_TO_PAGES (len));
  if (!loaded_image->load_options)
    return grub_errno;

  len = grub_utf8_to_utf16 (loaded_image->load_options, len,
			    (grub_uint8_t *) args, args_len, NULL);
  /* NUL terminate. */
  ((grub_efi_char16_t *) loaded_image->load_options)[len++] = 0;
  loaded_image->load_options_size = len * sizeof (grub_efi_char16_t);

  grub_dprintf ("linux", "starting image %p\n", image_handle);
  status = grub_efi_start_image (image_handle, 0, NULL);
```

这一段的前后咱们补两句，同文件的第 207 到 223 行造的是内存映射的设备路径，起止地址指的是内核所在的内存，问过已验证句柄、没有的话才把内存里的内核交给固件。贴出来的几行里，命令行经 `grub_utf8_to_utf16` 转成了 UTF-16 写进 `loaded_image->load_options`，末尾补了零，然后第 256 行的 `grub_efi_start_image (image_handle, 0, NULL)` 就是 StartImage。成功的话 GRUB 是不再返回的，第 258 行的注释自述了这一点，原文写的是 “When successful, not reached”，紧跟着的代码只在内核 stub 出错返回的时候才执行，报出的是 “start_image() returned 0x...” 这样的错误，把 `load_options` 也释放了，第 264 行的 `grub_efi_unload_image` 把镜像卸掉。也就是说这一路的收尾归内核，按 EFI stub 的约定，ExitBootServices 是 stub 亲手调的，这是内核侧的知识，咱们手里的源码是核不到的，笔者按约定转述，不当它是已验证的。

咱们在 x86 上还看得到前面交代过的 x86 旧式路，内核头检查没过的，或者 `initrd_use_loadfile2` 是假的时候，走的是 `grub_cmd_linux_x86_legacy`（`fallback:` 标号在第 530 行）进的就是它。initrd 的新通道是 LoadFile2 协议，`initrd` 命令把一个假协议装到句柄上了，内核回头来取的就是它，协议的本体与安装的代码也在 `grub-core/loader/efi/linux.c` 里，initrd 在 U-Boot 一侧是怎么传的，开头链接的那一篇里讲过，LoadFile2 的细节本篇只带了位置。

## x86 旧式路：GRUB 亲手调 ExitBootServices，收完了再跳

标题后半句的答案落在本节。全仓 `->exit_boot_services` 的调用点只有 `grub-core/kern/efi/mm.c` 第 273 行一处，笔者拿 `grep -rn` 对着工作副本核过，包装它的函数名是 `grub_efi_finish_boot_services`（第 234 到 312 行），有的资料把包装函数写成 `grub_efi_exit_boot_services`，这个提交里没有叫这个名字的函数，只有 `include/grub/autoefi.h` 第 29 行的宏映射提到它，那个头文件按源码注释的自述，装的是让同一份代码在真 EFI 与它的模拟层 efiemu 上都编译得了的抽象，宏把 autoefi 打头的名字映射到对应平台的实现，咱们别拿它指 `mm.c` 的包装。走这一路的装载器得由 GRUB 亲手备好交接现场，x86 的旧式 Linux、BSD、multiboot、ia64 的 Linux 与 Xnu 是名单上的几家，其余的路都把收尾交给了被启动的一方。

包装函数把拿内存图与退启动服务包成了一个循环，咱们把循环体贴出来。

```c
  while (1)
    {
      if (grub_efi_get_memory_map (&finish_mmap_size, finish_mmap_buf, &finish_key,
				   &finish_desc_size, &finish_desc_version) < 0)
	return grub_error (GRUB_ERR_IO, "couldn't retrieve memory map");

      if (outbuf && *outbuf_size < finish_mmap_size)
	return grub_error (GRUB_ERR_IO, "memory map buffer is too small");

      finish_mmap_buf = grub_malloc (finish_mmap_size);
      if (!finish_mmap_buf)
	return grub_errno;

      if (grub_efi_get_memory_map (&finish_mmap_size, finish_mmap_buf, &finish_key,
				   &finish_desc_size, &finish_desc_version) <= 0)
	{
	  grub_free (finish_mmap_buf);
	  finish_mmap_buf = NULL;
	  return grub_error (GRUB_ERR_IO, "couldn't retrieve memory map");
	}

      b = grub_efi_system_table->boot_services;
      status = b->exit_boot_services (grub_efi_image_handle, finish_key);
      if (status == GRUB_EFI_SUCCESS)
	break;
```

循环的走法咱们一步一步认，第 253 到 255 行拿了一次内存图，探的是尺寸，第 260 行分好的缓冲等着装图，第 264 到 265 行把图再拿了一遍，这回拿准的是 `finish_key`，它是要递给固件的凭据。第 272 与 273 行取出的就是启动服务表，调的是 `exit_boot_services (grub_efi_image_handle, finish_key)`，全仓的调用点就落在这里。固件是可能以 `GRUB_EFI_INVALID_PARAMETER` 拒绝这一下的，这层因果的规范口径笔者没有核过，代码能核到的行为在下面一段里。

咱们把剩下的分支也看完，`INVALID_PARAMETER` 这样的返回不算失败，GRUB 把它接住了，释放了缓冲，打印的是 “Trying to terminate EFI services again”，接下来的循环就重来一轮，别的错误码在第 277 到 282 行里是直接失败的。成功了才跳出循环，第 288 行把 `grub_efi_is_finished` 置了 1，图的尺寸、缓冲、key 与描述符信息也抄给了出参，第 304 行把 `grub_mm_add_region_fn` 清成了 NULL，意思是 GRUB 从此不能再向固件要内存了。`grub_efi_is_finished` 反过来还是 `grub_efi_get_memory_map` 的门，标志置了位以后就不再碰固件，控制台与 relocator 的分岔靠的也是它，relocator 是 GRUB 里备好最终一跳、把跳转代码搬到目标地址的那套机制，下面 x86 旧式路用的就是它，对 Apple 固件还多一步调 `stop_broadcom ()` 断网卡电的代码，非 Apple 的平台没有这一步。

x86 旧式 Linux 的这一路在 `grub-core/loader/i386/linux.c`，咱们能看到的 `grub_linux_boot` 的 EFI 段占第 598 到 641 行，整段装在 `#ifdef GRUB_MACHINE_EFI` 的编译门里，GRUB 在这里亲自备的是 x86 Linux 的实模式参数页，第 583 到 588 行抄进实模式内存的是 `linux_params`，命令行的指针也填好了，e820 内存表也在后面填了，e820 是 Linux 这边认的一种内存表格式。第 606 到 607 行调的就是 `grub_efi_finish_boot_services`，固件的启动服务到这一下就结束了，参数的写法跟着内核头的版本走，按 0x0208、0x0206、0x0204 三档写进 `setup` 头的 `efi_info`，三档都不满足的话 `efi_info` 一个字都不写，报错也是没有的，这样的内核 EFI 参数就传不出去了（第 615 到 639 行的分支数出来的），交接的本体在后面，64 位的内核是头部带 `LINUX_X86_XLF_KERNEL_64` 标志、版本又不低于 `0x020c` 的两个条件都成立的话，走的是第 643 到 653 行的 `grub_relocator64_efi_boot`，rsi 指的是实模式参数页，否则走 32 位路的 `grub_relocator32_boot`，esi 指的也是参数页，两条都是 relocator 的汇编跳出去，是不回来的。这一路失败的话错误就交回了 `grub_loader_boot`，boot 命令就失败了，启动服务是没有结束的，GRUB 是完整可用的，至于时机为什么掐在马上要跳的那一刻，原因是服务一结束 GRUB 就不能分内存了，参数页备好了再退服务，顺序是不能反的。

## 走不通的时候：两条退路两条结果

装载失败是咱们在 chainloader 那一段见过的，参数不是固件认的 PE 镜像，或者内存不够分页的时候，LoadImage 就返回了非成功的状态码，出口是 `grub-core/loader/efi/chainloader.c` 第 344 到 354 行的。`fail` 段的清理是关文件、关设备、释放已分的页与路径缓冲、`UnloadImage`，命令带着错误回到 GRUB 的提示符，启动服务是没人碰过的，换一个文件再试就是了。结束服务的失败是另一种情形，内存图要是拿不到的话，`grub_efi_finish_boot_services` 在第 255 与 269 行就返回了，ExitBootServices 返回了 `GRUB_EFI_INVALID_PARAMETER` 以外的错误也是出口，报的错误有两样，内存图的错是 `couldn't retrieve memory map`，服务退不掉的错是 `couldn't terminate EFI services`，这一路失败的话启动服务是留着的，GRUB 是完整可用的。

StartImage 送进去的镜像自己退了出来也是失败，入口不是 EFI 程序的正确形态，或者镜像主动地 exit 了。处理它的代码咱们在 chainloader 那一段看过了，第 76 到 94 行接的是状态码，第 99 行清的是登记，GRUB 的菜单还在。对面没调 ExitBootServices 是这一路的前提，碰了的话就不是这个结果，防护的代码源码里是没有的，EFI stub 内核在 StartImage 里出错返回了也是一样，第 258 行的注释把成功不返回这件事写明了。

## 终点与交接：谁收尾，两条路两个答案

接到的东西咱们数一遍，镜像句柄与系统表是固件递进来的（arm64 `startup.S` 第 25 到 26 行的注释自述过），控制台、启动服务、运行服务都是可用的，看门狗在 `grub_efi_init` 第 118 行被关掉了，此后 GRUB 哪怕挂住了，固件也是不会来复位的。交出去的分两派，chainloader 与 EFI stub 这两路是在 StartImage 里把控制权交给新镜像的，新镜像拿自己的镜像句柄、系统表与 `load_options`，GRUB 是不再参与的，除非对面自己返回了。x86 旧式路是 GRUB 收完尾再跳的，`ExitBootServices` 已经调过了（`mm.c` 第 273 行），启动服务是作废了的，运行服务还是可用的，`grub_reboot` 用的是运行服务的 `reset_system`（`efi.c` 第 166 到 175 行），内核在 relocator 跳转后拿 rsi 或 esi 指着的参数页。几条路注册装载器的 flags 都是 0，GRUB 的控制台与磁盘都不拆，与下一篇 U-Boot 跳内核前的清理刚好凑成对照，下一篇咱们就去读[定时器、中断和设备的内存读写怎么停用或移交，缓存何时要处理](38-stopping-timers-irq-dma-cache.md)的那一篇里，看 U-Boot 关中断、关缓存、停设备的那几步。

本篇咱们只看了源码，构建是没有做的，QEMU 里的观察也是没有的，固件侧怎么装载 GRUB、EFI 传参约定的规范口径、stub 亲手调 ExitBootServices 的细节，笔者都是按推定或约定转述的，源码里核不到的地方都在正文标了，没有一处是当已验证写的。
