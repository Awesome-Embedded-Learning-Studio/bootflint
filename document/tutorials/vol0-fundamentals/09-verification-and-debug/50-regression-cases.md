---
title: "50 · 怎样用设备缺失、坏镜像和更新中断做回归用例"
description: "把上一篇留下的缺口变成用例，读 U-Boot 的单元测试框架与 pytest，再读 MCUboot 模拟器的坏签名与更新中断剧本，看完知道回归用例长什么样。"
chapter: 9
order: 50
platform: cortex-m
difficulty: intermediate
language: c
tags:
  - testing
  - uboot
  - mcuboot
  - regression
---

# 怎样用设备缺失、坏镜像和更新中断做回归用例

咱们从[QEMU、开发电脑上的 Flash 模型和实际开发板各能验证什么](49-qemu-vs-board.md)的收尾接过来，上一篇把 QEMU 与 sandbox 能验证的范围划完了，结尾留下的问题是怎么把剩下的缺口变成用例，这件事咱们本篇来做。回归用例咱们交代一句，它把一种修过的事故故意复现一遍，断言程序按修好的方式应对，改了代码再重跑一遍，哪条红了哪条就是被改坏的。

本篇假设咱们已经会 C 的基本语法，命令行也用过了，旅程第一章（bootflint 是咱们自己在写的启动程序，它的仓库旅程教程里讲复位与串口的第一章）读过或者写过等价的 Cortex-M 最小固件就行，pytest 咱们交代一句，它是 Python 的测试框架，用到它的地方咱们会当场说明。

素材咱们分两路来读，U-Boot 一路的提交锚定在 `40bafcab3bea`，咱们看它的单元测试框架与 Python 侧的测试，正文里的行号都对着提交本身，引用咱们只报项目与提交，路径与行号咱们跟着写上，链接咱们一概不放。

MCUboot 咱们交代一句，它是一个开源的启动程序库，管固件镜像的校验、选择和换版，底下咱们还要给它配一个移植层，咱们读的提交是 `e78d55046bc3`，它的模拟器在仓库顶层的 `sim` 目录里，`sim` 是把启动程序的代码套进一个 Rust 进程来跑的模拟器，Flash 与复位都是仿真出来的，两个仓库咱们都只读了源码，咱们没有构建过它们，所以能说到哪一步就说到哪一步。

## 用例的最小零件是三类断言宏

断言宏住在 U-Boot 的 `include/test/ut.h` 里，等值断言 `ut_asserteq` 的定义咱们抄在下面（第 189 到 201 行），它是每条用例的最小零件：

```c
#define ut_asserteq(expr1, expr2) ({					\
	unsigned int _val1 = (expr1), _val2 = (expr2);			\
	int __ret = 0;							\
									\
	if (_val1 != _val2) {						\
		ut_failf(uts, __FILE__, __LINE__, __func__,		\
			 #expr1 " == " #expr2,				\
			 "Expected %#x (%d), got %#x (%d)",		\
			 _val1, _val1, _val2, _val2);			\
		return CMD_RET_FAILURE;					\
	}								\
	__ret;								\
})
```

宏展开以后成了一段语句表达式，条件不成立的时候，`ut_failf` 会把出错的文件名与行号打出来，函数名与条件原文也印在了同一行，让测试函数当场就返回了 `CMD_RET_FAILURE`，`ut_failf` 的实现咱们也读了（`test/ut.c` 第 27 到 39 行），它把静音与记录的两个标志清掉，打印完了就给失败计数加一。

断言的品种咱们数下来有三类，查返回值的 `ut_asserteq`，查控制台一行的 `ut_assert_nextline`（`include/test/ut.h` 第 401 到 411 行），还有查控制台不再有输出的 `ut_assert_console_end`，成功断言 `ut_assertok`（第 393 行）就是等值断言的零值特例，后两类的期望串与实际串放在 `unit_test_state` 的两个缓冲里（`include/test/test.h` 第 79 到 80 行），每个缓冲的长度是 512 字节。

断言失败了的处理并不是中止进程，这一点咱们要看清，它记录完了当场返回，所以一条用例报出第一个失败就停，后面的断言不再执行，失败的总数就从 `uts->cur.fail_count` 里来，因为 `ut_fail` 与 `ut_failf` 都给它加了一（`test/ut.c` 第 24 与 38 行）。

## 用例登记进链接器列表，跑完数失败个数

