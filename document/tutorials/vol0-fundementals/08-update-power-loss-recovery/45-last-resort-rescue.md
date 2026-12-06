---
title: "45 · 所有应用镜像都不可用时，还有哪一段能带设备进入救援"
description: "跟着 MCUboot 读主槽验不过以后的失败出口与 Zephyr 集成层的三选一，再看 GRUB 把救援段挂在主函数收尾、U-Boot 只把 bootcmd 换成 altbootcmd，读完就能说出三家在镜像全坏时各自剩下的最后一段。"
chapter: 8
order: 45
platform: mcuboot
difficulty: intermediate
language: c
tags:
  - rescue
  - mcuboot
  - grub
  - u-boot
---

# 所有应用镜像都不可用时，还有哪一段能带设备进入救援

本篇接着上一篇的收尾往下读。上一篇[回到可用旧版与拒绝未经允许的降级有什么区别](../08-update-power-loss-recovery/44-rollback-vs-anti-rollback.md)的落点在把关上，安全计数器容得下的时候，回退还能把主槽交回可用的旧版，本篇读的是它的反面，把关做完了，两个槽的可用镜像一个都不剩，剩下的路设备还能落到哪一段去。咱们假设读者会 C 的基本语法，命令行用过了，读过[从复位到首个任务或内核入口：一条启动链怎么划段](../01-boot-map/01-splitting-the-boot-chain.md)或者写过等价的 Cortex-M 最小固件，槽位、主槽、副槽与换版的说法编8《固件升级、掉电与救援》里已经用熟了，救援这个词咱们在这里交代一回，说的是所有镜像都不能用时还能进的那一段。

咱们读的是三个项目在三份固定提交上的工作副本。MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，而底下要配一个移植层，咱们读它提交 `e78d55046bc3`，失败出口所在的文件是 `boot/bootutil/src/loader.c`。Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面，就在 `boot/zephyr/` 的目录里，集成层的救援入口咱们读 `boot/zephyr/main.c`。GRUB 咱们读提交 `b07cc37ca64f`，救援 shell 的实现在 `grub-core/kern/rescue_reader.c` 与 `grub-core/kern/rescue_parser.c`，U-Boot 咱们读提交 `40bafcab3bea`，入口所在的文件是 `common/autoboot.c`。行号都对的是同一个提交，MCUboot 的主路按换版路径加主槽校验开启来讲，救援主线按串口恢复的开关 `CONFIG_MCUBOOT_SERIAL` 与无应用留守的开关 `CONFIG_BOOT_SERIAL_NO_APPLICATION` 都开启来讲，笔者没有构建过任何一个项目，下面的话都来自读源码。

三家的答案长得不一样，名字咱们也不混着叫。MCUboot 那边的叫法是串口恢复模式，设备在串口上等的就是收新镜像的命令，GRUB 那边的叫法是救援模式，提示符咱们照原文写 `grub rescue> `，U-Boot 那边没有可进的模式，有的只是一次换词，要执行的环境变量从 `bootcmd` 换成 `altbootcmd`。咱们按 MCUboot、GRUB、U-Boot 的顺序走，每一家看到的是它自己的最后一段。

## MCUboot 主槽验不过，收尾只剩失败一条出口

MCUboot 的主循环在换版函数 `context_boot_go()` 里挨个镜像做判定，`boot_go()` 在外头把它包了一层，副槽出事的时候换版流程还有活可干，主槽是平常要启动的槽位，它出事就没有候选可换了。失败出口的原文笔者抄在下面，出处咱们写全，MCUboot 的提交是 `e78d55046bc3`，用的文件是 `boot/bootutil/src/loader.c`，行号取的是主循环里的第 2165 到 2183 行，配置的条件是 `MCUBOOT_VALIDATE_PRIMARY_SLOT`。

