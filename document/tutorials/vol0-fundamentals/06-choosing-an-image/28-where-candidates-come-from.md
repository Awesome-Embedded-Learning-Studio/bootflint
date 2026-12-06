---
title: "28 · 候选怎么来：固定槽、设备扫描与启动菜单"
description: "跟着 MCUboot 读槽尾查表、GRUB 读配置文件登记菜单项、U-Boot 读环境变量与 pxe 拉配置三条腿走，看启动候选从哪里来，读完能把三条来源对上号。"
chapter: 5
order: 28
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - grub
  - u-boot
  - bootmenu
---

# 候选怎么来：固定槽、设备扫描与启动菜单

上一篇咱们停在[原地执行、搬入内存或解压：怎样安排地址并避免覆盖](../05-loading-images/27-xip-ram-load-and-decompress.md)里，MCUboot 的换版类型在那里分了发，分发背后读槽尾状态的函数，线索留给了本篇。本篇咱们读三个项目。MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，底下的移植层由用它的平台另配，咱们取的提交是 `e78d55046bc3`。GRUB 的提交是 `b07cc37ca64`，它管的是 PC 上的启动菜单。U-Boot 的提交是 `40bafcab3bea`，嵌入式板子上的 Linux 内核常由它带起来。行号全部对着三份工作副本各自的提交，本篇只读了源码，哪一边咱们都没有构建过。

候选是启动程序（bootloader）在交接的时候可能选中的目标，它可能是一份现成的镜像，也可能是要执行的一串命令。三个项目给候选的来源各不相同，MCUboot 的候选是固定的一对槽位（槽位是存放一份镜像的位置，MCUboot 的两份叫主槽与副槽），判定的依据在槽尾的状态字段上，GRUB 的候选是配置文件里现登记的菜单项，U-Boot 的候选是环境变量里的一条命令串，或者是网络配置文件里现解析出来的候选。读法咱们交代一句就开工，MCUboot 腿咱们从槽尾标志读到换版类型返回为止，GRUB 腿咱们从配置文件的读入走到菜单项的执行，U-Boot 腿咱们从主循环选命令串走到 pxe 拉配置文件为止，pxe 是从网络把一份配置文件拉下来再启动的路子，走不通的情形单独立了一节。

篇名里的“设备扫描”咱们交代在开头，它对应的实体在 U-Boot 的 bootstd 框架（把启动介质扫描标准化的一层）里（`boot/bootflow.c` 一类的文件），本篇核过的文件里没有它，设备扫描的部分就不展开，U-Boot 的候选来源按咱们读到的源码写成环境变量与网络配置文件。

## MCUboot：槽尾标志读出来，查表得换版类型

起点咱们接在上一篇见过的调用点上，咱们在上一篇见过 `boot_validated_swap_type`（`boot/bootutil/src/loader.c` 第 762 行）调用 `boot_swap_type_multi`，本篇读的就是被调函数的本体（`boot/bootutil/src/bootutil_public.c` 第 424 行起）。槽尾标志咱们白话一句，它是写在槽尾的一组状态字段，魔数、`image_ok`、`copy_done` 与 `swap_info` 都排在了从槽尾向前的一小段里，启动程序读了它们就知道两侧槽各处于什么状态，镜像本体咱们一个字节都不用读。

位置咱们从偏移函数说起（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/src/bootutil_misc.h` 的第 28 到 44 行），魔数占的是槽尾 16 字节（`BOOT_MAGIC_SZ` 的值在 `bootutil_public.h` 第 77 行），`image_ok` 排在魔数以前的位置上（按写粒度对齐），`copy_done` 排的位置再往前一格，`swap_info` 又比 `copy_done` 靠前了一格，算它的 `boot_swap_info_off` 住在另一个文件里（`bootutil_public.c` 第 164 到 168 行）。

取值咱们对着头文件看（`boot/bootutil/include/bootutil/bootutil_public.h`），魔数的取值有三态，好、坏与未设写成了三个常量（第 93 到 95 行），未设的意思是擦除态，标志的取值同样是设、未设与任意三态（第 102 到 105 行），查表拿 `BOOT_FLAG_ANY` 当通配的值，写入 flash 的只有设与未设两个值。`swap_info` 的一个字节拆成两半，低 4 位装的是换版类型，高 4 位装的是镜像号（第 122 到 123 行的两个宏）。

读一侧槽的函数叫 `boot_read_swap_state`，咱们贴出它的头一半（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/src/bootutil_public.c` 的第 242 到 260 行）。

