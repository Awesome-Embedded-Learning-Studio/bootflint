---
title: "46 · 怎样查清哪些代码真的编进了所选镜像"
description: "沿着 U-Boot 的 Kconfig 与 Makefile 读一条配置链，看 defconfig 怎么一步步决定哪些文件进镜像，再在 bootflint 自己的构建产物上用 nm 与 size 核一遍名单。"
chapter: 9
order: 46
platform: u-boot
difficulty: intermediate
language: c
tags:
  - kconfig
  - kbuild
  - make
  - u-boot
---

# 怎样查清哪些代码真的编进了所选镜像

本篇是编九的开头一篇。笔者从上一篇[所有应用镜像都不可用时，还有哪一段能带设备进入救援](../08-update-power-loss-recovery/45-last-resort-rescue.md)读了过来，编八到那里把启动哪一份镜像的问题收了尾，连镜像全都不可用时的救援出口也交代过了。镜像选定好了，咱们手里的问题就换成了镜像里的代码按什么名单编进来，本篇读的就是名单的来路。

咱们按全册的口径交代受众，会 C 的基本语法，命令行用过了，读过[从复位到首个任务或内核入口：一条启动链怎么划段](../01-boot-map/01-splitting-the-boot-chain.md)或者写过等价 Cortex-M 最小固件的读者，读本篇就不用再备别的背景了。U-Boot 的一侧咱们读提交 `40bafcab3bea` 的工作副本，从 `make qemu_arm64_defconfig` 的命令读起，到顶层 `Makefile` 的链接命令为止，行号咱们都对着同一个提交来核。bootflint 是咱们自己在写的启动程序，它的名单写在本仓的 [`CMakeLists.txt`](../../../../CMakeLists.txt) 里，行号对着当下工作区里的源码。

路线咱们照配置链走。defconfig 交进 Kconfig 的工具，工具写出 make 和预处理器各读一份的派生文件，Makefile 拿着派生文件拼出了每个目录的名单，名单归档成了 `built-in.a`，最后的链接命令把它们链成了镜像。U-Boot 的半条咱们只读了源码，没构建过它的镜像。bootflint 的半条是本仓自己的固件，咱们在自己开发用的电脑上把它构建了一次，拿 `nm` 与 `size` 的输出对着清单核过了。

## 从 `make qemu_arm64_defconfig` 读起：defconfig 列要改的项，Kconfig 补齐其余

读的入口是一条命令，笔者对着顶层 `Makefile` 的第 684 到 688 行看，config 目标是从这里交给 `scripts/kconfig` 的，`scripts/kconfig/Makefile` 第 95 到 98 行的 `%_defconfig` 规则接手。defconfig 过的头一遍是 CPP（第 96 行），行首的空白由 sed 单独去掉（第 97 行），处理完的文件再交给 `conf --defconfig` 读入（第 98 行）。读入的结果写到 `KCONFIG_CONFIG` 指的地方，顶层 `Makefile` 第 416 行给它定的默认名是 `.config`。

咱们看到的 defconfig 写得很稀疏，只列要覆盖的项。要选中的项写成 `CONFIG_名字=y` 或者 `CONFIG_名字=数值` 的样子，`configs/qemu_arm64_defconfig` 的第 1 到 12 行全是这样的行。不要的项写成一行注释，咱们把第 25 到 27 行抄在这里：

```text
# CONFIG_DISPLAY_CPUINFO is not set
# CONFIG_DISPLAY_BOARDINFO is not set
# CONFIG_BOARD_INIT is not set
```

全文咱们数下来是 83 行，第 49 行的 `# CONFIG_MMC is not set` 也是这样的一行注释，它在后面的失败场景里要出场。`%_config` 是向后兼容的别名，`scripts/kconfig/Makefile` 的第 101 到 102 行还认它，设了 `KBUILD_DEFCONFIG` 的时候另有 `defconfig` 分支（第 82 到 93 行），qemu_arm64 的目标名带 `_defconfig` 结尾，走的还是 `%_defconfig` 规则。所以 defconfig 只是个开头，Kconfig 把没列到的项按默认值补齐了，补齐以后的 `.config` 才是完整的配置，后面的每一步读的都是它。

## `syncconfig` 写出三份派生文件，值为 n 的项一行也不写