```c
#ifdef MCUBOOT_VALIDATE_PRIMARY_SLOT
#ifdef BOOT_BOOTSTRAP_VALIDATE_PRIMARY_ONCE
        if (BOOT_SWAP_TYPE(state) == BOOT_SWAP_TYPE_NONE &&
            state->primary_validated[BOOT_CURR_IMG(state)]) {
            FIH_SET(fih_rc, FIH_SUCCESS);
        } else
#endif
        {
            FIH_CALL(boot_validate_slot, fih_rc, state, BOOT_SLOT_PRIMARY, NULL, 0);
        }
        /* Check for all possible values is redundant in normal operation it
         * is meant to prevent FI attack.
         */
        if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS) ||
            FIH_EQ(fih_rc, FIH_FAILURE) ||
            FIH_EQ(fih_rc, FIH_NO_BOOTABLE_IMAGE)) {
            FIH_SET(fih_rc, FIH_FAILURE);
            goto out;
        }
```

`FIH` 开头的宏是 MCUboot 防故障注入加固的写法，返回值要经过成对的宏来比，这套机制咱们不展开，把它当成带加固的失败值与死循环来读就好。开了校验的时候，第 2173 行的 `FIH_CALL` 对主槽走完整验证，注释自述把可能的取值都查一遍防的是故障注入攻击，所以不是 `FIH_SUCCESS` 的三个结果都收进同一个出口，置了 `FIH_FAILURE` 就 `goto out`（第 2181 到 2182 行），主循环以失败收场（第 2240 行的 `FIH_RET`）。空槽与坏镜像的差别在这里分不出来，头部擦净的槽，或者带了 `IMAGE_F_NON_BOOTABLE` 标志的槽，算的都是没有可启动镜像，返回的是 `FIH_NO_BOOTABLE_IMAGE`（`boot_validate_slot()` 里第 624 到 626 行的判词），所以副槽坏的时候还有换版动作可做，主槽坏的时候连起点都没有。

## FAIL 分支还能收场，PANIC 分支只能停机

主循环里的分支名字咱们要分清，`BOOT_SWAP_TYPE_FAIL` 处理的是副槽无效而且已经擦掉的收尾，它补写的标志是 image_ok，为的是下一轮别再起一次回退（`loader.c` 第 2100 到 2112 行），补写失败了就改判 PANIC（第 2109 行），没见过的换版类型也归 PANIC（第 2114 到 2115 行的 `default`）。PANIC 的判定与死循环笔者抄在下面，出处还是 `loader.c` 的第 2114 到 2124 行。

```c
        default:
            BOOT_SWAP_TYPE(state) = BOOT_SWAP_TYPE_PANIC;
        }

        if (BOOT_SWAP_TYPE(state) == BOOT_SWAP_TYPE_PANIC) {
            BOOT_LOG_ERR("panic!");
            ASSERT(0);

            /* Loop forever... */
            FIH_PANIC;
        }
```

进了 PANIC 就打日志、走断言然后落 `FIH_PANIC`（第 2119 到 2123 行），它的展开有两款，默认的款式是 `while (1) {}`（`fault_injection_hardening.h` 第 144 行），开了 `FIH_ENABLE_GLOBAL_FAIL` 就换成两条自跳转指令构成的 `fih_panic_loop()`（`fault_injection_hardening.c` 第 74 到 77 行）。这一段处理的都是副槽出事而主槽还活着的情形，走完了还能照常启动主槽，真正的两槽全坏在上一节的出口已经带失败返回了，到不了咱们这里。

## 集成层三选一，默认的结局是原地停机

把失败变成救援动作的是 Zephyr 的集成层，`loader.c` 自己只有失败的一条分支。`main()` 调 `boot_go` 的位置在 `boot/zephyr/main.c` 的第 363 到 366 行，失败以后落到三选一的处理里，出处咱们写全，MCUboot 的提交是 `e78d55046bc3`，用的就是这个文件，行号取的是第 430 到 451 行，笔者抄在下面。