登记宏 `UNIT_TEST` 咱们抄在下面（`include/test/test.h` 第 144 到 150 行），它把用例函数的名字交给链接器，排成了一张表，表里的每一项带着文件名与函数名：

```c
#define UNIT_TEST(_name, _flags, _suite)				\
	ll_entry_declare(struct unit_test, _name, ut_ ## _suite) = {	\
		.file = __FILE__,					\
		.name = #_name,						\
		.flags = _flags,					\
		.func = _name,						\
	}
```

驱动模型套件的用例统一用 `DM_TEST` 包裹（`include/dm/test.h` 第 145 到 146 行），咱们看到展开以后带上了 `UTF_DM` 与 `UTF_CONSOLE` 两个标志，驱动模型这个词说的是 U-Boot 管设备与驱动的那一套框架：

```c
#define DM_TEST(_name, _flags) \
	UNIT_TEST(_name, UTF_DM | UTF_CONSOLE | (_flags), dm)
```

运行侧咱们看到两处，`test/cmd_ut.c` 的第 137 到 141 行给套件名拼出 `xxx_test_` 前缀，前缀拼好了以后交给 `ut_run_list`，按表把里面的函数逐个调了起来，`ut_run_list` 在跑驱动模型的用例以前还要查一遍设备树（device tree）（`test/test-main.c` 第 718 到 730 行），设备树为空或只有根节点的时候，它就把提示打印了出来并返回了失败，提示的原话咱们留到走不通的小节里再引。

sandbox 咱们沿用上一篇的交代，它是 U-Boot 的一种板型，把 U-Boot 编成开发电脑上的普通进程，配置上的开关是 `CONFIG_UNIT_TEST`（`test/Kconfig` 第 3 到 12 行），它顺带打开了控制台记录与十六进制转储，控制台类断言用的正是它，sandbox 板型的配置在第 414 行写着 `CONFIG_UNIT_TEST=y`（`configs/sandbox_defconfig`），所以全部用例都编进了 sandbox 的默认配置。

仓库的总入口是 `test/run` 脚本，它的 `run_test` 函数把每个测试的退出码累计进了 `failures`（第 9 到 14 行），然后脚本起 pytest 跑 sandbox 板型的测试（第 42 到 47 行），咱们改一行代码，整张表就重跑了一遍，哪条红了哪条就是被改坏的，回归两个字的落点就在登记出来的表上。

## 设备缺失写成错误码加控制台各一行

设备缺失的现成用例咱们挑了两条，头一条咱们在 `test/dm/host.c` 里找（第 161 到 168 行），测 `host` 命令对不存在的设备名怎么回应，断言咱们抄在下面：

```c
	/* check 'host dev' */
	ut_asserteq(1, run_command("host dev", 0));
	ut_assert_nextline("No current host device");
	ut_assert_console_end();

	ut_asserteq(1, run_command("host dev missing", 0));
	ut_assert_nextline("No such device 'missing'");
	ut_assert_console_end();
```

三条断言咱们分开看，`run_command` 的返回值必须是 1，控制台必须恰好打出了 `No such device 'missing'` 一行，`ut_assert_console_end` 保证再往后就没有多余输出了，咱们还要补一句背景，用例在第 123 到 138 行绑定了两个真实文件当设备，`missing` 的断言跑在已有正常设备的环境里，并不是空的环境。

第二条咱们换到编程路径（`test/dm/test-fdt.c` 第 851 到 857 行），查的是设备树里找不到子设备时的错误码，登记就在引文的最后一行：

```c
	ut_asserteq(-ENODEV, device_find_first_child_by_uclass(i2c,
							UCLASS_VIDEO, &dev));
	ut_asserteq(-ENODEV, device_find_child_by_name(i2c, "missing", &dev));

	return 0;
}
DM_TEST(dm_test_first_child, UTF_SCAN_PDATA | UTF_SCAN_FDT);
```

查找函数 `device_find_child_by_name` 在 I2C 总线下找一个叫 `missing` 的子设备，返回值断言成了 `-ENODEV`，紧挨着的 `UCLASS_VIDEO` 查找断言也是同一个意思，因为 I2C 总线下面没有视频类的设备。两类失败的形态咱们归在一起，给用户看的走控制台一行，给代码看的走错误码，各自都有断言接住了。

## pytest 管 sandbox 进程，FIT 缺内核的断言也在 Python 侧

