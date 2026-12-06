---
title: "29 · 默认项、人工选择与备选项由谁决定"
description: "跟着 GRUB 菜单的四个环境变量与 run_menu 循环、U-Boot 的 bootdelay 倒计时与按键打断两条腿走，看选哪个候选由谁输入、按什么流程定，读完能把两边的决策点对上号。"
chapter: 5
order: 29
platform: grub
difficulty: advanced
language: c
tags:
  - grub
  - u-boot
  - menu
  - timeout
---

# 默认项、人工选择与备选项由谁决定

上一篇咱们数完了候选从哪里来，[候选怎么来：固定槽、设备扫描与启动菜单](28-where-candidates-come-from.md)的结尾留下的是一问，这么多候选里最终听谁的，答题的是本篇。本篇咱们读两个项目的决策过程，GRUB 的提交是 `b07cc37ca64`，U-Boot 的提交是 `40bafcab3bea`，行号全部对着两份工作副本各自的提交，本篇只看了源码，哪一边咱们都没有构建过。受众咱们按本册的口径收窄，会 C 的基本语法、读过上一篇就够了，U-Boot 与 GRUB 的名字在上一篇都照过面。

选哪个候选的输入，两边放在不同的地方，咱们开头就把它们对一对。GRUB 把默认项号、超时的秒数、超时风格、备选项的列表全存成了环境变量（`default`、`timeout`、`timeout_style`、`fallback`），配置脚本是随时能改的，菜单循环每轮的进场都会重读一遍。默认项是超时到点后自动启动的项，超时风格是等待期间的显示方式，合法的取值是 menu、countdown 与 hidden 三种，备选项是 `fallback` 里存的项号列表，是空格分隔的，只在自动启动失败的时候逐项消费，列表格式的依据是 `grub-core/normal/menu.c` 第 167 到 170 行的函数注释。

U-Boot 的对照物是倒计时 `bootdelay` 与打断的按键，到点以前的任何按键都能打断自动启动，打断了就落到命令行，没被打断的话整串执行 `bootcmd`，自动启动这一层没有项级的备选项列表，篇名里的备选项在 U-Boot 腿没有对应物。名字带 fallback 的三处咱们分开甄别，pxe 配置里的 fallback 关键词记的是备选 `label`，上一篇采过它的位置，`AUTOBOOT_SHA256_FALLBACK` 是密码校验方式从 crypt 退到 sha256 的开关，`fallback_to_sha256` 是个函数的名字，三个名字的语义都与备选项无关，本篇照实地分开写。读法咱们交代一句，GRUB 腿从 `grub-core/normal/menu.c` 的读取函数走到菜单外层的分岔，决策的读取与循环全在 `menu.c`，`main.c` 承担的只有进场与特征登记，U-Boot 腿从 `common/autoboot.c` 的分岔函数走到整串命令的执行门槛，倒计时与打断的代码全在 `autoboot.c` 里。

## 默认项、超时与备选项的输入全在环境变量里

四个输入各有各的读取函数，咱们一个一个看（`grub-core/normal/menu.c`）。`timeout_style` 的合法值来自枚举与名字表（第 44 到 58 行），变量没设或者值不在表里的场合，`get_timeout_style` 的返回都是默认的 menu（第 107 到 122 行）。`timeout` 的读与写是一对函数（第 126 到 165 行），读的方向没设返回 -1，解析失败的话把变量撤掉，错误状态也是要清零的，返回的也是 -1，读的过程拿 `grub_error_push` 与 `grub_error_pop` 包住，不弄脏外面正在累积的错误栈，写的方向只写正数，格式化成十进制的字符串再放回去，坏值的统一折算是 -1，调用方拿到的 -1 就当它是不存在的。菜单循环 `run_menu` 每轮的进场都把输入重读一遍，准备段咱们贴出来（第 586 到 601 行）。

```c
  default_entry = get_entry_number (menu, "default");

  /* If DEFAULT_ENTRY is not within the menu entries, fall back to
     the first entry.  */
  if (default_entry < 0 || default_entry >= menu->size)
    default_entry = 0;

  timeout = grub_menu_get_timeout ();
  if (timeout < 0)
    /* If there is no timeout, the "countdown" and "hidden" styles result in
       the system doing nothing and providing no or very little indication
       why.  Technically this is what the user asked for, but it's not very
       useful and likely to be a source of confusion, so we disallow this.  */
    grub_env_unset ("timeout_style");

  timeout_style = get_timeout_style ();
```