```c
    if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
        BOOT_LOG_ERR("Unable to find bootable image");

        mcuboot_status_change(MCUBOOT_STATUS_NO_BOOTABLE_IMAGE_FOUND);

#ifdef CONFIG_BOOT_SERIAL_NO_APPLICATION
        /* No bootable image and configuration set to remain in serial
         * recovery mode
         */
        boot_serial_enter(0);
#elif defined(CONFIG_BOOT_USB_DFU_NO_APPLICATION)
        rc = boot_usb_dfu_enable();
        if (rc && rc != -EALREADY) {
            BOOT_LOG_ERR("Cannot enable USB");
        } else {
            BOOT_LOG_INF("Waiting for USB DFU");
            boot_usb_dfu_wait(K_FOREVER);
        }
#endif

        FIH_PANIC;
    }
```

失败返回打的头一条日志说找不到可启动镜像（第 431 行），跟着上报的是找不到镜像的状态（第 433 行），然后按配置走三选一的分支。开了 `CONFIG_BOOT_SERIAL_NO_APPLICATION`，进的才是串口恢复模式（第 439 行），开了 USB DFU 那一路的开关就初始化 USB 等着图送进来（第 440 到 447 行），两个开关都没开的话，落的就是 `FIH_PANIC`（第 450 行）。USB 一路的开关定义在 `boot/zephyr/Kconfig` 的第 1162 到 1166 行，帮助文本写的与串口一路是同一个意思，本篇的救援主线按串口恢复与无应用留守两个开关都开启来讲，USB 一路咱们点到为止。

## 串口恢复模式进了门就不返回，在串口上等新镜像

串口恢复模式是 MCUboot 那边的最后一段，进门的函数 `boot_serial_enter()` 自述进入以后永不返回（`boot/zephyr/main.c` 第 165 到 186 行），它打日志说进入了串口恢复模式，初始化了控制台以后调 `boot_serial_start()`，收图循环的入口在 `boot/boot_serial/src/boot_serial.c` 的第 2048 到 2063 行，注释的原话说它在串口上等着读，等着收到从串口送来的镜像。收图用的协议叫 MCUmgr，是 MCUboot 用来收命令与新镜像的管理协议，本篇只核到收图循环的入口，帧格式与命令集咱们没有核，所以协议的细节咱们不展开。控制台初始化失败的情形，或者收图进程意外返回的情形，落的都是 `FIH_PANIC`（`main.c` 第 185 与 212 行），配置了静默超时的构建里，超时了就冷复位（`main.c` 第 204 行），注释交代的理由是：收图回来没有代码去收拾已完成的 MCUmgr 会话，开发者观察到返回的动作会把 Cortex-M0+ 卡死，BOOT_MODE 标志进门的时候就清掉了，所以下次启动会直接进应用。

没有应用的情形之外，进门还有别的触发源可以选，GPIO 的开关、复位引脚、BOOT_MODE 标志与开机等待窗口，行号笔者都核到了（`main.c` 第 280 到 297、380 到 418 行），组合的效果咱们没有逐一追，本篇一笔带过了。串口恢复做的不是修复，它只是让一块本来只能停机的板子重新具备收图的能力，收完的镜像要不要启动，回到主槽验证的流程重来。

## GRUB 把救援段挂在主函数的收尾

GRUB 的救援段不用配置去开，它直接挂在主函数的末尾。它的 `grub_main()` 从第 303 行起，收尾的几行笔者抄在下面，出处咱们写全，GRUB 的提交是 `b07cc37ca64f`，用的文件是 `grub-core/kern/main.c`，行号取的是第 361 到 370 行。

```c
  grub_boot_time ("Before execution of embedded config.");

  if (load_config)
    grub_parser_execute (load_config);

  grub_boot_time ("After execution of embedded config. Attempt to go to normal mode");

  grub_load_normal_mode ();
  grub_rescue_run ();
}
```

最后两步是固定的顺序，笔者把它们数给咱们看，`grub_load_normal_mode()` 占的是第 368 行，`grub_rescue_run()` 占的是第 369 行，后者的声明带 `noreturn`（`include/grub/reader.h` 第 27 行），所以救援段就是 GRUB 的终点。normal 模式加载成功的时候，函数进了菜单或者命令行的长循环不再返回，救援段就永远轮不到了，加载失败的时候它正常返回，设备就落到救援段了。内嵌配置的执行在第 363 到 364 行，成败都不改变收尾的顺序，预装模块在第 341 行的 `grub_load_modules()` 装进来，核心命令的注册在第 359 行，救援 shell 继承的是这些命令。