Python 侧的入口是 `test/py/test.py`，咱们数过，整个脚本的长度只有 24 行，它把 `tests/` 目录交给了 pytest，板型参数 `--bd` 的默认值就是 sandbox（`test/py/conftest.py` 第 80 到 83 行），于是每次用例都从构建目录起一个全新的 `u-boot` 子进程，起进程的代码咱们抄在下面（`test/py/console_sandbox.py` 第 45 到 61 行）：

```python
        bcfg = self.config.buildconfig
        config_spl = bcfg.get('config_spl', 'n') == 'y'
        config_vpl = bcfg.get('config_vpl', 'n') == 'y'
        if config_vpl:
            # Run TPL first, which runs VPL
            fname = '/tpl/u-boot-tpl'
        else:
            fname = '/spl/u-boot-spl' if config_spl else '/u-boot'
        print(fname)
        cmd = []
        if self.config.gdbserver:
            cmd += ['gdbserver', self.config.gdbserver]
        cmd += [self.config.build_dir + fname, '-v']
        if self.use_dtb:
            cmd += ['-d', self.config.dtb]
        cmd += self.sandbox_flags
        return Spawn(cmd, cwd=self.config.source_dir, decode_signal=True)
```

子进程的命令行带 `-v`，`use_dtb` 为真的时候再加 `-d`，设备树路径在第 335 行拼成了构建目录下的 `arch/sandbox/dts/test.dtb`，Python 用例对着子进程的串口收发命令，咱们挑最简单的 `test_version` 看，它把 `version` 命令发了出去，核对回应里的版本串（`test/py/tests/test_000_version.py` 第 12 到 21 行）。

C 侧登记的用例 pytest 也收，收集的原料是构建产物 `u-boot.sym`，收集函数拿了一个正则，从符号名里剥出了套件名与用例名（`test/py/conftest.py` 第 39 行与第 378 到 391 行），再逐条参数化成 Python 侧的子测试，所以同一张链接器列表，C 里跑也行的，Python 里驱动着跑也行的。`u-boot.sym` 是构建出来的产物，构建咱们本篇没有做，所以收集的说法只能到代码层面。

坏镜像的用例咱们看 FIT 缺内核的一条，FIT 是 U-Boot 的一种镜像格式，把内核与设备树装在了同一个文件里，做镜像的活交给 `mkimage`，做完再让 sandbox 里的 U-Boot 去 `bootm`，类上的标记要求板型是 sandbox，配置开了 FIT，构建机上还得装了 `dtc` 工具（`test/py/tests/test_fit.py` 第 152 到 169 行）。

类注释里作者自己列了一张失效类别的表，哈希错与签名错的条目在表上，缺镜像与配置错的条目也在，字段错与空数据跟镜像的过大过小都列了，假的 FDT 也占了一行，咱们要把它的身份说清，它是作者的 `TODO` 清单，并不是已测的清单。

缺内核的用例咱们抄在下面（第 450 到 460 行），它做 FIT 的时候把内核配置置空了：

```python
    def test_fit_no_kernel_load(self, ubman, fsetup):
        """Test that bootm fails when no kernel is specified"""
        cmds = self.prepare(
            ubman, fsetup,
            fdt_load='load = <%#x>;' % fsetup['fdt_addr'],
            kernel_config='',
            ramdisk_config='',
            ramdisk_load='')[0]

        output = ubman.run_command_list(cmds)
        assert "can't get kernel image!" in '\n'.join(output)
```

配置置空了以后，`bootm` 必须把 `can't get kernel image!` 报了出来，断言就在输出的合并文本里找它。坏镜像用例的写法咱们归拢一下，故意做出一个坏的，再断言启动程序拒绝它时说出了预期的话，报错文案固定下来了，回归的时候才有东西可对。

## MCUboot 的模拟器把意外复位做成回归用例

MCUboot 的模拟器咱们到仓库顶层找，`sim` 的 README 把目的写得很直白（`sim/README.rst` 第 4 到 6 行），原话咱们抄在下面：

```rst
This is a small simulator designed to exercise the mcuboot upgrade
code, specifically testing untimely reset scenarios to make sure the
code is robust.
```