咱们把 `default` 的解析单独看一眼，用的解析器是 `get_entry_number`（第 493 到 539 行），值是按数字解析的，解析不出数字的话转为按标题或者 `id` 逐项匹配，干这件事的是 `menuentry_eq`（第 468 到 489 行），它认子菜单的路径写法，变量值里的单个 `>` 是层级分隔符，两个 `>` 连写是字面的 `>`，被比的一方走完而值正停在分隔符上算匹配。越界的回落不分原因，写错了与没写值落到的是同一个去处，都在 `run_menu` 的准备段里。超时读出 -1 的场合把 `timeout_style` 变量一并撤掉（第 594 到 599 行），注释解释了理由，没有超时的 countdown 或者 hidden 会让系统什么都不显示就停住，这个组合被代码禁掉了。备选项链专用的取号函数是 `get_and_remove_first_entry_number`（第 167 到 202 行），取号的时候余量写回变量里，所以链走一次变量就短一截，解析失败的话整个变量被撤掉，后面就没有退路可消费了。

## 倒计时的等待与按键的三条出路

风格是 countdown 或者 hidden 的时候不画菜单，进一段可打断的等待（第 603 到 654 行），countdown 且超时非零的话保存光标的位置，原地打印剩余的秒数（第 606 到 613 行）。等待的循环头上有一句注释，说的就是 Esc 或者菜单热键都能打断（第 615 到 616 行），循环咱们贴出来（第 617 到 645 行）。

```c
      saved_time = grub_get_time_ms ();
      while (1)
	{
	  int key;

	  key = grub_getkey_noblock ();
	  if (key != GRUB_TERM_NO_KEY)
	    {
	      entry = get_entry_index_by_hotkey (menu, key);
	      if (entry >= 0)
		break;
	    }
	  if (grub_key_is_interrupt (key))
	    {
	      timeout = -1;
	      break;
	    }

	  if (timeout > 0 && has_second_elapsed (&saved_time))
	    {
	      timeout--;
	      if (timeout_style == TIMEOUT_STYLE_COUNTDOWN)
		print_countdown (pos, timeout);
	    }

	  if (timeout == 0)
	    /* We will fall through to auto-booting the default entry.  */
	    break;
	}
```

这一段咱们读得细一点，循环的每一轮都无阻塞地读一键，热键命中了就记下项号跳出（第 622 到 628 行），热键是菜单项的单键快捷方式，上一篇登记 menuentry 的时候见过它的字段。打断键的分支把超时置成 -1 之后才跳出等待（第 629 到 633 行），满一秒减一并重印的动作由 `has_second_elapsed` 判定（第 635 到 640、543 到 556 行），减到 0 的场合跳出循环，接下去的就是自动启动默认项（第 642 到 644 行）。

跳出循环以后的处理咱们接着看（第 647 到 653 行），`timeout` 与 `timeout_style` 两个变量的下场都是被撤掉，热键选中的项以 `auto_boot` 为 0 返回，打断的场合落穿到交互菜单。算作打断的是 Esc 与 F4 两枚键，按住 Shift 的话也算，认定的函数是 `grub_key_is_interrupt`（`grub-core/kern/term.c` 第 141 到 160 行），注释解释了理由，Esc 常被各家的 BIOS（传统 PC 的主板固件）设置占用而且不容易按准，Shift 让按键的时机变得宽容。

交互侧咱们从超时恰为 0 的场合看起（第 656 到 662 行），这样的场合不画菜单，`auto_boot` 是置真的，返回的就是默认项，hidden 风格连 `Booting` 的提示都不要。其余的场合画菜单，高亮落在了默认项上（第 664 到 677 行），主循环的每一轮重读 `timeout`，满一秒的话减一，写回的是变量，重印的是倒计时（第 687 到 692 行），减到 0 的话撤变量，`auto_boot` 置的是真，返回的是默认项（第 694 到 700 行）。重读的缘由咱们是对照行为推的，按 c 进过命令行或者刚从编辑器回来的话，变量就可能被改过了。