normal 是怎么没的，咱们看加载函数的三步（`main.c` 第 231 到 243 行），`grub_dl_load("normal")` 做的是尝试装模块（第 236 行），装不上了就由 `grub_print_error()` 把错误打出来，把 `grub_errno` 清了零（第 239 到 240 行），然后走的是 `grub_command_execute("normal", 0, 0)`（第 242 行）。命令查找的实现在 `include/grub/command.h` 的第 120 到 127 行，表里没有 `normal` 的话，返回的就是 `GRUB_ERR_FILE_NOT_FOUND`（第 126 行），函数返回了，`grub_main()` 就落到救援段了。normal 命令的注册者是 normal 模块自己（`grub-core/normal/main.c` 第 556 到 557 行），注释原话说它是为救援模式注册的，所以咱们用加载不到当条件来讲，镜像里一定嵌着 normal 之类的话咱们不说，构建的配置不在本仓。

## 救援 shell 只有四个核心命令，别的靠模块补

救援 shell 的实现在 `grub-core/kern/rescue_reader.c` 与 `grub-core/kern/rescue_parser.c`，前者管的是读取与主循环，后者管的是解析，入口的主循环笔者抄在下面，出处咱们写全，GRUB 的提交是 `b07cc37ca64f`，用的文件是 `rescue_reader.c`，行号取的是第 78 到 94 行。

```c
void __attribute__ ((noreturn))
grub_rescue_run (void)
{
  /* Stall if the CLI has been disabled */
  if (grub_is_cli_disabled () || grub_is_cli_need_auth ())
    {
      grub_printf ("Rescue mode has been disabled...\n");

      do
	{
	  /* Do not optimize out the loop. */
	  asm volatile ("");
	}
      while (1);
    }

  grub_printf ("Entering rescue mode...\n");
```

编译时禁了 CLI 或者要求认证的镜像，走到同一个入口打的一句是救援模式已被禁用，然后停在空转的循环里（第 81 到 92 行），咱们连四个核心命令也用不上，与 MCUboot 那边的死循环同构，安全配置宁可停机也不给残缺的入口。没禁的时候打 `"Entering rescue mode..."`（第 94 行）进读行循环（第 96 到 111 行），每轮打印累积的错误，读完了一行就交给 `grub_rescue_parse_line()`（第 108 行），提示符在读取函数里（第 40 行的 `"grub rescue> "`，续行的提示符是 `"> "`）。解析器把首词当的是命令名，查的地方是全局命令表（`rescue_parser.c` 第 72 行），查到了就执行，查不到打未知命令的提示（第 79 行），单参数带等号的形式当环境变量赋值处理（第 52 到 63 行）。表里此时有什么，咱们看核心命令的注册（`grub-core/kern/corecmd.c` 第 176 到 192 行）。

```c
void
grub_register_core_commands (void)
{
  grub_command_t cmd;
  cmd = grub_register_command ("set", grub_core_cmd_set,
			       N_("[ENVVAR=VALUE]"),
			       N_("Set an environment variable."));
  if (cmd)
    cmd->flags |= GRUB_COMMAND_FLAG_EXTRACTOR;
  grub_register_command ("unset", grub_core_cmd_unset,
			 N_("ENVVAR"),
			 N_("Remove an environment variable."));
  grub_register_command ("ls", grub_core_cmd_ls,
			 N_("[ARG]"), N_("List devices or files."));
  grub_register_command ("insmod", grub_core_cmd_insmod,
			 N_("MODULE"), N_("Insert a module."));
}
```

核心命令的数目是四个，咱们挨个看，管环境变量的是 `set` 与 `unset`，列设备或者文件的活归 `ls`，往命令表里补装模块的活归 `insmod`，再加预装模块注册的命令，文档的口径与此一致（`docs/grub.texi` 第 6229 到 6233 行）。所以救援 shell 是残缺的命令行，而算不上最小系统，文件系统读得了，不过模块得靠补装，变量也改得了，补齐了模块才谈得上下一步，`insmod` 正是它自我修复的口子。