下一个问题是 syncconfig 什么时候跑，咱们对着条件看。顶层 `Makefile` 的第 794 到 804 行写的是 `include/config/%.conf` 缺失的情形，或者它比 `.config` 旧的情形，条件成立的就重跑 syncconfig 与 `scripts/Makefile.autoconf`。它自己的实现在 `scripts/kconfig/conf.c` 的第 687 到 698 行，落在了 `sync_kconfig` 分支里，第 691 行的 `conf_write(NULL)` 把 `.config` 回写了一遍，第 695 行的 `conf_write_autoconf()` 负责生成派生文件。

syncconfig 目标的位置咱们在 `scripts/kconfig/Makefile` 的第 70 到 75 行找到了，它列在 simple-targets 的列表里（simple-targets 是同一个文件里归组目标的一个变量，列进来的目标共用同一套写法）。逐符号写出的活干在 `scripts/kconfig/confdata.c` 里，第 520 到 541 行的函数管每一行怎么写，咱们把原文抄在这里：

```c
static void
kconfig_print_symbol(FILE *fp, struct symbol *sym, const char *value, void *arg)
{

	switch (sym->type) {
	case S_BOOLEAN:
	case S_TRISTATE:
		if (*value == 'n') {
			bool skip_unset = (arg != NULL);

			if (!skip_unset)
				fprintf(fp, "# %s%s is not set\n",
				    CONFIG_, sym->name);
			return;
		}
		break;
	default:
		break;
	}

	fprintf(fp, "%s%s=%s\n", CONFIG_, sym->name, value);
}
```

布尔符号的取值只有真假两种，三态符号还多出了个模块态 m，取值轮到 n 的时候，咱们看第 527 到 533 行按 `arg` 的值决定跳不跳。写 `.config` 时传进来的 `arg` 是空指针，`# CONFIG_X is not set` 的注释行照样写出来。写 `auto.conf` 时传的却是 `(void *)1`（`confdata.c` 第 1057 行），`skip_unset` 就成立了，n 值的符号直接 return，写出来的 `auto.conf` 里就没有它了。

咱们数了一下，syncconfig 一趟下来的产出是三份文件，头一份 `include/config/auto.conf` 是 make 读的，第二份 `include/generated/autoconf.h` 是预处理器读的，最后一份 `include/config/tristate.conf` 也一并写出来了，它存的是三态符号的取值，本篇的读法用不到它。autoconf.h 里的行写成 `#define CONFIG_X 1` 的样子，依据在 `include/linux/kconfig.h` 的第 13 行，那里的注释拿 `#define CONFIG_BOOGER 1` 举了例，头文件的名字也能改，用的是环境变量 `KCONFIG_AUTOHEADER`（`confdata.c` 第 1067 到 1073 行）。写 `auto.conf` 的路子是写出一个 `.tmpconfig` 再改名，改名成功了才算生成完（第 1083 到 1091 行），第 1086 到 1088 行的注释自述 kbuild 依赖它，kbuild 是 `scripts/` 下这套构建规则的统称。

## make 把 `auto.conf` 读回来，没选中的条目就地不见了

make 读它的地方有两处，咱们一处一处对。顶层 `Makefile` 的第 743 到 746 行在 `ifeq ($(dot-config),1)` 之下写了 `-include include/config/auto.conf`，`scripts/Makefile.build` 的第 49 到 52 行也在每个目录的构建里 include 同一份，还多 include 了由传统头文件转出来的 `include/autoconf.mk`。顶层的调用写的是 `$(build)=目录` 的形式，`build` 的定义在 `scripts/Kbuild.include` 的第 79 行，展开出来的就是 `-f $(srctree)/scripts/Makefile.build obj`。config 类的目标跟这段的关系，按源码的条件是这样写的：`dot-config` 在顶层 `Makefile` 的第 298 行给的默认值是 1，同一文件里把它清成 0 的名单（第 288 到 292 行）收的是 clean、help 这一类目标，`%config` 的判定在第 319 到 325 行，而清零的名单里没有它，所以跑 `make qemu_arm64_defconfig` 的时候 `dot-config` 保持着 1，`-include` 的容错也兜得住配置文件还没生成的情形。这一段的实际效果咱们没有复跑实证过。