读到有效按键而且 `timeout` 还在计时的时候，代码把 `timeout` 与 `fallback` 两个变量同时撤掉了，倒计时的显示也清掉（第 707 到 712 行），按键一响的时候备选项的列表就一并作废，人工接管的场合不再有自动的退路，两条腿对照下来咱们最想指给读者看的就是这里。分发（第 760 到 807 行）咱们念一遍，回车或者右键的场合返回当前项，`auto_boot` 清了零，子菜单里的 Esc 返回 -1，c 进的是命令行，回来的时候重建菜单，e 开的是当前项的编辑器（入口在第 781 行），其余的键查热键表，命中了就选中返回，方向键与翻页一类的键只移动高亮（第 716 到 758 行），本篇不展开它们的细节。

## 备选项链是自动启动的退路，人工选中没有它

选出来的项交给执行入口 `grub_menu_execute_entry`（第 205 到 330 行），人工与自动的两条路共用它，咱们两条都跟着走了一遍。受限项（menuentry 带 users 字段的时候置位，上一篇采过它的登记处）要过一次认证（第 215 到 223 行），认证不过的话打印错误就直接返回，这一项就不执行了。子菜单的场合开新的环境上下文（第 230 到 238 行），也就是给变量开一层新的作用域，父级是自动启动的话把子菜单的超时设为 0，自动的启动就这样逐层地传递。

执行段把 `default` 的头一层 `>` 前缀剥掉留给子菜单（第 282 到 296 行），项的脚本在新作用域里执行（第 298 行），脚本把内核装进了装载器以后，`boot` 命令就隐式地执行了（第 305 到 307 行）。收尾把 `chosen` 与 `default` 的原样恢复（第 321 到 328 行），`chosen` 是记录本次选中项的变量，执行段写回的就是它拼好的路径，进子菜单时改过的变量退出来都回到了原值，咱们看着它是成对进出的。

备选项链是自动启动路的专用机制，人工选中的项没有退路可走。`grub_menu_execute_with_fallback` 的头注释说明了它的职责（第 332 到 335 行），函数体咱们贴出来（第 336 到 367 行）。

```c
static void
grub_menu_execute_with_fallback (grub_menu_t menu,
				 grub_menu_entry_t entry,
				 int autobooted,
				 grub_menu_execute_callback_t callback,
				 void *callback_data)
{
  int fallback_entry;

  callback->notify_booting (entry, callback_data);

  grub_menu_execute_entry (entry, 1);

  /* Deal with fallback entries.  */
  while ((fallback_entry = get_and_remove_first_entry_number ("fallback"))
	 >= 0)
    {
      grub_print_error ();
      grub_errno = GRUB_ERR_NONE;

      entry = grub_menu_get_entry (menu, fallback_entry);
      callback->notify_fallback (entry, callback_data);
      grub_menu_execute_entry (entry, 1);
      /* If the function call to execute the entry returns at all, then this is
	 taken to indicate a boot failure.  For menu entries that do something
	 other than actually boot an operating system, this could assume
	 incorrectly that something failed.  */
    }

  if (!autobooted)
    callback->notify_failure (callback_data);
}
```

进函数打的第一条提示是 `Booting`，默认项跟着就执行了，接下去走的是消费循环（第 350 到 363 行），只要 `fallback` 变量里还能取出项号的话，进了循环就打印并清掉积累的错误，取的是列表里下一个号的项，打的是 `Falling back to` 的提示，睡的是 2500 毫秒的退避，然后把那一项也执行了，退避的毫秒数来自常量 `DEFAULT_ENTRY_ERROR_DELAY_MS`（第 37 到 39 行）。链上用的取号函数是前面见过的 `get_and_remove_first_entry_number`（第 167 到 202 行），变量没设的话循环一次都不进，默认项失败后走的就是失败提示，咱们把链上的流程数过了。