## U-Boot 不换模式，只把要执行的词换掉一次

U-Boot 那边没有可进的模式，`main_loop()` 干的三件事排成一列，头一件是取命令串（`common/main.c` 第 71 行的 `bootdelay_process()`），接下来的一件是自动执行（第 75 行的 `autoboot_command()`），最后的一件事是进交互 shell（第 86 行的 `cli_loop()`）。取命令串的头一件事是数数（`common/autoboot.c` 第 452 到 457 行的 `bootcount_inc()`），然后按情形走三选一的路，笔者把选词的原文抄在下面，出处咱们写全，U-Boot 的提交是 `40bafcab3bea`，用的文件是 `autoboot.c`，行号取的是第 476 到 484 行。

```c
#ifdef CONFIG_POST
	if (gd->flags & GD_FLG_POSTFAIL) {
		s = env_get("failbootcmd");
	} else
#endif /* CONFIG_POST */
	if (bootcount_error())
		s = env_get("altbootcmd");
	else
		s = env_get("bootcmd");
```

POST 是硬件自检的机制，笔者把三选一挨个说清，多数的构建不开 `CONFIG_POST`，自检失败了才轮到 `failbootcmd`（第 478 行），启动计数超限的时候 `bootcount_error()` 为真，取的是 `altbootcmd`（第 481 到 482 行），平常取的才是 `bootcmd`（第 484 行）。选中的命令串在等待窗口没被打断的时候由 `run_command_list()` 执行（第 507 行），`bootdelay` 是自动启动前留给按键打断的等待窗口，窗口里按了键，命令串就不执行了，设备同样落到 `cli_loop()` 的交互 shell，所以 autoboot 的几种出口，执行完了，被打断了，串为空的时候，落的地方都是同一个。

## 启动计数谁数数谁判超，备用启动命令从环境里来

启动计数是白话的说法，数与判都是 U-Boot 自己的活，判超的原文笔者抄在下面，出处咱们写全，U-Boot 的提交是 `40bafcab3bea`，用的文件是 `include/bootcount.h`，行号取的是第 102 到 117 行，配置的条件是 `CONFIG_BOOTCOUNT_LIMIT`。

```c
static inline int bootcount_error(void)
{
	unsigned long bootcount = bootcount_load();
	unsigned long bootlimit = env_get_ulong("bootlimit", 10, 0);

	if (bootlimit && bootcount > bootlimit) {
		printf("Warning: Bootlimit (%lu) exceeded.", bootlimit);
		if (!(gd->flags & GD_FLG_SPL_INIT))
			printf(" Using altbootcmd.");
		printf("\n");

		return 1;
	}

	return 0;
}
```

咱们挨个看，`bootcount_error()` 读出的计数来自介质，跟着读的是环境变量 `bootlimit`，第三参 0 是它的缺省值，环境里没设的话就当没有限制（第 105 行），超过了就返回 1，顺带把警告打了出来，后半句只在 SPL 没接管计数的时候打（第 109 到 110 行），SPL 是 U-Boot 分两级的板子上被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot（这一句是按通用知识交代的，本篇其实没有核），SPL 自己也能接手计数的事。数数的是 `bootcount_inc()`（第 119 到 135 行），它每轮启动把计数加一写回了介质，环境变量 `bootcount` 里也同步了一份（第 133 行），计数存在哪由 `drivers/bootcount/Kconfig` 第 13 到 16 行的 choice 选，默认一路存在 `SYS_BOOTCOUNT_ADDR` 指定的地址里，SPL 侧调 `bootcount_inc()` 的行号在 `common/spl/spl.c` 的第 750 行。