auto.conf 里的每一行 `CONFIG_X=y` 在 make 眼里就是一个变量赋值。U-Boot 在分两级的板子上还会构建一份 SPL，SPL 是被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot（这层分工是按通用知识交代的，本篇其实没有核），SPL 有自己一套 `CONFIG_SPL_` 开头的变量，前缀的插法写在 `scripts/Kbuild.uboot` 的第 35 到 47 行（它被 `scripts/Makefile.build` 的第 55 行 include），咱们抄在这里：

```make
ifeq ($(CONFIG_SPL_BUILD),y)
PHASE_ := SPL_
else
ifeq ($(CONFIG_VPL_BUILD),y)
PHASE_ := VPL_
else
ifeq ($(CONFIG_TPL_BUILD),y)
PHASE_ := TPL_
else
PHASE_ :=
endif
endif
endif
```

咱们读的完整镜像走的是最后 `else` 那一路，`CONFIG_SPL_BUILD` 没有定义的时候，`PHASE_` 取的就是空串，第 39 行与第 42 行给 VPL 与 TPL 的构建各留了一个分支，VPL 与 TPL 是跟 SPL 并列的 U-Boot 构建阶段（是按通用知识交代的，本篇其实没有核），同一套判定在 `scripts/Makefile.xpl` 的第 64 到 72 行还有一份。所以在完整镜像里 `CONFIG_$(PHASE_)DM` 读出来的就是 `CONFIG_DM`，在 SPL 里读出来的就是 `CONFIG_SPL_DM`。

值为 n 的项在 `auto.conf` 里没有行，上一节的函数把它们略掉了。按 make 的通用行为，没定义的变量展开出来是空串，于是 `obj-$(CONFIG_MMC)` 展开成了 `obj-`，条目记进了名叫 `obj-` 的变量里，取用的却只有 `obj-y` 与 `obj-m` 这些名字（`scripts/Makefile.lib` 的第 42 与 44 行和第 55 到 62 行，`scripts/Makefile.build` 的第 98 到 99 行，咱们都对着核过），落进 `obj-` 的条目没有规则去取，等价于删掉了。一个文件进不进镜像的问题，咱们看的就是一件事，配置变量拼完了以后，文件名落在了 `obj-y` 里没有。

## 目录 Makefile 的 `obj-$(CONFIG_...)` 行定名单

名单的行写在每层目录自己的 Makefile 里，咱们看到的句式全仓库是统一的。`drivers/Makefile` 的第 10 行写的是 `obj-$(CONFIG_$(PHASE_)DM) += core/`，第 25 到 26 行是 MMC 条目和一个无条件的 mtd 条目，咱们抄在这里：

```make
obj-$(CONFIG_$(PHASE_)MMC) += mmc/
obj-y += mtd/
```

条目的形状咱们看了有两种，`.o` 结尾的是文件条目，`/` 结尾的是目录条目，目录条目的下一层还有自己的 Makefile，一层一层地管下去。没有 CONFIG 守卫的 `obj-y` 行无条件地进。`drivers/core/` 这一层咱们也翻开看过，第 5 行把七个基础文件全列在了 `obj-y` 上，`dump.o` 单独看的是 `CONFIG_DM`（第 11 行）：

```make
obj-y	+= device.o fdtaddr.o lists.o root.o uclass.o util.o tag.o
obj-$(CONFIG_$(PHASE_)ACPIGEN) += acpi.o
obj-$(CONFIG_$(PHASE_)DEVRES) += devres.o
obj-$(CONFIG_$(PHASE_)DM_DEVICE_REMOVE)	+= device-remove.o
obj-$(CONFIG_$(PHASE_)SIMPLE_BUS)	+= simple-bus.o
obj-$(CONFIG_$(PHASE_)SIMPLE_PM_BUS)	+= simple-pm-bus.o
obj-$(CONFIG_DM)	+= dump.o
```

守卫的值从 Kconfig 来。`CONFIG_DM` 的定义在 `drivers/core/Kconfig` 的第 3 到 4 行，写的是 `def_bool y`，它前面没有挡着的依赖，所以它一直开着。`CONFIG_MMC` 的定义在 `drivers/mmc/Kconfig` 的第 3 到 7 行，咱们也抄在这里：