提示用的三个回调收在一处（第 814 到 854 行），判定的口径注释里写明了，执行函数只要返回就算它启动失败了，对本来不启动操作系统的项是会误判的，这一点咱们是照注释念的。列表耗尽了以后，`autobooted` 为假的场合才打 `notify_failure`，打的是 `Failed to boot both default and fallback entries.` 的提示，打完了就等按键。两层外壳咱们对着看，里层的 `show_menu`（第 865 到 896 行）循环调的是 `run_menu`，取到的项号是 -1 就退出，`auto_boot` 为真的话走备选项链（第 883 到 885 行），为假的话清屏后直接执行（第 886 到 890 行），顶层进来的 `autobooted` 是 0，所以默认项加全部备选项都失败以后菜单就重新画出来了，启动就停在了选择界面上，这不算真的停机，自动链只在子菜单的传递里才变成一次性的。

外层的 `grub_show_menu`（第 898 到 924 行）咱们单独看，它在 `show_menu` 返回以后的动作是查一次认证，认证不过的话打印错误再整个来一轮（第 913 到 918 行），认证过了才返回。进场的位置在 `main.c`，`grub_normal_execute` 调 `grub_show_menu` 的时候把 `autoboot` 传成 0（`grub-core/normal/main.c` 第 297 行），决策的代码全在 `menu.c`，`main.c` 承担的只有进场与特征登记，特征登记的循环把 `feature_timeout_style` 一类特征变量设为 y 并导出（第 520、574 到 578 行），生成配置的外部工具靠它们探测这一版认不认 `timeout_style` 的写法。

## 人工接管被收进 U-Boot 的倒计时窗口里

接缝咱们接在上一篇的结尾，`bootdelay_process` 选好命令串与 `autoboot_command` 拿 `stored_bootdelay` 定是否倒计时都是上一篇的内容，往下走咱们从 `abortboot` 接起，函数咱们贴出来（`common/autoboot.c` 第 418 到 433 行）。

```c
static int abortboot(int bootdelay)
{
	int abort = 0;

	if (bootdelay >= 0) {
		if (autoboot_keyed())
			abort = abortboot_key_sequence(bootdelay);
		else
			abort = abortboot_single_key(bootdelay);
	}

	if (IS_ENABLED(CONFIG_SILENT_CONSOLE) && abort)
		gd->flags &= ~GD_FLG_SILENT;

	return abort;
}
```

延迟是非负的才进倒计时，进了倒计时按 `autoboot_keyed()` 分两路（第 422 到 426 行），keyed 的一路要求按对特定的按键串或者密码，另一路是任何单键都算打断的。`autoboot_keyed()` 的定义咱们补上了上一篇留的未核项（`include/autoboot.h` 第 37 到 41 行），非沙箱平台是头文件里的内联函数，返回的就是 `IS_ENABLED(CONFIG_AUTOBOOT_KEYED)`，沙箱是例外的（`arch/sandbox/cpu/state.c` 第 385 到 390 行），配置与状态位相与的结果才是真，运行时的开关咱们只核到了位置。分水岭是编译期配置而不是运行时状态，沙箱是除外的，普通的板子编出来是哪路就是哪路。打断发生而且开着 `CONFIG_SILENT_CONSOLE` 的话，静音标志就被清掉了，静音的控制台随之出声（第 429 到 430 行）。

单键的路就是常见的 `Hit any key to stop autoboot` 提示（第 371 到 374 行的 `print_boot_delay`），全函数咱们贴出来（第 376 到 416 行）。

```c
static int abortboot_single_key(int bootdelay)
{
	int abort = 0;
	unsigned long ts;

	print_boot_delay(bootdelay);

	/*
	 * Check if key already pressed
	 */
	if (tstc()) {	/* we got a key press	*/
		getchar();	/* consume input	*/
		print_boot_delay(0);
		abort = 1;	/* don't auto boot	*/
	}

	while ((bootdelay > 0) && (!abort)) {
		--bootdelay;
		/* delay 1000 ms */
		ts = get_timer(0);
		do {
			if (tstc()) {	/* we got a key press	*/
				int key;

				abort  = 1;	/* don't auto boot	*/
				bootdelay = 0;	/* no more delay	*/
				key = getchar();/* consume input	*/
				if (IS_ENABLED(CONFIG_AUTOBOOT_USE_MENUKEY))
					menukey = key;
				break;
			}
			udelay(10000);
		} while (!abort && get_timer(ts) < 1000);

		print_boot_delay(bootdelay);
	}

	putc('\n');

	return abort;
}
```