原话的意思咱们转述一下，换版的代码要经得起不挑时候的复位，毛病在真正的开发板上复现一次的代价很大，在模拟器里一条测试就能把几百个中断点撒了下来。运行的方式是 `cargo test` 一条命令（`ci/sim_run.sh` 第 28 到 29 行），`cargo test` 是 Rust 的测试命令，签名算法这一类的配置全靠 Cargo 的 feature 开关（`sim/Cargo.toml` 第 7 到 37 行），默认的情况下一个都不开，它在编译时决定被测的启动配置是哪一种，模拟出来的设备一共 13 台（`sim/src/lib.rs` 第 70 到 84 行），对应的 Flash 布局各不相同。

README 第 22 到 25 行还说明它依赖以 git 子模块形式存在的外部模块，咱们的工作副本没有拉子模块，所以能不能构建能不能跑，只能算到文档与脚本的层面，咱们没有验证过。换版测试的登记处在 `sim/tests/core.rs`，登记宏 `sim_test!` 咱们抄在下面（第 42 到 50 行），场景函数的返回值代表有没有发现异常，测试要求它必须是假的，第 47 行的取反断言就是为它服务的：

```rust
macro_rules! sim_test {
    ($name:ident, $maker:ident($($margs:expr),*), $test:ident($($targs:expr),*)) => {
        test_shell!($name, r, {
            let image = r.$maker($($margs),*);
            dump_image(&image, stringify!($name));
            assert!(!image.$test($($targs),*));
        });
    };
}
```

清单咱们读过（第 52 到 77 行），第 79 行起还有 `direct_xip_first` 一类的后续条目，与本篇对得上的条目有四个，归在三类事故的名下，坏镜像的条目叫 `bad_secondary_slot`（第 52 行），写失败占的两行是 `swap_write_fail_primary` 与 `swap_write_fail_scratch`（第 67 与 68 行），状态写坏加复位的条目叫 `status_write_fails_with_reset`（第 76 行），清单本身就有文档的价值，MCUboot 把哪些事故写成了回归用例，咱们扫一眼展开过的四个条目就能看出来。每条用例还铺到全部设备（`sim/src/image.rs` 第 270 到 284 行的 `each_device`），设备不可用的打印一条警告跳过，可用的必须全部通过。

## 坏签名镜像的断言是主槽逐字节不变

坏签名的剧本咱们从造镜像看起，枚举 `ImageManipulation` 列出了能对镜像做的手脚（`sim/src/image.rs` 第 123 到 133 行），`BadSignature` 把副槽镜像的签名改坏，造镜像的函数给主槽装好镜像，给副槽装破坏过的镜像（第 398 到 411 行）。

启动程序跑完了一次以后，断言就落在了两件事上（第 1839 到 1859 行），咱们分开看，`boot_go` 本身的返回要算成功，它的原因是拒绝换版并不是崩溃，它也要通过 `verify_images(&flash, 0, 0)` 的检查，意思是主槽里的 0 号镜像还与换版以前的基准逐字节一致，主槽上没有留下换版的痕迹。

断言的方向咱们要点明，拒绝换版并不算测试里的失败，带病镜像被拒绝掉了以后，流程照常把旧版启动了起来，流程本身必须是完好的，逐字节的核对是 `verify_images` 实现层面的说法（第 2463 到 2470 行），咱们没有运行验证。

适用的范围也有条件，开头的一步查 `Caps::modifies_flash()`（第 1834 到 1837 行），配置成不写 Flash 的启动程序没有换版可拒绝，测试就返回了假，取反断言照样通过了，等于自动跳过了，`Caps::` 的实现咱们没读，正文只写它按 feature 换挡的用法。咱们把 `run_*` 场景函数的函数尾核到了三个，坏签名的 `run_signfail_upgrade`，写失败的 `run_swap_write_fail`，状态坏加复位的 `run_with_status_fails_with_reset`，它们都按有没有发现异常的口径返回，清单里其余的按同一模式推定，正文就只举核过的三个。

## 更新中断靠计数器加 `longjmp` 仿真出来

中断的机制咱们顺着数据走，Rust 的测试传一个计数器进去，它被装进 C 侧仿真上下文的 `flash_counter` 字段（`sim/mcuboot-sys/src/api.rs` 第 95 到 107 行），启动程序每做一次 Flash 的写或擦就把计数递减一，数到零的时候当场跳出，`longjmp` 咱们交代一句，它是 C 里越过函数层级直接跳回某个落点的机制。