```kconfig
config MMC
	bool "MMC/SD/SDIO card support"
	default ARM || PPC || SANDBOX
	select BLK
	select DM_MMC
```

`CONFIG_MMC` 的默认值是 `ARM || PPC || SANDBOX`，ARM 板上默认是开的，可是 `qemu_arm64_defconfig` 的第 49 行把它明确压成了 not set，压过了默认。Kconfig 的求值实现咱们没读，只核到了 select 行的字面，选了 MMC 会自动带上 `BLK` 与 `DM_MMC` 两个配置项，名字按字面分别对着块设备与 MMC 的驱动模型，本篇没有细核它们各自的开关内容，依据就是 select 的这两行。所以 Kconfig 写的是每个选项怎么取值，目录 Makefile 写的是谁在名单上，defconfig 定的是读者要的值，三处对上了，所以文件才进得了镜像。

## `obj-y` 在 `scripts/Makefile.build` 里归档成 `built-in.a`

归档的产物叫 `built-in.a`，它是每个目录自己对象的归档，咱们看到的是一层目录配一个。目录条目怎么变成归档的问题，`scripts/Makefile.lib` 的第 41 到 45 行给的是换名的规则，咱们抄在这里：

```make
ifdef need-builtin
obj-y		:= $(patsubst %/, %/built-in.a, $(obj-y))
else
obj-y		:= $(filter-out %/, $(obj-y))
endif
```

外层要求归档（`need-builtin` 定义了）的时候，`obj-y` 里的目录条目被 patsubst 换成了 `<目录>/built-in.a`，外层没要求的时候，目录条目被 filter-out 滤掉了。`scripts/Makefile.build` 的第 373 行规则接着让 make 下降进那个子目录，子目录里照样编自己的 `.o`，也归档自己的 `built-in.a`。本目录的归档由第 387 行的规则收齐，目标一栏写的是 `$(obj)/built-in.a: $(real-obj-y) FORCE`，命令用的是 `$(AR) rcTP`，第 383 到 384 行的注释自述 U-Boot 改成了直接建 thin archive，不再走内核的脚本，thin archive 的细节咱们不展开，读者要查就查 binutils 的 ar 手册。

下降的时机咱们对着第 98 行看，收进 `subdir-builtin` 的条目才有下降，第 495 到 500 行的代码按它决定带不带 `need-builtin`，顶层 `Makefile` 的第 2216 到 2218 行下降每个目录的时候都带着 `need-builtin=1`。

`real-search`（`scripts/Makefile.lib` 的第 52 行）把 `foo.o` 这类复合目标按 `foo-objs` 与 `foo-y` 变量展开成多个源文件，普通单文件条目是原样保留的，第 61 行是 `real-obj-y` 的展开。所以咱们看到 `need-builtin` 只在外层要求时定义，没被配置选中的目录条目根本不进 `obj-y`，下降与归档这两步也就都没有了。

## 顶层 `Makefile` 用 `--whole-archive` 把各目录归档链成 `u-boot`

汇拢的起点是变量，咱们顺着看。顶层 `Makefile` 的第 1091 行把 `drivers/` 加进了 `libs-y`，第 1116 到 1129 行把目录名换成了 `%/built-in.a` 与 `%/lib.a`，第 1132 到 1133 行给出的是 `u-boot-init := $(head-y)` 与 `u-boot-main := $(libs-y)` 两个名单变量，`head-y` 是头部对象的名单（按名字读的，本篇没有细核装了哪些），名字咱们在下面的命令里还会见到。链接命令的定义在第 2101 到 2110 行，咱们抄在这里：

```make
quiet_cmd_u-boot__ ?= LD      $@
      cmd_u-boot__ ?=								\
		touch $(u-boot-main) ;						\
		$(LD) $(KBUILD_LDFLAGS) $(LDFLAGS_u-boot) -o $@			\
		-T u-boot.lds $(u-boot-init)					\
		--whole-archive							\
			$(u-boot-main)						\
		--no-whole-archive						\
		$(PLATFORM_LIBS) -Map u-boot.map;				\
		$(if $(ARCH_POSTLINK), $(MAKE) -f $(ARCH_POSTLINK) $@, true)
```