进函数就查有没有已经按着的键（第 383 到 390 行），查到了就消费掉并且把打断置位。倒数是一秒一格的，内层每 10 毫秒查一次输入（第 407 行的 `udelay(10000)`），满一千毫秒的时候才出一格，读到键的话 `abort` 就被置成 1，剩余的延迟清了零，字符也被消费掉了，`CONFIG_AUTOBOOT_USE_MENUKEY` 开着的话键码记进的是静态变量 `menukey`（第 397 到 405 行，变量的定义在第 43 行），留给后面的 menucmd 消费。窗口里没有项级的选择，任何键的效果在咱们眼里是等价的，`menukey` 记下的只是码值，返回 1 的意思是被打断了。

## keyed 模式的三个变体，串与密码各自的比对

keyed 的总入口 `abortboot_key_sequence` 把窗口时长折成 tick（第 338 到 369 行），tick 是定时器的计数单位，折算用的 `endtick` 宏在 `include/cli.h` 第 199 行，秒到 tick 依赖的 `get_tbclk` 是板级实现，本篇没核到它的本体。提示、清缓冲与分发的三步跟着在后面（第 347 到 364 行），清缓冲调的是 `console_flush_stdin`，加密开着时 `CONFIG_CRYPT_PW` 在而且 `fallback_to_sha256` 为假的话走 crypt 变体，否则的话走 sha256 变体，加密没开的话走明文串变体。`fallback_to_sha256`（第 328 到 336 行）的名字里虽然带 fallback，管的是校验方式的退路，开着 `CONFIG_AUTOBOOT_SHA256_FALLBACK` 的时候看环境变量 `bootstopusesha256` 的取值，`CONFIG_CRYPT_PW` 开着的话恒为假，两个都没开的话恒为真，咱们把它放在这里交代清楚，免得跟备选项的链混起来。

明文串变体 `passwd_abort_key`（第 240 到 316 行）的候选串有两个来源，咱们看得到，环境变量 `bootdelaykey` 与 `bootstopkey` 是排在前面的（第 248 到 251 行），没有的话用编译期的配置补上（第 258 到 265 行），长度的上限是 64 字节（第 33 行的 `DELAY_STOP_STR_MAX_LENGTH`）。

收集的循环咱们从入口看起，有输入就存进 64 字节的缓冲，缓冲满了把最老的一字节挤出去，最近按下的字符总能参与比对（第 285 到 293 行），比对命中了就把打断置位，每轮睡的是 10 毫秒，超时的条件是 tick 越过终点（第 296 到 313 行）。`bootdelaykey` 命中的话保留自动重试的机会，`bootstopkey` 命中的话就调 `bootretry_dont_retry`，把重试的机会用掉（第 307 到 308 行），bootretry 的重试机制本体本篇没采。注释说明超时只在输入追平的时候才检查（第 281 到 283 行），为的是不漏掉快速连击。

sha256 变体 `passwd_abort_sha256` 比对的口令是一份哈希，期望值的来源是环境变量 `bootstopkeysha256`，没有的话用编译期的配置补上（第 157、168 到 169 行）。期望值里冒号以前的那段是盐，预填进输入的缓冲，比对时用户敲的字符实际拼在盐的后面（第 175 到 181 行）。`hash_parse_string` 把十六进制串转成 32 字节的期望值，转不了的话打印 `Hash %s not supported!` 然后返回的是 0（第 187 到 192 行），这个窗口就算作废了，自动的启动照走。收集的循环每来一个字符就调 `hash_block` 把缓冲全量哈希一次（第 216 到 218 行），比对走的是 `slow_equals` 的定长异或累积，注释写明选恒时比较的动机，比较花的时间是不随内容变化的，为的是不给时序侧信道留缝。期望值为空串时的行为咱们只有推定，大概率走的是解析失败后放弃的处理，crypt 变体的空串倒是已核，直接返回的也是 0。