`altbootcmd` 的来路是环境变量，咱们把内建的一层摆在头里，内建默认值只在编译期常量大于 0 的时候写入 `bootlimit`（`include/env_default.h` 第 118 到 123 行），Kconfig 的缺省是 0（`drivers/bootcount/Kconfig` 第 178 到 184 行），等于默认的口径是不设限，`altbootcmd` 的内建默认值取自一个 Kconfig 字符串（第 186 到 187 行），板级的配置头可以自己给。两个都是运行时可改可存的环境变量，内建默认只是第一次启动还没有环境时的值，`altbootcmd` 里写的内容 U-Boot 一概不管，它只负责在计数超限的时候把词换成写好的那句，忘了写那句话，`env_get()` 返回的是空，执行的条件不成立（`autoboot.c` 第 497 行），设备就停在了交互 shell 里，等的是人工。归零的事，U-Boot 自己是一件都不做的，代码里的计数只增不减，清零是启动成功以后应用的责任，口径在 U-Boot 自己的文档里（`doc/api/bootcount.rst` 第 22 到 24 行）。

## 走不通的时候，兜底自己也会缺席

两槽全坏而救援没配的情形咱们摆在这里，主槽的验证失败，副槽也没有可用的镜像，串口恢复与无应用留守的两个开关都没开，设备落 `FIH_PANIC` 的死循环，串口日志的最后一条是找不到镜像那句（`main.c` 第 431 与 450 行）。同样的失败若开了无应用留守的开关，走的就是第 439 行的进门，设备保有收图的能力，结局就完全不同了。

GRUB 的救援段也有缺席的时候，触发条件在构建的那一头，镜像编译时禁了 CLI，走到同一个入口打的一句是救援模式已被禁用，然后停在空转的循环里（`rescue_reader.c` 第 81 到 92 行），咱们连四个核心命令也用不上。

U-Boot 的兜底缺席得更安静，咱们分两截看，`bootlimit` 没设的时候计数功能等于没开，超限与不超限走的都是 `bootcmd`，`altbootcmd` 没配的时候超了限也只落到交互 shell，文档的口径与代码一致（`doc/api/bootcount.rst` 第 18 到 20 行）。

## 终点、交接与证据

终点咱们摆成三家的三个状态。MCUboot 常驻的串口恢复模式在等命令，或者停在 `FIH_PANIC` 的死循环里，GRUB 停在 `grub rescue> ` 的提示符上逐行解析，CLI 被禁的镜像停在空转循环，U-Boot 超限后执行的是 `altbootcmd`，没配 `altbootcmd` 的时候交互 shell 就是终点，设备等的是人工来接。接到的东西咱们也分开说，MCUboot 这边接的是 `boot_go` 的失败返回与找不到镜像的状态上报，GRUB 这边接的是命令表的现状，核心命令加预装模块的命令，U-Boot 这边接的是 `bootcount`、`bootlimit`、`altbootcmd` 三个环境变量的值，改动的清单咱们列在下面。

- MCUboot 照旧擦掉无效的副槽（`loader.c` 第 687 行），串口恢复期间收到的镜像由 MCUmgr 会话写进 flash，本篇只核到入口。
- GRUB 的救援 shell 能改环境变量也能装模块，命令表可以增长。
- U-Boot 执行 `altbootcmd` 的效果完全由环境变量的内容决定，`bootcount` 只增不减，清零归应用（`doc/api/bootcount.rst` 第 22 到 24 行）。

证据咱们按实说，本篇只看了源码，三个项目的构建都没有做，QEMU 与真正的开发板上也没有观察过，引文与行号都取自 `e78d55046bc3`、`b07cc37ca64f` 与 `40bafcab3bea` 三个提交的现场。没核到底的事咱们也交底，都列在下面了。

- MCUmgr 的帧格式与命令集没有核，本篇只核到收图循环的入口与注释口径。
- GRUB 的 normal 模块怎么嵌进镜像，构建配置不在本仓，本篇用加载不到当条件来讲。
- 应用把 `bootcount` 清零只有 U-Boot 文档的口径，代码里只增不减，那条路径本篇没有核。
- 串口恢复的另四个触发源只核到行号，组合效果没有逐一追。

救援段能保证的是设备重新具备启动能力，这一次为什么没起来的疑问它回答不了，把这个疑问查下去的路要对着构建产物核名单，这件事编9接了过去，开篇的《怎样查清哪些代码真的编进了所选镜像》接着讲，咱们到那里见。