每个目录的 `built-in.a` 汇进了 `u-boot-main`，链接时被 `--whole-archive` 到 `--no-whole-archive` 包住了。按 binutils 文档的说法，这个开关让归档里的成员全部参与链接，链接器内部怎么实现的咱们没读。链接脚本 `u-boot.lds` 跟在 `-T` 的后面，`-Map u-boot.map` 顺带产出了映射文件。默认走的是非 LTO 分支，LTO 分支在 `Makefile` 的第 2085 到 2099 行另有一条命令，`CONFIG_KALLSYMS` 开着的时候链接完还要补一版带 `system_map.o` 的重链（第 2122 到 2125 行），支线的用途跟把符号名带进镜像有关（按名字读的，本篇其实没有展开），`u-boot` 目标本身的定义在第 2120 到 2121 行。

## 同一个 .c 文件里面，由 `IS_ENABLED` 与 `CONFIG_IS_ENABLED` 管到行

文件级的进出归 Makefile 管，文件内部的行编不编进去的问题，管它的是预处理器，依据是 autoconf.h 里的 `#define`。头文件进了每个 C 文件，靠的是 `scripts/Makefile.autoconf` 的第 39 到 43 行在 `UBOOTINCLUDE` 里加了 `-include $(srctree)/include/linux/kconfig.h`，而 `include/linux/kconfig.h` 的第 4 行 include 的正是 `generated/autoconf.h`。前缀链的尾巴在第 43 到 47 行，咱们抄在这里：

```c
#elif defined(CONFIG_SPL_BUILD)
#define _CONFIG_PREFIX SPL_
#else
#define _CONFIG_PREFIX
#endif
```

前缀的认法咱们数了一遍，认的只有四个宏，`USE_HOSTCC` 算的是头一个，它是给开发电脑上跑的工具用的，其余的按构建阶段排，里层的是 `CONFIG_TPL_BUILD`，往外数到了 `CONFIG_VPL_BUILD`，最外层的位置给了 `CONFIG_SPL_BUILD`，都没定义的时候前缀就是空的。`IS_ENABLED(CONFIG_FOO)` 的定义在第 29 行，按配置项给出 1 或 0 是它的用途。`CONFIG_IS_ENABLED(FOO)` 的本体在第 138 到 139 行，它挑前缀挑的是本文件的构建阶段，完整镜像里读的是 `CONFIG_FOO`，SPL 里读的是 `CONFIG_SPL_FOO`，判真假在挑完了以后。第 106 到 136 行的注释把展开语义写全了，单参数的展开在第 107 到 112 行，带一个、两个可选参数时的展开，咱们对到了第 114 到 126 行。所以咱们手里的分工是清楚的，Makefile 定的是文件在不在镜像里，`#ifdef` 定的是文件里的段在不在，两道检查读的是同一份 `.config`。

## bootflint 的名单写在 `CMakeLists.txt` 里，产物用 `nm` 与 `size` 核

bootflint 的机制里没有 Kconfig，咱们看到的名单直接写在 `add_executable` 的清单里，全部的名单来源就是它。咱们把 `CMakeLists.txt` 的第 11 到 15 行抄在这里：

```cmake
add_executable(bootflint.elf
  src/startup.S
  src/uart.c
  src/main.c
)
```

加一个 `.c` 就是加一行的活。编译选项写在了第 19 到 23 行，`-ffunction-sections` 与 `-fdata-sections` 写在了第 22 行，它们把每个函数和每段数据放进独立的段里。链接选项的几行里，第 28 行的 `-Wl,--gc-sections` 按 binutils 文档的说法把没人引用的段丢掉，实现咱们没读，第 29 行的 `-Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map` 让链接同时产出了 `bootflint.map`。

所以核对名单的时候，`--gc-sections` 是咱们最需要留心的开关，它是唯一会静默少掉代码的，被丢弃的函数不会再出现在 `nm` 的输出里。第 42 到 44 行在构建尾自动跑了 `size`，工具链在 [`cmake/arm-none-eabi.cmake`](../../../../cmake/arm-none-eabi.cmake) 的第 7 到 10 行定了，编译器定的是哪一个，`objcopy` 与 `size` 定的是哪一份，都写在了那几行里。`objcopy` 是 binutils 里转换目标文件格式的工具（按通用知识交代，本篇其实没有细核）。