crypt 变体 `passwd_abort_crypt` 的期望值来自环境变量 `bootstopkeycrypt`，编译期补位的开关是 `CONFIG_AUTOBOOT_STOP_STR_ENABLE`，两个都没有的话直接返回的是 0（第 82、89 到 93 行），这样的窗口永远打不断。`CONFIG_AUTOBOOT_NEVER_TIMEOUT` 开着而且一个字符没敲就按了回车的话，循环就不再看时钟了（第 106 到 110 行）。输入逐字符收进 64 字节的缓冲，超过上限的处理归走不通的一节。回车或者换行来的时候输入就算结束了，缓冲截断了以后交给 `crypt_compare` 比对（第 111 到 113 行），注释 `you had one chance` 写明的是机会只有一次（第 118 到 119 行）。三个变体的松紧咱们排一下，crypt 走的是一次定输赢，sha256 是逐字符的累积，明文串的门槛最松，窗口里按对了序列就行。

## menucmd 是按键进菜单的入口，配置区把它挂在没开按键串的分支上

自动执行的门槛咱们看 `autoboot_command`（第 493 到 519 行），函数咱们贴出来。

```c
void autoboot_command(const char *s)
{
	debug("### main_loop: bootcmd=\"%s\"\n", s ? s : "<UNDEFINED>");

	if (s && (stored_bootdelay == -2 ||
		 (stored_bootdelay != -1 && !abortboot(stored_bootdelay)))) {
		bool lock;
		int prev;

		lock = autoboot_keyed() &&
			!IS_ENABLED(CONFIG_AUTOBOOT_KEYED_CTRLC);
		if (lock)
			prev = disable_ctrlc(1); /* disable Ctrl-C checking */

		run_command_list(s, -1, 0);

		if (lock)
			disable_ctrlc(prev);	/* restore Ctrl-C checking */
	}

	if (IS_ENABLED(CONFIG_AUTOBOOT_USE_MENUKEY) &&
	    menukey == AUTOBOOT_MENUKEY) {
		s = env_get("menucmd");
		if (s)
			run_command_list(s, -1, 0);
	}
}
```

门槛在头一个 if 的判断里（第 497 到 498 行），咱们把条件念一遍，串是非空的，而且延迟要么是 -2 直通，要么不是 -1 而且 `abortboot` 没打断，-1 与 -2 的语义 `BOOTDELAY` 的帮助文本写得齐，上一篇是采过的。menukey 的消费排在最后（第 513 到 518 行），`CONFIG_AUTOBOOT_USE_MENUKEY` 开着而且记下的键码等于配置的菜单键的话，环境变量 `menucmd` 的内容就被当命令串再执行一遍，配成叹号一类的键码后，倒计时里按了它，bootcmd 是不跑的，改跑的是 menucmd，用它拉起 bootmenu 一类的菜单命令。菜单键的宏是 `AUTOBOOT_MENUKEY`（`common/autoboot.c` 第 56 到 60 行），`CONFIG_AUTOBOOT_USE_MENUKEY` 开着时取配置的 ASCII 码，否则的话恒为 0，两个菜单键的选项住在 `boot/Kconfig` 第 1839 行 `if !AUTOBOOT_KEYED` 的块里（第 1841 到 1855 行，第 1857 行是块的结尾），与按键串模式互斥而不是叠加，开了 `CONFIG_AUTOBOOT_KEYED` 的板子取不到菜单键的两个选项，menucmd 就不触发了。

按键串一层的选项区（第 1702 到 1859 行）咱们报一遍结构，`AUTOBOOT_KEYED`（第 1702 到 1709 行）的效力是把任何键打断收紧成特定串，它的子选项住第 1711 行起的 if 块（到第 1837 行）。配置的层级是三层，AUTOBOOT 的总门在头一层，KEYED 的选项住第二层，ENCRYPTION 的选项又在第三层，menukey 单独挂在没开 KEYED 的分支上。补跑的时机咱们提醒一句，menucmd 的执行块在门槛块的外面，触发的前提只来自打断按键，不打断的时候 `menukey` 保持初值 0，配置的菜单键要是停在默认的 0 而环境里又有 `menucmd`，menucmd 就会在每次自动的启动后补跑（`common/autoboot.c` 第 43、59、513 到 514 行），配菜单键的板子要配非零的键码。Kconfig 的帮助文本说 menucmd 在 boot 开始以前执行，代码里它在 bootcmd 块的后面，被打断的时候 bootcmd 不跑，顺序以代码写的那样为准。