```c
int
boot_read_swap_state(const struct flash_area *fap,
                     struct boot_swap_state *state)
{
    uint8_t magic[BOOT_MAGIC_SZ];
    uint32_t off;
    uint8_t swap_info;
    int rc;

    off = boot_magic_off(fap);
    rc = flash_area_read(fap, off, magic, BOOT_MAGIC_SZ);
    if (rc < 0) {
        return BOOT_EFLASH;
    }
    if (bootutil_buffer_is_erased(fap, magic, BOOT_MAGIC_SZ)) {
        state->magic = BOOT_MAGIC_UNSET;
    } else {
        state->magic = boot_magic_decode(magic);
    }
```

魔数按 16 字节整块读了出来（第 251 到 252 行的 `flash_area_read`），整块都是擦除值的话就记成 `BOOT_MAGIC_UNSET`，不然就是 `boot_magic_decode` 比对出的好或者坏。函数的后半段接着往下走（第 261 到 284 行），`swap_info` 读了出来并拆成类型与镜像号，字节是擦除态或者类型超出 `BOOT_SWAP_TYPE_REVERT` 的范围就压回 `BOOT_SWAP_TYPE_NONE`，镜像号也跟着清了零。`copy_done` 与 `image_ok` 的读取走同一个 `boot_read_flag`（第 217 到 233 行），读出来的只是一个字节，擦除态记的是未设，其余的经 `boot_flag_decode` 判断，不等于设的话就记成坏。擦除态的判定靠 `bootutil_buffer_is_erased`（第 196 到 215 行），咱们看它拿擦除值逐字节地比。

查表咱们把表的结构说清（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/src/bootutil_public.c` 的第 105 到 153 行），表的每行对应两侧槽尾的一种状态组合，参与比对的状态字段是魔数、`image_ok` 与 `copy_done` 在主槽与副槽上的取值，每行命中的换版类型写在 `swap_type` 列上，是查表得出的结果，不进比对的字段清单。默认编译下的表只有三行，副槽的魔数好而 `image_ok` 未设判成试新版 `BOOT_SWAP_TYPE_TEST`，副槽的魔数好而 `image_ok` 已设判成换到新版 `BOOT_SWAP_TYPE_PERM`，主槽的魔数好、`image_ok` 未设而 `copy_done` 已设判成回退旧版 `BOOT_SWAP_TYPE_REVERT`。表头上的注释说明查表按顺序逐行比，副槽的状态行排得更靠前，副槽说了算，表里挑出来的都是需要动作的状态，没匹配上的组合一律是不换版。`MCUBOOT_SWAP_USING_OFFSET` 策略开着的时候表首多一行，副槽的 `copy_done` 已设就判回退（第 106 到 116 行）。通配的判定在 `boot_magic_compatible_check` 里，魔数与标志的 `ANY` 取值恒真，`NOTGOOD` 的判定是非好即真，其余的精确相等。查表的路子对应默认的换版策略，`DIRECT_XIP` 与 `RAM_LOAD` 走的另一套按版本号比较，咱们点到名字为止。

查表的入口是 `boot_swap_type_multi`（第 424 到 492 行），主槽的状态咱们从它读起，平台钩子可以接手（第 433 到 438 行的 `BOOT_HOOK_CALL`，钩子返回 `BOOT_HOOK_REGULAR` 的话才走默认读取），读失败的话直接返回 `BOOT_SWAP_TYPE_PANIC`（第 440 到 442 行）。藏着一条容忍路径的副槽读法咱们单独摆一段（第 444 到 456 行）。

```c
    rc = boot_read_swap_state_by_id(FLASH_AREA_IMAGE_SECONDARY(image_index),
                                    &secondary_slot);
    if (rc == BOOT_EFLASH) {
        BOOT_LOG_INF("Secondary image of image pair (%d) is unreachable. Treat it as empty",
                     image_index);
        secondary_slot.magic = BOOT_MAGIC_UNSET;
        secondary_slot.swap_type = BOOT_SWAP_TYPE_NONE;
        secondary_slot.copy_done = BOOT_FLAG_UNSET;
        secondary_slot.image_ok = BOOT_FLAG_UNSET;
        secondary_slot.image_num = 0;
    } else if (rc) {
        return BOOT_SWAP_TYPE_PANIC;
    }