咱们在开发电脑上把 bootflint 构建了一次，用的目录是 `/tmp/vol0-46/`，构建的日子是 2026-12-01。配置与编译咱们连在了同一次执行里做完，查看也是同一趟做的，做完的产物没有进仓库。cmake 报的工具链是 GNU 16.2.0，咱们看到的位置在 `/usr/sbin/arm-none-eabi-gcc`。下面的命令与输出照那次执行原样录的，数字也只对这一次的构建成立，换了工具链或者改了源码的话，咱们看到的数字就会变。

```bash
cmake -S /home/charliechen/bootflint -B /tmp/vol0-46/build
cmake --build /tmp/vol0-46/build
echo '=== nm -n /tmp/vol0-46/build/bootflint.elf ==='
arm-none-eabi-nm -n /tmp/vol0-46/build/bootflint.elf
echo '=== arm-none-eabi-size /tmp/vol0-46/build/bootflint.elf ==='
arm-none-eabi-size /tmp/vol0-46/build/bootflint.elf
```

```text
[ 20%] Building ASM object CMakeFiles/bootflint.elf.dir/src/startup.S.obj
[ 40%] Building C object CMakeFiles/bootflint.elf.dir/src/uart.c.obj
[ 60%] Building C object CMakeFiles/bootflint.elf.dir/src/main.c.obj
[ 80%] Linking C executable bootflint.elf
[ 80%] Built target bootflint.elf
[100%] Generating bootflint.bin
   text	   data	    bss	    dec	    hex	filename
    200	      0	      0	    200	     c8	/tmp/vol0-46/build/bootflint.elf
[100%] Built target binary
=== nm -n /tmp/vol0-46/build/bootflint.elf ===
00000008 T Reset_Handler
00000048 T uart_init
00000058 T uart_puts
00000088 T main
000000c8 T _etext
000000c8 A _sidata
20000000 B _ebss
20000000 D _edata
20000000 B _sbss
20000000 D _sdata
20010000 T _estack
=== arm-none-eabi-size /tmp/vol0-46/build/bootflint.elf ===
   text	   data	    bss	    dec	    hex	filename
    200	      0	      0	    200	     c8	/tmp/vol0-46/build/bootflint.elf
```

两张 `size` 表的数值相同，头一张是构建尾的 `POST_BUILD` 自动跑出来的（`CMakeLists.txt` 第 42 到 44 行），后头带 `=== ` 标记的是咱们显式调出来的。`nm` 的符号与清单对得上，咱们一组一组对的，[`src/startup.S`](../../../../src/startup.S) 供了 `Reset_Handler`，[`src/uart.c`](../../../../src/uart.c) 供了 `uart_init` 与 `uart_puts`，[`src/main.c`](../../../../src/main.c) 供了 `main`。`_sidata` 与 `_etext` 这些符号的出处是 [`src/linker.ld`](../../../../src/linker.ld)，`_sbss` 也是同一份脚本给的，它们的用途归下一篇讲。列表里 11 个符号的类型字母全是大写的，大写的类型字母对应的就是全局符号，本地符号没有列（`nm -a` 才带），所以名单不能当成只有这些符号来读。

## 走不通的时候：MMC 被压掉，或者 `.config` 根本没有

咱们要看的头一个场景出在 MMC 上。`drivers/mmc/Kconfig` 的第 5 行写的默认值是 `ARM || PPC || SANDBOX`，ARM 板本来是给开的，可是 `qemu_arm64_defconfig` 的第 49 行把它压成了 not set，压过了默认。

往下游走的每一步咱们都核到了对应的行。生成 `auto.conf` 的时候，n 值的符号被 `kconfig_print_symbol` 略掉了（参数来自 `confdata.c` 第 1057 行），make 里 `CONFIG_MMC` 展开成了空串，`drivers/Makefile` 的第 25 行成了 `obj- += mmc/`，条目落进了没人读的变量里。名单里没有 `drivers/mmc/` 的位置，它也就进不了 `obj-y` 了，`drivers/mmc/Makefile` 的第 6 到 15 行里，`mmc.o` 与 `mmc-uclass.o` 这些也就一个都不编了，`drivers/built-in.a` 里没有它们的位置，顶层的链接（第 2104 到 2110 行）也收不到它们。逐环推定下来的话，`u-boot` 里没有 MMC 驱动的代码，`u-boot.map` 里查不到 mmc 相关的符号。链条上的每一步都有源码撑着，可是咱们没有构建过 U-Boot，最终的结果没观察过，所以结果按推定写，读的时候带着这个限定。