## 走不通的几种情形

走不通的情形咱们分两边摆，挑典型的看，数目就不写死了。GRUB 侧 `default` 的值谁的都不是的时候，也就是值非数字、匹配不上任何标题或者 `id`、项号越界的场合，负数与越界的处理都是统一回落第 0 项（第 590 到 591 行），配置写错了也不报错，静默地换了目标。`timeout` 的值解析不了的话变量被撤掉（第 141 到 146 行），倒计时的风格跟着也没了，菜单还是照画的，只是停在了等输入的界面。受限项的认证不过的话这一项就不执行，自动链里把它算成启动失败的，一个备选项的名额就被消耗掉了。`fallback` 里混进标题的话，取号函数在解析失败的时候就把整个变量撤掉（第 192 到 196 行），备选项的链一次都不进，默认项失败后就没有退路可试了。默认项与全部备选项都失败的场合顶层 `autobooted` 是 0，菜单就重新画出来了，每换一项就睡 2500 毫秒的退避，链长的话等待就明显了。U-Boot 侧多数情形的现象是启动照常地走，密码输入超过 64 字节的，crypt 与 sha256 两个变体各自直接返回的是 0（第 99 到 100、208 到 212 行），处理是放弃打断而不是截断比对，`bootstopkeysha256` 的值转不成期望值也是返回 0，环境变量配错了就静默失效，keyed 窗口里没按对的话循环耗尽后返回的是 0，`key timeout` 的日志是 debug 级别默认看不见，密码忘了的表现就是启动照常，没有任何可见的提示。打断键不是配置的菜单键是单独的一类，menucmd 是不补跑的，bootcmd 也因为打断被跳过了，最后停在了命令行上，配了 menucmd 的板子按错键就是一次普通的打断。

## 终点与交接

走到终点咱们分开数，GRUB 腿改的都是环境变量与内存，`timeout` 的下场是被撤掉或者写回（第 647、690、696 行），`fallback` 的下场是被消费或者撤掉（第 190、710 行），`chosen` 与 `default` 拼了路径又恢复，菜单结构是上一篇读配置时建好的，flash 这边是不动的。U-Boot 腿改的是静态变量与控制台，`menukey` 记下了打断的键码，keyed 命中停止串的时候清掉重试标志（第 308 行），倒计时消费了控制台的输入，Ctrl-C 的检查在 keyed 执行期间被关掉又恢复（第 502 到 510 行），bootcmd 或者 menucmd 整串执行的效果归前面讲装载的 bootm 链，bootm 是 U-Boot 里装载并启动镜像的命令链，细节排在[原地执行、搬入内存或解压：怎样安排地址并避免覆盖](../05-loading-images/27-xip-ram-load-and-decompress.md)的那一篇里。MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，它没有这一层的对应物，候选判定读的是槽尾的状态标志查表，全程是自动的，槽尾标志的读法上一篇讲候选来源的时候铺过底。两条腿的答案咱们并排放好，GRUB 听环境变量的，四个变量加一个每秒一格的循环，U-Boot 听倒计时窗口的，窗口里谁按键谁说了算，窗口外原样地执行整条串。

## 证据与没核到的事

证据咱们照实报，本篇只看了源码，构建是没有做过的，QEMU 与真正的开发板上咱们没有观察过任何一次倒计时、按键打断或者备选项的退让，显示效果与按键时序都没有运行的证据。有几件事咱们核不到，正文点过名的几个被调函数（`crypt_compare`、`hash_parse_string`、`hash_block`、`bootretry_dont_retry`、`console_flush_stdin`）只核到了位置，GRUB 侧的认证协议也没采，`fallback` 列表格式的官方文档语义没核，正文按 Kconfig 的帮助文本与函数注释的口径来写。

## 结尾

选哪个候选的问题到这里答完了，下一问轮到的是它合不合格，咱们把选出的候选交给检查，头一道是长度、地址与平台的匹配，排在[长度、地址和平台匹配检查：什么样的镜像可以继续处理](30-image-sanity-checks.md)的那一篇里，循环冗余校验（CRC）、哈希与签名的检查，排在[CRC、哈希和数字签名分别检查什么](31-crc-hash-signature.md)的那一篇里。