咱们从落点看起，它在 `run.c` 的第 274 到 299 行，跳回来的一支把现场清理掉，返回的值是 `-0x13579`，Rust 侧拿返回的这个数判别中断，包成了 `Stopped`（`sim/mcuboot-sys/src/c.rs` 第 142 到 146 行），判别函数的名字是 `interrupted`（第 34 到 37 行），计数器传 `None` 的时候置零，中断返回的路就永远走不到了。

中断与撕裂写都出在 `flash_area_write` 的里面（`sim/mcuboot-sys/csupport/run.c` 第 415 到 436 行），咱们把原文抄在下面：

```c
int flash_area_write(const struct flash_area *area, uint32_t off, const void *src,
                     uint32_t len)
{
    BOOT_LOG_SIM("%s: area=%d, off=%x, len=%x", __func__,
                 area->fa_id, off, len);
    struct sim_context *ctx = sim_get_context();
    if (--(ctx->flash_counter) == 0) {
        if (ctx->flash_torn_write && len > 1) {
            /* Power failed partway through programming: all but the last
             * byte of the payload reaches the flash.  Write alignment is a
             * driver interface requirement, not a power-fail atomicity
             * guarantee, so the tear point can fall inside a write unit.
             */
            int rc = sim_flash_write_torn(area->fa_device_id,
                                          area->fa_off + off, src, len - 1);
            assert(rc == 0);
        }
        ctx->jumped++;
        longjmp(ctx->boot_jmpbuf, 1);
    }
    return sim_flash_write(area->fa_device_id, area->fa_off + off, src, len);
}
```

启动程序写 Flash 的每一步，计数就减掉了一，减到零的时候就轮到中断出场，`flash_torn_write` 为真且长度大于 1 的时候，只有载荷去掉末字节的前缀写进了 Flash，跳走的动作照样发生，注释的道理咱们转述一下，写对齐是 Flash 驱动接口的要求，并不是掉电原子性的保证，所以撕裂点可以落在一个写单元的中间。擦除函数 `flash_area_erase` 的写法是同款（第 438 到 448 行），读就不数了。

咱们换到被测代码的视角，效果与运行中的掉电完全一样，任意两次 Flash 操作的间隙都可能被切断，Flash 里留下了半成品状态，被测的代码不知道仿真在数数，它面对的就是随时会断掉再重来的环境。

随机撒中断点的驱动咱们在 `try_random_fails` 里找到（`sim/src/image.rs` 第 2427 到 2448 行），它反复用随机的中断点把同一次换版切断，每轮的计数器在 1 到剩余操作数的一半之间随机取，切断以后 Flash 就停在了半途，下一轮从状态区里记下的进度接着做，换版在中途就完成的情况下，剩下的复位点无事可做，循环按成功的分支提前收摊，注释自己交代了这个边界。

收尾的一轮不带计数器（第 2452 到 2456 行），咱们把断言抄在下面：

```rust
        match c::boot_go(&mut flash, &self.areadesc, None, None, false) {
            x if x.interrupted() => panic!("Should not be have been interrupted!"),
            x if x.success() => (),
            x => panic!("Unknown return: {:?}", x),
        }
```

收尾轮的断言是必须跑通，被中断了就 `panic!`，已修的毛病被用例接住的落点就在收尾轮上。中断点的位置每次运行都不同，`rand::rng()` 不带种子是咱们核到的，序列每次不一样是从 Rust 接口的语义推的，咱们没有运行过。

## 坏区域让 Flash 真的写不进去

坏区域咱们交代一句，它是仿真 Flash 里一段声明为写不进去的地址，失败的概率可以调，管这些的 `simflash` 是模拟器自带的 Flash 仿真件，接口上就挂着登记与清除的两个方法（`sim/simflash/src/lib.rs` 第 54 到 61 行与第 281 到 294 行），概率越界的时候直接报错，落在坏区域里的写按概率失败（第 192 到 201 行），`1.0` 就是必失败的一档。

剧本咱们看 `run_swap_write_fail`，它把主槽声明成必失败的坏区，头一轮启动的结果必须是失败得干净，而中断与成功与断言的触发都不许出现（`sim/src/image.rs` 第 1475 到 1484 行），坏区撤掉了以后，第二轮启动的换版必须做完（第 1486 到 1498 行），做完以后主槽装上了新版，副槽换回了旧版，核对就落在两条 `verify_images` 的调用上。另一个变体把坏区安在换版时中转用的 scratch 段（`sim/tests/core.rs` 第 67 与 68 行），差别只在坏区安的位置。