另一个场景咱们摆在配置文件本身。树里没跑过任何 `*_defconfig` 的时候，咱们直接 `make`，顶层 `Makefile` 的第 781 到 788 行规则等着它：

```make
$(KCONFIG_CONFIG):
	@echo >&2 '***'
	@echo >&2 '*** Configuration file "$@" not found!'
	@echo >&2 '***'
	@echo >&2 '*** Please run some configurator (e.g. "make oldconfig" or'
	@echo >&2 '*** "make menuconfig" or "make xconfig").'
	@echo >&2 '***'
	@/bin/false
```

提示打完了就轮到 `/bin/false`，构建当场就中止了。规则写在 `ifeq ($(may-sync-config),1)` 的条件里（第 774 到 775 行），挂的目标是 `$(KCONFIG_CONFIG)` 也就是 `.config` 这个单独的名字，config 类的目标不归它管。`dot-config` 的清零名单（第 288 到 292 行）里也没有 `%config`，默认的 1（第 298 行）照旧保持着，所以咱们直接 `make qemu_arm64_defconfig` 的话，它是不会被拦住的。

## 终点与交接：两份 ELF 配两份映射文件

两个出口咱们在前面的路上都到过了。U-Boot 的出口是链接命令本身，活到 `--whole-archive` 环节的成员就是镜像里的代码。bootflint 的出口是 `/tmp/vol0-46/build/bootflint.elf` 这个文件，`nm -n` 的符号表与 `size` 的三段数是咱们读它的窗口。咱们接到的读法，是编一里[读前怎么选定源码版本、目标机器和构建配置](../01-boot-map/04-picking-source-version-and-config.md)那一篇定下的口径，项目与提交与 defconfig 的挑法都写在里面，编八到上一篇把启动哪一份收了尾，本篇接的是镜像里的代码从哪来。

改动咱们一条也没做，运行状态咱们一处也没动，本篇是看的路径。U-Boot 咱们只读没构建，bootflint 的产物全在 `/tmp/vol0-46/`，没有一份进了仓库。留下来的是能查的产物，咱们数了一下是两对，U-Boot 的一对是 `u-boot` 与 `u-boot.map`（顶层 `Makefile` 第 2109 行给的），bootflint 的一对是 `bootflint.elf` 与 `bootflint.map`（`CMakeLists.txt` 第 29 行定的），下一篇核对入口与地址用的就是它们。

## 证据等级与没核到的地方

U-Boot 的半条咱们只看了源码，它的构建咱们没有跑过，`auto.conf` 这样的派生文件，`built-in.a` 这样的归档，还有 `u-boot` 与 `u-boot.map` 的实物，咱们一件也没有观察到，涉及它们的句子都写成了机制或者推定。bootflint 的半条是本仓自己的固件，咱们在 2026-12-01 的那一天构建过一次，地点选在了 `/tmp/vol0-46/`，`nm` 与 `size` 的输出都来自那一次。凭通用知识写下的还有几处，SPL 由启动 ROM 带起、SPL 再带起完整 U-Boot 的分工是通用知识的交代，本篇其实没有核，make 展开空串是按通用行为表述的，`--whole-archive` 与 `--gc-sections` 的效果按 binutils 文档的说法写，开关的位置都核到了，链接器的内部咱们没读。Kconfig 的求值实现咱们也没读，MMC 带动 `BLK` 与 `DM_MMC` 的说法，只核到了 select 行的字面。

下一篇是[用 ELF、链接映射和反汇编核对入口与地址](47-elf-map-and-disassembly.md)，它接手的问题是入口与地址的核对，用的工具是 `objdump -h` 与 `-d`，搭配的是 `nm -n` 与 `.map`，咱们在本篇攒下的 `bootflint.elf` 与 `bootflint.map` 到那边就用上了。