```

副槽的 flash 区读出 `BOOT_EFLASH`（外置 flash 掉线、区没配置一类）的时候，代码把副槽当空槽处理而不报错，咱们数它的五个字段全部填成了未设，查表只能落进副槽魔数未设的组合里，结果也就定成了不换版。别的读失败照旧返回 `BOOT_SWAP_TYPE_PANIC`，没有容忍的待遇。查表的循环从第 458 行起，五个参与比对的状态字段逐行地比，魔数占主槽与副槽的两处，`image_ok` 同样占了两处，`copy_done` 在主槽占了一处，魔数的比对用的是兼容判定，标志的比对走精确或者通配，匹配上的行返回它自己的类型（第 486 行），类型不在 `BOOT_SWAP_TYPE_TEST`、`BOOT_SWAP_TYPE_PERM`、`BOOT_SWAP_TYPE_REVERT` 三个之列的话返回 PANIC（第 481 到 485 行，防的是表填错），全表没中的话返回 `BOOT_SWAP_TYPE_NONE` 并打日志（第 490 到 491 行）。

终点咱们接到返回值为止，`boot_swap_type_multi` 返回的换版类型（第 486 或 491 行的返回）是 NONE、TEST、PERM、REVERT、PANIC 之一，交给上一篇采过的分发处（`boot/bootutil/src/loader.c` 第 2066 行起）。拿到类型以后 `boot_validated_swap_type` 还要验证副槽的镜像，验证的链路归后面讲验证的几篇，本篇就讲到了类型返回为止。MCUboot 的主路径是纯读，`boot_read_swap_state` 与查表的过程不写 flash，写侧的 API 与 `swap_misc.c` 到了换版执行的时候才动槽尾，那个文件包在三种换版策略的条件编译里（第 34 行）。

## 槽尾上的字是谁写下的

槽尾上的字咱们交代一下来历，写下它们的是启动之外的应用侧。应用想让下次启动试副槽的话，副槽的登记写在魔数上（`boot_set_pending_multi`，`bootutil_public.c` 的第 689 到 704 行），确认与否决定了 `image_ok` 与 `swap_info` 怎么填。应用确认自己可用的话，主槽的确认写在 `image_ok` 上（`boot_set_confirmed_multi`，`bootutil_public.c` 的第 734 到 751 行）。写侧的调用次序有讲究，`swap_info`、`image_ok`、`swap_size` 的写入都在魔数以前，魔数留在了最后写，`swap_misc.c` 第 167 到 168 行的注释说明魔数就是槽尾有效的标记。

换版执行侧的槽尾操作住在 `swap_misc.c` 里，读候选的查表不经过它，咱们按读侧与写侧的分工来记。

## GRUB：配置文件现读一遍，菜单项现登记

GRUB 腿的起点在 normal 模块进入的时候，normal 模块是 GRUB 里管菜单与脚本的一层，`grub_cmd_normal`（`grub-core/normal/main.c` 第 320 行起）在无参数的时候把配置路径拼成 `$prefix/grub.cfg`（第 331 到 345 行），交到 `grub_normal_execute`（第 266 行起）的手里。normal 模块怎么被带起来、什么时候执行的问题，咱们没有核到更早的链路，正文就从模块进入的地方写起。

配置文件的读入咱们对着代码看（GRUB 的提交 `b07cc37ca64`，`grub-core/normal/main.c` 的第 112 到 135 行），贴出的是 `read_config_file` 的头一半。

```c
static grub_menu_t
read_config_file (const char *config)
{
  grub_file_t rawfile, file;
  char *old_file = 0, *old_dir = 0;
  char *config_dir, *ptr = 0;
  const char *ctmp;

  grub_menu_t newmenu;

  newmenu = grub_env_get_menu ();
  if (! newmenu)
    {
      newmenu = grub_zalloc (sizeof (*newmenu));
      if (! newmenu)
	return 0;

      grub_env_set_menu (newmenu);
    }

  /* Try to open the config file.  */
  rawfile = grub_file_open (config, GRUB_FILE_TYPE_CONFIG);
  if (! rawfile)
    return 0;
```

函数的头几行咱们对着看，它把菜单上下文拿到手（环境变量槽里存着的 menu，没有的话新建一个），配置文件的打开（文件类型标记成了 CONFIG）与缓冲的套壳跟在后面。往后的循环（第 174 到 187 行）逐行把行交给脚本解析器 `grub_normal_parse_line`，解析器遇到 menuentry 与 submenu 的命令就回调登记的函数，遇到别的命令就当场执行了，函数最后返回的是菜单指针。`grub_normal_execute` 里读配置出的错被吞掉了（第 285 到 287 行，错误码清零了以后照常往下走），菜单非空的话才进显示（第 297 行的 `grub_show_menu`），没有菜单就落到命令行的接口（第 312 行的 `grub_cmdline_run`）。

menuentry 是配置文件里定义菜单项的命令，登记的实现落在命令一侧（GRUB 的提交 `b07cc37ca64`，`grub-core/commands/menuentry.c` 的第 73 到 82 行），函数头上的注释说明了触发时机，配置文件被读的时候，脚本解析器在要创建菜单项的地方调它，咱们贴出它的头与签名。

```c
/* Add a menu entry to the current menu context (as given by the environment
   variable data slot `menu').  As the configuration file is read, the script
   parser calls this when a menu entry is to be created.  */
grub_err_t
grub_normal_add_menu_entry (int argc, const char **args,
			    char **classes, const char *id,
			    const char *users, const char *hotkey,
			    const char *prefix, const char *sourcecode,
			    int submenu, grub_blsuki_entry_t *blsuki)
{
```

登记的动作咱们概括着说，标题取自参数里的头一个，id 没给的话用标题补上（第 148 与 152 行的两处处理），热键、类、命令脚本与是否子菜单的字段挂到一个新节点上，节点顺着链表挂到了尾上（第 172 到 194 行），菜单的计数加一。命令的本体干两件事，头一件是校验参数的活，另一件按两种形态完成登记的动作，体是花括号块的把块内容当脚本传，体是普通命令行的拼一个 `setparams` 前缀再登记，menuentry 与 submenu 的登记共用这个函数，区分的依据是命令名的头一个字母。配置里的每一条 menuentry，都在清单里多出了一项，登记时只存标题与脚本的文本，存下的脚本要等被选中才执行。menuentry 以外的登记入口还有两个，Boot Loader Specification 片段与 legacy 配置语法的入口各自调同一个函数，本篇提一句就算交代过了。

选哪一项的输入也在环境变量里（GRUB 的提交 `b07cc37ca64`，`grub-core/normal/menu.c` 第 492 到 539 行的 `get_entry_number`），咱们顺着它看默认项，项号从 `default` 变量读了出来当数字用，不是数字的话逐项比标题或者 id，逐项的比对走 `menuentry_eq`（`grub-core/normal/menu.c` 第 468 行起），比不上的话返回 -1。超时的秒数从 `timeout` 变量读（第 126 到 151 行），值非法的话把变量撤掉并返回 -1，超时的风格从 `timeout_style` 读（第 107 到 122 行），合法的取值是 menu、countdown、hidden。这些变量怎么影响选择、备选项 `fallback` 怎么接手的问题留给了下一篇，本篇只报了位置。

选择循环的开头咱们贴出来（GRUB 的提交 `b07cc37ca64`，`grub-core/normal/menu.c` 的第 576 到 591 行）。

```c
static int
run_menu (grub_menu_t menu, int nested, int *auto_boot, int *notify_boot)
{
  grub_uint64_t saved_time;
  int default_entry, current_entry;
  int timeout;
  enum timeout_style timeout_style;

  *notify_boot = 1;

  default_entry = get_entry_number (menu, "default");

  /* If DEFAULT_ENTRY is not within the menu entries, fall back to
     the first entry.  */
  if (default_entry < 0 || default_entry >= menu->size)
    default_entry = 0;
```

默认项越界的话回落到头一项（第 590 到 591 行的判断），超时与超时的风格在函数靠后的位置取（第 593 行），超时为零的场合连菜单都不画，直接把默认项返回了（第 656 到 662 行），有超时而没有按键，到点自动启动的也是默认项（第 694 到 699 行），有按键的话就进交互。选出来的项交给 `grub_menu_execute_entry`（`grub-core/normal/menu.c` 第 204 到 330 行）去执行。登记时标了受限标志的项要过认证（第 215 到 223 行），`chosen` 与 `default` 两个环境变量按子菜单的层级拼接与剥除（`>` 是分层的符号）。脚本在这一步跑了起来（第 298 行的 `grub_script_execute_new_scope`），内核装进了装载器，装载器里有东西的话 boot 命令就隐式地执行。交接的本体归后面讲交接的几篇。submenu 的递归与编辑器的入口咱们只报位置，submenu 开了新的环境上下文再进显示的循环（第 312 到 320 行），按 e 键进的是菜单项编辑器（第 781 行），编辑器的本体在 `grub-core/normal/menu_entry.c`，咱们没有采它。

## U-Boot：环境变量里选出命令串

U-Boot 腿的起点在主循环里（`common/main.c` 第 43 行的 `main_loop`），第 71 行的 `bootdelay_process` 调用拿回了命令串，第 75 行的 `autoboot_command` 调用决定它是否自动执行。候选的命令串怎么选出来的问题，咱们对着 `bootdelay_process` 的后半段看（`common/autoboot.c` 第 472 到 491 行）。

```c
	if (IS_ENABLED(CONFIG_AUTOBOOT_MENU_SHOW))
		bootdelay = menu_show(bootdelay);
	bootretry_init_cmd_timeout();

#ifdef CONFIG_POST
	if (gd->flags & GD_FLG_POSTFAIL) {
		s = env_get("failbootcmd");
	} else
#endif /* CONFIG_POST */
	if (bootcount_error())
		s = env_get("altbootcmd");
	else
		s = env_get("bootcmd");

	if (IS_ENABLED(CONFIG_OF_CONTROL))
		process_fdt_options();
	stored_bootdelay = bootdelay;

	return s;
}
```

函数的前半段咱们概括掉，启动的计数加了一（第 457 行的 `bootcount_inc`，超限的判定在 `bootcount_error` 里，它的本体咱们没有展开），延迟的秒数从环境变量 `bootdelay` 读，没有的话用 `CONFIG_BOOTDELAY` 兜底，开着 `CONFIG_OF_CONTROL` 的话设备树的 `bootdelay` 属性还能覆盖，注释说明的理由是设备树可能被签名而环境变量多半来自存储。选中逻辑就在贴出的段里，POST（上电自检）失败的话取 `failbootcmd`，启动的计数超限的话取 `altbootcmd`，正常的话取 `bootcmd`，多数板子上的候选就是 `bootcmd`。开着 `CONFIG_AUTOBOOT_MENU_SHOW` 的话，这里就进启动的菜单（`menu_show` 就是 bootmenu 的入口），菜单走完了就返回 -1，命令串改在菜单的内部执行。

延迟取值的语义在 Kconfig 里写得齐（U-Boot 的提交 `40bafcab3bea`，`boot/Kconfig` 的第 1685 到 1700 行），咱们对着它念取值，默认的取值是 2 秒，0 的写法是无延迟但可以按键打断，-1 的写法完全禁掉自动的启动，停在了命令行上，-2 的写法无延迟而且不查打断（对应 `autoboot_command` 里的直通路径）。帮助文本里还留了一句说明，值非负的时候它同时是 bootmenu（U-Boot 自带的启动菜单框架）默认项的启动延迟，负值的话 bootmenu 用 10 秒。自动启动的总开关是 `CONFIG_AUTOBOOT`（`boot/Kconfig` 的第 1678 到 1683 行，第 1680 行写着对 `CMDLINE` 的依赖，第 1681 行的默认值是 y）。

倒计时与打断的分工在 `abortboot`（`common/autoboot.c` 的第 418 到 433 行）里分两路，按键序列（密码）的一路由 `autoboot_keyed()` 分出来，单键的一路是常见的倒计时打印（`abortboot_single_key`，第 376 到 416 行的原文），查到已有的按键或者一秒一格的倒数里来了按键，就把打断的标记置一并清零剩余的延迟，配置了菜单键的话还把键码记下来给后面的 menucmd 用。`autoboot_keyed()` 与 `CONFIG_AUTOBOOT_KEYED` 的对应关系咱们核到了头文件，static inline 直接返回 `IS_ENABLED(CONFIG_AUTOBOOT_KEYED)` 的值（`include/autoboot.h` 第 37 到 41 行），sandbox（U-Boot 编成开发电脑上普通进程来跑的仿真板型）的变体另有一份定义（`arch/sandbox/cpu/state.c` 第 385 行），密码序列的三个变体咱们逐个列出名字，加密口令的一路叫 `passwd_abort_crypt`（`common/autoboot.c` 第 80 行），哈希口令的一路叫 `passwd_abort_sha256`（同文件第 155 行），普通按键序列的一路叫 `passwd_abort_key`（同文件第 240 行），细节的内容归下一篇。

自动执行的入口咱们看 `autoboot_command`（第 493 到 519 行），延迟值在这里分了岔，-2 的话不倒计时直接执行，-1 的话不自动执行，其余的值过倒计时，没被打断的话才执行（第 507 行的 `run_command_list` 整串跑，`bootcmd` 里放的可以是分号隔开的多条命令）。倒计时期间按下的键若是配置的菜单键，环境变量 `menucmd` 的命令串跟着执行（第 513 到 518 行）。`bootcmd` 串里放什么命令由板级的配置决定，常见的组合是扫描加装载，装载的本体归上一篇采过的 bootm 链，bootm 是 U-Boot 把镜像装进内存再交接出去的启动命令。

## bootmenu 与 pxe：另外两份候选清单

bootmenu 的候选项咱们从环境变量里找（U-Boot 的提交 `40bafcab3bea`，`cmd/bootmenu.c` 的第 54 到 63 行），读它的函数叫 `bootmenu_getoption`，`bootmenu_0` 到 `bootmenu_98` 依次地读，上限定在了 99 项（第 21 行的 `MAX_COUNT`）。

```c
static char *bootmenu_getoption(unsigned short int n)
{
	char name[MAX_ENV_SIZE];

	if (n > MAX_COUNT)
		return NULL;

	sprintf(name, "bootmenu_%d", n);
	return env_get(name);
}
```

每项的格式咱们对着注释看（第 213 行的 `标题=命令`），等号前的部分给人看，等号后的命令串才是内容，没有等号的话报 `Invalid bootmenu entry` 并停止登记，登记好的项挂进链表，尾部自动补了一项退出。默认的项从环境变量 `bootmenu_default` 读，越界的话回落到 0（第 461 到 464 行）。

显示与选择走公共的 menu 框架（`menu_create` 与 `menu_get_choice`，框架的本体在 `common/menu.c`，咱们只核了调用的行号），延迟为零的话连菜单都不画，第 0 项直接执行了（第 545 到 559 行），选中项的命令串经 `run_command` 执行（第 632 到 638 行）。`menu_show` 是自动启动的接入面（第 650 到 676 行），循环地显示菜单，返回 -1 就是放弃自动的启动进命令行，禁用控制台的话选退出会回落到默认的启动链（`run bootcmd`）。命令入口 `do_bootmenu` 的路子也能进菜单，延迟的取值次序是配置的值（仅当非负）、命令行的参数、环境变量 `bootmenu_delay`。

pxe 的候选是一份放在网络服务器上的配置文本（就是开头说的网络配置文件），`pxe get` 命令按固定的次序尝试拉取（U-Boot 的提交 `40bafcab3bea`，`cmd/pxe.c` 第 162 到 177 行的尝试序列），咱们把尝试的序列贴出来。

```c
	/*
	 * Keep trying paths until we successfully get a file we're looking
	 * for.
	 */
	if (pxe_uuid_path(&ctx, pxefile_addr_r) > 0 ||
	    pxe_mac_path(&ctx, pxefile_addr_r) > 0 ||
	    pxe_ipaddr_paths(&ctx, pxefile_addr_r) > 0)
		goto done;

	i = 0;
	while (pxe_default_paths[i]) {
		if (get_pxelinux_path(&ctx, pxe_default_paths[i],
				      pxefile_addr_r) > 0)
			goto done;
		i++;
	}
```

次序咱们念一遍，DHCP 给过了配置文件名就只用它（DHCP 的选项 209，v6 的选项 60，取到与否都不再走后面的路径），否则按 pxelinux（syslinux 家族里管网络启动的一支）的规则来，`pxeuuid` 对应的文件名，`ethaddr` 格式化的 MAC 名，IP 地址从 8 位十六进制逐位截短到 1 位（第 117 到 134 行的 `pxe_ipaddr_paths`），最后是按板级编译参数拼出的默认名（第 17 到 27 行的表，名字从 `default-arch-soc-board` 的样子逐级缩窄到 `default`）。每一步都是 TFTP 的一次拉取，TFTP 是一种最简单的文件传输协议，网络启动要的文件多半由它搬运，拉到一份就停了下来，配置文件的内容落在 `pxefile_addr_r` 环境变量指定的地址。

拉到的文本咱们看它怎么变成菜单（`boot/pxe_utils.c` 第 1439 到 1528 行的 `parse_pxefile_top`），解析逐个地取关键词分发，`label` 开出一个新候选（第 1403 到 1423 行的 `parse_label`，label 是 pxe 配置里的候选单位，建好了挂进链表，后续的行交给字段的解析读 kernel、initrd、append），`default` 或 `ontimeout` 记默认的 label 名，`fallback` 记下了备选，`include` 递归地读进另一个文件，嵌套的上限是 16 层（第 1431 行的 `MAX_NEST_LEVEL`，注释说明是 pxelinux 的限制，防的是配置自包含的死循环）。未知的关键词不报错，打出的 `Ignoring unknown command` 只是跳过（第 1519 到 1522 行）。

解析成的菜单怎么选怎么执行，咱们接着看（第 1591 到 1725 行），默认的 label 名匹配成了项号，环境变量 `pxe_label_override` 的取值可以强改默认，默认不存在的话打 `Missing default`。选中了就交给 `label_boot`（第 1717 行），label 的执行体是 kernel、initrd、append 三件套，交给上一篇采过的 bootm 链去装载。返回的路咱们照源码念（`boot/pxe_utils.c` 第 1716 到 1724 行），用户打断的时候，`handle_pxe_menu` 拿到的返回值既不是 1 也不是 `-ENOENT`，它就直接放弃了，连一步补试都不进了，会走到补试的只有两条路，默认的 label 没找到（`-ENOENT` 的返回），或者选中的 label 执行失败（`label_boot` 返回了错），补试的活落在 `boot_unattempted_labels` 上，没试过的 label 挨个试了一遍。

## 走不通的几种情形

MCUboot 侧咱们摆两种情形。主槽的 flash 区打不开或者读失败，钩子没接手的话，`boot_swap_type_multi` 直接返回 `BOOT_SWAP_TYPE_PANIC`（`bootutil_public.c` 第 440 到 442 行的路径），上一篇采过的分发处（`loader.c` 第 2114 到 2116 行）把它压成了停机，启动停在了这里，任何槽都没有试的份。副槽的 flash 不可达走的是容忍的路，五个字段填成了未设，查表把副槽视作了空，类型返回了 NONE，主槽照常原地启动了，日志把副槽报成了空槽。一停一让的两条路摆在一起，咱们对着看就分清了。

GRUB 侧咱们也摆两种。`$prefix/grub.cfg` 不存在或者读失败的话，或者文件里的 menuentry 一条都没有，`grub_normal_execute` 拿到的是空指针或者零项的菜单，显示就跳过了，落到命令行的接口（`grub_enter_normal_mode` 第 312 行的 `grub_cmdline_run`），这一段是 `grub_cmd_normal` 经第 355 行的调用进来的，错误的信息在读配置的地方被清掉了，用户看到的就只是提示符而不是报错。menuentry 写了却没有标题的参数，登记的函数报 `menuentry is missing title`（`grub-core/commands/menuentry.c` 第 142 到 146 行）并且走失败的路，菜单里就少了一项，配置里后面的项照常地登记，解析不中断地往下走。

U-Boot 侧咱们摆两种，都出在命令串还没有着落的地方。bootmenu 的第 0 项没设或者值里没有等号，而延迟恰好为零，`bootmenu_show` 报出的 `bootmenu option 0 was not found` 或者 `is invalid`（`cmd/bootmenu.c` 第 547 到 556 行）跟着失败返回。`menu_show` 收到了失败的结果返回 -1，自动的启动按打断处理，落到了命令行。延迟非零的时候是前一种情形的轻后果，菜单画得出来但项少了一条。启动的计数超限是另一种改道（`common/autoboot.c` 第 481 到 482 行），取的命令串换成了 `altbootcmd`，倒计时以后执行的就是备用的串，环境变量没设 `altbootcmd` 的话 `s` 为空，`autoboot_command` 的条件不成立，直接落到了命令行上。

pxe 侧咱们摆两种，都落在没有候选的结局上。DHCP 没给配置文件名的话，`pxeuuid`、MAC、IP 的截短与默认名又全部拉取失败，`pxe_get` 走到出错的出口返回 `-ENOENT`（`cmd/pxe.c` 第 179 到 182 行），`pxe get` 打出了 `Config file not found`。配置拉到了但解析失败，`pxe_process` 打的是 `Error parsing config file`。include 的链超过了 16 层（配置自包含的话就会这样），解析在超限的行打 `Maximum nesting (16) exceeded` 返回 `-EMLINK`（`boot/pxe_utils.c` 第 1448 到 1451 行），上限的作用注释里说明是防无限递归。

## 终点与交接

走到终点咱们分开数。接到的东西按腿来分，MCUboot 那边拿到的是两侧槽尾的四组字段读出的状态加一个换版类型（NONE、TEST、PERM、REVERT、PANIC 之一），GRUB 建起了菜单的链表，U-Boot 的手里是选出的命令串或者解析成的菜单。改了什么咱们照实对，MCUboot 的腿是纯读，`boot_read_swap_state` 与查表的过程不写 flash，写侧的 API 与 `swap_misc.c` 到了换版执行的时候才动槽尾。GRUB 的腿在内存里多了一个菜单的链表，`chosen`、`default`、`timeout`、`timeout_style` 这些环境变量在选择与执行的过程里会读会写，flash 这边是不动的。U-Boot 的腿把启动的计数加了一，倒计时消费了控制台的按键输入，menucmd 的路径多执行一条命令串，pxe 的路把配置文件写进了 `pxefile_addr_r` 指定的内存，选中命令串的执行效果归上一篇采过的 bootm 链。

留给下一篇的咱们点清楚，候选到这里都成了清单，MCUboot 的清单是一个换版类型加目标槽，GRUB 那边成了选中并执行后的装载器状态，U-Boot 的手里握着正在执行的命令串。这么多候选里最终听谁的，默认项、人工选择与备选项的归属由谁定，接手的事归下一篇，GRUB 的超时与倒计时细节、U-Boot 的打断按键序列都排在下一篇，本篇只报了位置。镜像的验证与启动的记录排在验证的几篇，交接的约定与跳转排在更后的几篇。

## 证据与没核到的事

证据咱们照实报，本篇只看了源码，构建咱们没有做过，QEMU 与真正的开发板上咱们没有观察过任何一次候选的判定、菜单的显示或者 pxe 的拉取，真实的槽尾内容、菜单的显示效果、TFTP 的交互都没有运行的证据。有几件事咱们核不到，列成了清单。

- pxe 配置里 timeout 按 1/10 秒换算成秒是按 pxelinux 惯例的推定，源码里没有注释直接说明单位的关系，咱们没有把它写成断言。
- bootmenu 的 UEFI 启动项分支咱们没有细采，公共的 menu 框架（`common/menu.c`）咱们只核了调用的行号，正文里就没有它们的内容。
- `bootcount_inc` 与 `bootcount_error` 的本体咱们没有核，阈值用的配置名也没有查。
- 设备扫描的 bootflow 文件咱们没有采，本篇只交代了它的位置。

三条腿咱们走完了，MCUboot 的候选出自槽尾的字段查表，GRUB 的候选是配置文件现读现登记的菜单项，U-Boot 手里是环境变量的命令串与网络配置的 label。清单都摊开了，选谁、什么时候选、错了退给谁的问题，下一步咱们去[默认项、人工选择与备选项由谁决定](29-default-manual-and-fallback.md)里找答案，默认项与超时怎么生效、备选项怎么接手的细节，就留给那边答了。