组合症状的用例也有一条，`run_with_status_fails_with_reset` 把状态区标成了 0.5 的失败概率，再叠加一层计数器中断的干扰（`sim/src/image.rs` 第 1985 到 2002 行），计数器取了总操作数的一半，来源咱们没细读，正文里就不展开了，断言比坏区域的剧本更宽，坏状态的写失败不许触发断言，恢复以后的至多一次校验断言咱们没全贴（第 2008 到 2016 行）。坏区域与计数器咱们比一遍，计数器中断留下的半成品在 Flash 的语义里合法，坏区域就连写都写不进去了，启动程序必须接受写不动的区域，故障消失以后倒是还要能接着干活。

## 走不通的时候

环境错的场景发生在开跑以前，构建里编进了驱动模型的测试，咱们却用没有设备树的 sandbox 进程跑 `ut dm`，`ut_run_list` 查出来的结果是设备树为空或只有根节点，就把 `Please run with test device tree:` 与 `-d arch/sandbox/dts/test.dtb` 的提示打印出来（`test/test-main.c` 第 718 到 730 行），随后的返回就是失败，套件没有执行的机会，报错把正确的跑法直接告诉了咱们。

坏签名的走不通咱们说成断言翻红，副槽里放进签名校验不过的镜像，启动配置开了写 Flash 的换版方式，`boot_go` 在第 1850 行返回了成功，第 1856 行的 `verify_images(&flash, 0, 0)` 核对主槽与基准逐字节一致，任何一条不满足的时候，数问题的 `fails` 计数就加了一，取反断言让整条测试报了红，断言核到逐字节是源码里的实现层面说法，咱们没有运行验证。

随机中断的场景咱们只能推到纸面，`try_random_fails` 把一次换版用随机数量的 Flash 操作切断若干次，每切断了一次，Flash 就停在了半途，下一轮接着做的时候，起点就是状态区里记下的进度，收尾轮没跑通的话就 `panic!`，中断点的位置每次运行都不同，这是代码层面的推定，回归的覆盖靠重复跑来积累，咱们没有跑过一轮。

## 终点、交接与证据

终点咱们报成三处，U-Boot 侧停在了设备缺失被断言成错误码与控制台各一行的地方，出处是 `test/dm/host.c` 的第 166 到 168 行与 `test/dm/test-fdt.c` 的第 851 到 853 行，Python 侧停在 pytest 把编译产物里的测试符号收集成参数化的用例（`test/py/conftest.py` 第 39 行），MCUboot 侧停在 `sim/src/image.rs` 的第 2452 到 2456 行，随机中断点撒完以后的收尾一轮不带计数器，也必须跑通了才算数。

接过来的东西咱们也对一遍，上一篇把验证手段的分界画完了，篇尾留的问题是怎么把缺口变成用例，本篇交出了四个成品答案，设备缺失在 U-Boot 用断言宏写成了错误码加控制台文案，坏镜像在两侧各有现成的剧本，更新中断在模拟器里连中断点都是测试自己撒的，坏区域把 Flash 真的写不动的场景也做成了用例。仓库的源码一行没动，两个工作副本从头到尾都是只读的。

证据的等级咱们照实写，本篇只看了源码，U-Boot 的单元测试与 pytest 都没有运行，MCUboot 的 `cargo test` 也没有运行，没有 QEMU 或开发板的观察，交叉印证倒是做了一点，MCUboot 侧的机制链在三个文件里对得上，U-Boot 侧的 `DM_TEST` 展开以后就是 `UNIT_TEST` 加两个标志，与设备缺失用例的控制台断言对得上。

没核到的事咱们摆在明面上，`cargo test` 能不能在咱们的副本上跑通，咱们没有验证，构建依赖着子模块与 Rust 的工具链，按模拟器自带的说明只能说文档层面支持，`u-boot.sym` 是构建的产物，正则实际能命中多少条的事，咱们也没有验证，`test/py/tests/` 下与本篇相关的其他用例文件只确认了文件名存在，内容咱们没读。

回归用例的写法到这里就齐了，量测的部分归下一篇接手，咱们把读者往[怎样量首行日志时间、启动总时长和内存占用](51-measuring-boot.md)交接，启动耗时与内存占用的量法是它的题目。
