---
title: "04 · 读前怎么选定源码版本、目标机器和构建配置"
description: "读五个上游仓库各自的配置入口，学会从提交号、板级配置一路查到让某个源文件被编进去的那一行。"
chapter: 1
order: 4
platform: u-boot
difficulty: beginner
language: c
tags:
  - kconfig
  - defconfig
  - build-system
  - source-reading
---

# 读前怎么选定源码版本、目标机器和构建配置

本篇假设咱们会 C 的基本语法、会用命令行、读过 [bootflint 旅程](../../../journey/index.md)里带咱们写最小固件、点亮串口的那一章也行（bootflint 是咱们自己在写的启动程序），或者写过等价的 Cortex-M 最小固件。手边要有五个上游仓库的工作副本，也就是本册引用的 U-Boot、RT-Thread（一个开源的实时操作系统）、FreeRTOS-Kernel（FreeRTOS 的内核仓库，FreeRTOS 是一个开源的实时操作系统内核）、MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版）和 GRUB，它们各自停在一个固定的提交上。MCUboot 底下还配着的一层是移植层，MCUboot 的 `docs/design.md` 把库和移植层分成两个包。

上一篇咱们读了[对照 Cortex-M、U-Boot 直启 Linux 与 UEFI 启动 GRUB](03-three-boot-chains.md)的那一篇，那里讲的启动链有三条，咱们看到了它们各自在哪儿交接。那些行号都是有一个前提的，读的源码得是同一个提交，构建用的得是同一份配置。换了一个提交，同一个函数可能挪了地方，而换了一份配置的话，那个文件就根本不会被编进去的。所以本篇不讲处理器，只讲读代码以前要定下的三样东西，也就是咱们说的提交号、目标机器和配置入口。

提交号定的是读哪一版源码，目标机器定的是哪块板子，配置入口定的是哪些代码会被编进去。另外还讲了一个查法，从一个符号名反查到让它生效的那一行配置，因为前面三样定了以后，咱们读代码时最常问的其实就是这个问题。

## 五个仓库各停在哪个提交上，一条命令就能问到

五个上游仓库的行号各对着一个固定的提交，U-Boot 的 `40bafcab3bea`，RT-Thread 的 `b3e0697cd21d`，FreeRTOS-Kernel 的 `54c60e7cbab7`，MCUboot 的 `e78d55046bc3`，GRUB 的 `b07cc37ca64f`，而 bootflint 自己的行号对着仓库里现在这一版。笔者在开发电脑上跑的是一条只读的 git 命令，它是什么都不会改动的：

```bash
for p in u-boot rt-thread FreeRTOS-Kernel mcuboot grub; do echo "=== $p ==="; echo "HEAD: $(git -C $p rev-parse HEAD)"; echo "shallow: $(git -C $p rev-parse --is-shallow-repository)"; echo "shallow file: $(test -f $p/.git/shallow && echo exists || echo missing)"; echo "origin: $(git -C $p config --get remote.origin.url)"; echo "--- .gitmodules ---"; cat $p/.gitmodules 2>/dev/null || echo "(no .gitmodules)"; echo "--- submodule status ---"; git -C $p submodule status 2>&1; done
```

输出里的 `HEAD` 行就是上面列的五个提交号，笔者只贴了 U-Boot 的一段和 FreeRTOS-Kernel 的一段：

```text
=== u-boot ===
HEAD: 40bafcab3bea0511eb3925da2f0fdc1df9758e3d
shallow: true
shallow file: exists
origin: https://github.com/u-boot/u-boot.git
--- .gitmodules ---
(no .gitmodules)
--- submodule status ---
```

```text
=== FreeRTOS-Kernel ===
HEAD: 54c60e7cbab79a50c293a26e74f7c4f1bb3bbc51
shallow: true
shallow file: exists
origin: https://github.com/FreeRTOS/FreeRTOS-Kernel.git
--- .gitmodules ---
	path = portable/ThirdParty/Partner-Supported-Ports
	path = portable/ThirdParty/Community-Supported-Ports
--- submodule status ---
-bae4c7aa19009825ba48071a8fe25dcb8be84880 portable/ThirdParty/Community-Supported-Ports
-fccbbce9bd7e227ee211b01fdbbcf133dc3a474a portable/ThirdParty/Partner-Supported-Ports
```

`shallow: true` 说明了这些副本是浅克隆，也就是只拉了最近的几个提交，更早的历史没有拉。笔者对着自己手上的副本又跑了一遍，跑出来的五个 `shallow` 都是 `true`，和上面贴的两段是一致的。`submodule status` 每行开头的 `-` 表示那个子模块没拉取过，目录是空的。子模块是一个仓库引用另一个仓库的办法，被引用的那部分代码在主仓库里只留一个地址。而行号由提交决定，克隆得深还是浅其实并不影响它，所以咱们读行号时只认提交号就够了。

## U-Boot：defconfig 写板子，Kconfig 的默认值补上它没写的项

U-Boot 的目标机器从一个 defconfig 文件开始定，defconfig 就是默认的配置文件，每一行写的都是一个 `CONFIG_名=值`。笔者读的是 `configs/qemu_arm64_defconfig`，它属于 U-Boot 的提交 `40bafcab3bea`，开头的三行就够用了：

```text
CONFIG_ARM=y
CONFIG_KVM_VIRT_INS=y
CONFIG_ARCH_QEMU=y
```

`CONFIG_ARM=y` 的作用是让构建系统去读 `arch/arm/Kconfig`，而 `CONFIG_ARCH_QEMU=y` 选中的是 QEMU 里的板子。这里有一处容易读错的地方，笔者翻遍了整个文件，里面是没有 `CONFIG_TARGET_QEMU_ARM_64BIT=y` 这一行的。而 32 位用的 `configs/qemu_arm_defconfig` 第 9 行是明写了 `CONFIG_TARGET_QEMU_ARM_32BIT=y` 的，两份放在一起看的时候才知道差在哪里。64 位是靠下面这个 Kconfig 文件补上的，位置在 `arch/arm/mach-qemu/Kconfig` 的第 1 到 10 行：

```text
if ARCH_QEMU

config SYS_VENDOR
	default "emulation"

choice
	prompt "QEMU ARM architecture"
	default TARGET_QEMU_ARM_64BIT

```

Kconfig 是 Linux 内核的那套配置语言，而 U-Boot 和 Zephyr 都借用了它。Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面，那一层的源码放在 `boot/zephyr/`，最后跳转到应用的那一步也由它做。说回 Kconfig 的写法，`config 名字` 定义的是一个选项，`default` 给的是默认值，`if 条件` 包住的部分只在条件成立时才存在。笔者读上面那段的时候在第 8 行停了一下，`choice` 块里的 `default TARGET_QEMU_ARM_64BIT`，说的就是这个二选一在 defconfig 没写时取 64 位。而第 1 行的 `if ARCH_QEMU` 包住了整个文件，包括的就有这个 `choice` 块和 `TARGET_QEMU_ARM_64BIT`，所以 `CONFIG_ARCH_QEMU=y` 这个前提不成立的话，`TARGET_QEMU_ARM_64BIT` 根本就不存在了。再往下第 17 到 20 行的 `TARGET_QEMU_ARM_64BIT` 还 `select ARM64`，`select` 的意思是选了我就连带打开你：

```text
config TARGET_QEMU_ARM_64BIT
	bool "ARMv8, 64bit"
	select ARM64
	select BOARD_LATE_INIT
```

同一文件的第 31 到 37 行把板级目录的名字也定了下来，后面读到 `board/emulation/qemu-arm/` 时咱们要回来对着它看：

```text
if TARGET_QEMU_ARM_32BIT || TARGET_QEMU_ARM_64BIT

config SYS_BOARD
	default "qemu-arm"

config SYS_CONFIG_NAME
	default "qemu-arm"
```

咱们把 `SYS_VENDOR` 的 `emulation` 加上 `SYS_BOARD` 的 `qemu-arm`，拼出来的正是 `board/emulation/qemu-arm/`。所以读 U-Boot 的配置时，defconfig 只是其中的一部分，Kconfig 里的 `default` 和 `select` 也会往结果里加东西。`make qemu_arm64_defconfig` 命中的是 `scripts/kconfig/Makefile` 第 95 到 98 行的 `%_defconfig` 规则，它把 defconfig 交给了 Kconfig 工具，从顶层 `Kconfig` 顺着 `source` 读全部的子文件，算出每个选项的值，结果写进 `.config`。而后面看到的 Makefile 规则读的都是 `.config` 换成的 `auto.conf`。

## U-Boot：从 `boot_jump_linux` 查到 `CONFIG_LIB_BOOTM`

而上一节留下的问题是，`.config` 算出来以后是什么样的、Makefile 怎么用它。反向的查法咱们拿 `boot_jump_linux` 练一遍，它是 U-Boot 把处理器交给 Linux 内核的函数。符号本身在 `arch/arm/lib/bootm.c` 的第 257 行和第 300 行，而决定这个文件编不编的，是同目录的 `Makefile`，它出自 U-Boot 的提交 `40bafcab3bea`：

```make
obj-$(CONFIG_$(PHASE_)LIB_BOOTM) += bootm.o
```

咱们说 `obj-条件 += 文件.o` 是 kbuild 的写法，kbuild 是 Linux 内核和 U-Boot 用的那套构建系统，而它是基于 Makefile 的。条件展开成了 `y`，这个 C 文件就编进了 `built-in.a`，再链进了镜像。`built-in.a` 是每个目录把自己的目标文件打包成的静态库。条件展开成了空，`obj-` 就是个空的目标，什么都不编。`$(PHASE_)` 是构建阶段的前缀，完整的 U-Boot 里它是空的，所以这一行等于 `obj-$(CONFIG_LIB_BOOTM)`。`CONFIG_` 开头的名字能在 Makefile 里当变量用，靠的是 `scripts/Makefile.build` 第 51 行，它进每个目录以前读的是 `include/config/auto.conf`，也就是 `.config` 换成 Makefile 语法的那个版本：

```make
-include include/config/auto.conf
```

同样的写法在 `common/Makefile` 第 20 行是 `obj-y += board_f.o`，而在 `board/emulation/qemu-arm/Makefile` 的第 3 行是 `obj-y += qemu-arm.o`。笔者把这两行和上面的 `obj-$(CONFIG_$(PHASE_)LIB_BOOTM)` 比过一次，`obj-y` 里是没有 `$(CONFIG_...)` 的，所以它们在任何配置下都是要编的，而 `board_init_f`（`board_f.o` 里定义的 C 函数）和板级文件都是这样的。板级目录的名字 `board/emulation/qemu-arm/`，正是上一节 `SYS_VENDOR` 和 `SYS_BOARD` 两个默认值拼出来的。

## RT-Thread：配置写在 `rtconfig.h` 里，`GetDepend` 读它

RT-Thread 是没有 defconfig 的。而 BSP 也就是板级支持包，代表的是一块板子对应的源码目录，它的目录里直接放着 `.config` 和 `rtconfig.h`。两份文件是同一份配置的两种写法，`.config` 是给 Kconfig 工具读的，`rtconfig.h` 是给 C 预处理器和构建脚本读的。笔者拿的是 Blue Pill（一块用 STM32F103 芯片的小开发板）这块板子，属于 RT-Thread 的提交 `b3e0697cd21d`，`.config` 第 1 行写的是 `CONFIG_SOC_STM32F103C8=y`，对应的 `rtconfig.h` 开头四行是这样的：

```c
#ifndef RT_CONFIG_H__
#define RT_CONFIG_H__

#define SOC_STM32F103C8
```

`CONFIG_SOC_STM32F103C8=y` 对应的是 `#define SOC_STM32F103C8`，笔者把两行对过，名字去掉了前缀，值变成了有没有定义。这块板子的芯片为什么是默认的，BSP 根目录 `Kconfig` 第 8 到 15 行给了答案，`default SOC_STM32F103C8`，而它又 `select` 了 `RT_USING_COMPONENTS_INIT` 和 `RT_USING_USER_MAIN`，上一篇讲接手时用到的 `RT_USING_USER_MAIN` 就是从这里连带打开的：

```text
choice
    prompt "Select SOC"
    default SOC_STM32F103C8
    config SOC_STM32F103C8
        bool "STM32F103C8"
        select SOC_SERIES_STM32F1
        select RT_USING_COMPONENTS_INIT
        select RT_USING_USER_MAIN
```

咱们说的 SCons 是 RT-Thread 的构建工具，Python 写的构建工具，每个目录下的 `SConscript` 相当于 U-Boot 的 `Makefile`。而一组源文件编不编，由 `tools/building.py` 第 685 到 688 行的 `DefineGroup` 决定，它开头就调了 `GetDepend`，条件不成立就返回了空列表：

```python
def DefineGroup(name, src, depend, **parameters):
    global Env
    if not GetDepend(depend):
        return []
```

```python
def GetDepend(depend):
    building = True
    if type(depend) == type('str'):
        if not depend in BuildOptions or BuildOptions[depend] == 0:
            building = False
```

`GetDepend` 在同文件的第 511 到 515 行，它查的是 `BuildOptions` 这个字典，字典是构建脚本打开当前目录的 `rtconfig.h`，用 C 预处理器把里面的 `#define` 收进去得到的。宏存在而且值不是 0，咱们才会把这一组源文件编进去。`board/SConscript` 第 16 行登记板级文件时写的是 `depend = ['']`，空字符串是恒成立的，所以 `board.c` 无条件编。从符号查配置的路径于是很清楚了，咱们找到符号所在的 `SConscript`，看 `DefineGroup` 的 `depend` 参数里列了哪个宏，再回 `rtconfig.h` 里看它定义了没有。

## FreeRTOS：配置是一个头文件，端口层靠 include 路径

RT-Thread 那边配置是写在头文件里的，而 FreeRTOS 更进一步，连 Kconfig 都没有了。FreeRTOS-Kernel 的提交 `54c60e7cbab7` 里，配置其实就是一个 C 头文件 `FreeRTOSConfig.h`，应用工程把它放到了 include 路径上。内核在 `include/FreeRTOS.h` 第 58 行 `#include` 了它，后面第 178 到 180 行检查了必须项，缺了咱们就会看到 `#error` 停下：

```c
#ifndef configMINIMAL_STACK_SIZE
    #error Missing definition:  configMINIMAL_STACK_SIZE must be defined in FreeRTOSConfig.h.  configMINIMAL_STACK_SIZE defines the size (in words) of the stack allocated to the idle task.  Refer to the demo project provided for your port for a suitable value.
#endif
```

这样的检查在第 178 到 196 行里有五处，而 `configMAX_PRIORITIES` 和 `configUSE_PREEMPTION` 也在里面。内核源码里的 `#if configXXX` 直接对应 `FreeRTOSConfig.h` 里的 `#define configXXX`，这就是咱们在 FreeRTOS 里从符号查配置的办法。仓库自带的模板在 `examples/template_configuration/FreeRTOSConfig.h`，而不在 `sample_configuration` 下，后者在这个提交里是不存在的。

咱们把跟具体 CPU 和编译器打交道的那几个文件叫端口层，比如 `portable/GCC/ARM_CM3/` 下的 `port.c` 和 `portmacro.h`。端口层是不靠配置宏来选中的，`include/portable.h` 的第 52 到 54 行直接写了 `#include "portmacro.h"`，编译器按 include 路径的顺序找到哪一份就用哪一份：

```c
#ifndef portENTER_CRITICAL
    #include "portmacro.h"
#endif
```

所以读一个 FreeRTOS 工程时，笔者会去编译命令里找 `-I` 参数有没有指向某个 `portable/` 子目录，那里才是目标机器真正被定下来的地方。至于 `port.c` 是怎样被编进镜像的，本册里笔者没有应用工程可对照，所以这一步笔者没核到。

## MCUboot：`prj.conf` 是配置，目标机器由设备树提供

咱们要读的 MCUboot 在 Zephyr 上，其实是一个 Zephyr 应用。`boot/zephyr/CMakeLists.txt` 第 18 行的 `find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})`，做的事是让 CMake 去读 Zephyr 的构建脚本，配置文件则是 `boot/zephyr/` 下的 `prj.conf`。它的写法跟 defconfig 一样是 `CONFIG_名=值`，区别在于 Zephyr 的板子由构建命令选，`prj.conf` 里是不写板名的。有些选项名不是手写的，`boot/zephyr/Kconfig` 第 1059 到 1061 行用 Zephyr 的 `module` 语法，加了一个日志模板，生成了 `CONFIG_MCUBOOT_LOG_LEVEL_INF` 这一类名字，提交则是 MCUboot 的 `e78d55046bc3`：

```text
module = MCUBOOT
module-str = MCUBoot bootloader
source "subsys/logging/Kconfig.template.log_config"
```

目标机器在源码里咱们只能核到一件事，板子的设备树里必须有 MCUboot 要的那几个分区节点。设备树（device tree）是描述板上有什么硬件的一棵数据结构，而 Zephyr 从它读 Flash 分区。`boot/zephyr/include/target.h` 第 11 到 16 行留了一个旧式的入口，定义了 `MCUBOOT_TARGET_CONFIG` 就包含它指向的板级头文件，没定义的话就从设备树取 Flash 对齐和槽位。这个提交里是没有 `boot/zephyr/targets/` 目录的，笔者用 `ls boot/zephyr/` 核过一遍，里面列出来的是 `arch`、`boards`、`socs`、`include`、`kernel` 这些子目录和一批源码文件。

## GRUB：`configure` 的两个参数，`Makefile.core.def` 的标签

GRUB 是既没有 Kconfig 也没有 defconfig 的，用的是 GNU autotools 那套 `configure` 脚本，咱们说的 `configure` 是一个 shell 脚本，按的是命令行参数，生成的结果是 `Makefile`。目标机器的决定靠的是两个参数，`--target` 给的是 CPU，`--with-platform` 给的是固件平台，`configure.ac` 第 2419 到 2420 行把它们存进了两个变量，再替换进生成的 `Makefile`，提交则是 GRUB 的 `b07cc37ca64f`：

```m4
GRUB_TARGET_CPU="${target_cpu}"
GRUB_PLATFORM="${platform}"
```

咱们要找的源文件归哪个平台，是写在 `grub-core/Makefile.core.def` 里的，它的格式是 `标签 = 文件`。第 149 行的标签是 `common`，全平台都编的，第 241 行的标签是 `x86_64_efi`，只在 x86_64 加 efi 的平台编：

```text
  common = kern/main.c;
```

```text
  x86_64_efi = kern/i386/efi/init.c;
```

咱们从符号查配置时，就在这个文件里找符号所在的源文件，看它行首的标签是 `common` 还是某个 `CPU_平台` 的组合。标签里的组合合不合法，`configure.ac` 第 161 到 206 行的 `case` 表是管它的，下一节咱们会用到它。

## 配置没开或选错目标时，代码在哪一行停下

U-Boot 的 `CONFIG_LIB_BOOTM` 没被选中时，`arch/arm/lib/Makefile` 第 12 行展开成了 `obj- += bootm.o`，`bootm.o` 就不进 `built-in.a` 了。麻烦的地方在于这个选项是隐藏的，`boot/Kconfig` 第 39 到 40 行只有 `bool` 而没有 prompt，读者改 `.config` 是改不了它的，它是由别处 `select` 来的。本册是没有构建过的，`bootm.c` 第 391 行对 `boot_jump_linux` 的引用会不会报未定义，笔者手里没有报错原文。

FreeRTOS 缺必须项的时候，预处理器会停在 `include/FreeRTOS.h` 第 178 到 180 行的那个检查上，而 `#error` 在第 179 行，报的就是上面贴过的那句 `Missing definition: configMINIMAL_STACK_SIZE must be defined in FreeRTOSConfig.h`，编译就停在了这个翻译单元里。笔者看下来这是四条里最直白的一条。

在 MCUboot 里咱们能看到选错目标机器最直接的一条分支。板子的设备树里没有 `slot0_partition` 节点，或者没有 `slot1_partition` 而 `CONFIG_SINGLE_APPLICATION_SLOT`、`CONFIG_SINGLE_APPLICATION_SLOT_RAM_LOAD` 两个也没开任何一个，`boot/zephyr/include/target.h` 第 34 到 40 行的检查就会命中：

```c
#if !defined(FLASH_ALIGN) || \
    !(PARTITION_EXISTS(slot0_partition)) || \
    !(PARTITION_EXISTS(slot1_partition) || defined(CONFIG_SINGLE_APPLICATION_SLOT) || \
      defined(CONFIG_SINGLE_APPLICATION_SLOT_RAM_LOAD)) || \
    (defined(CONFIG_BOOT_SWAP_USING_SCRATCH) && !PARTITION_EXISTS(scratch_partition))
#error "Target support is incomplete; cannot build mcuboot."
#endif
```

咱们给 GRUB 配上不合法的组合时，比如 `--target=arm64-linux` 配上了 `--with-platform=pc`，停下的是 `configure` 自己，而还没轮到编译器。`configure.ac` 第 205 行是表格最后的兜底分支：

```m4
  *) AC_MSG_ERROR([platform "$platform" is not supported for target CPU "$target_cpu"]) ;;
```

它会打印方括号里的那句话，以非零的状态退出，`Makefile` 就根本不会生成了。笔者没有运行过 `configure`，autotools 在那句话前面加的前缀是什么，笔者没核到。

## 读完本篇，提交号、目标机器、配置入口和一个查法

往下一编走的时候，咱们手里应该有的东西是这样的，每一条都说明它是什么：

- 提交号，一个仓库一个号，是五个上游仓库各自停住的那个提交，靠一条只读的 `git rev-parse HEAD` 记下来。
- 目标机器，U-Boot 在 `configs/qemu_arm64_defconfig` 里定，RT-Thread 在 BSP 目录里定，FreeRTOS 在编译命令的 `-I` 路径里定，MCUboot 在板子的设备树里定，GRUB 在 `./configure` 的 `--target` 和 `--with-platform` 里定。
- 配置入口，U-Boot 是 `configs/qemu_arm64_defconfig`，RT-Thread 是 `bsp/stm32/stm32f103-blue-pill/rtconfig.h`，FreeRTOS 是 `examples/template_configuration/FreeRTOSConfig.h`，MCUboot 是 `boot/zephyr/prj.conf`，GRUB 是 `./configure` 的两个参数。
- 一个查法，从符号所在的 `Makefile`、`SConscript` 或 `Makefile.core.def` 里，找到让它编进去的那一行。FreeRTOS 的配置不在这些构建文件里。咱们查它的时候，拿内核源码里的 `#if configXXX` 去对 `FreeRTOSConfig.h` 里的 `#define configXXX`，而 `-I` 参数既说明那个头文件放在哪，也说明用的是哪个端口层。

本篇只看了源码，另外在开发电脑上跑了几条只读的 git 命令，笔者没有构建，也没有在 QEMU 或者真正的开发板上运行过。下面几件是笔者没能核到的，读者可以自己顺着查：

- `CONFIG_LIB_BOOTM` 是由谁 `select` 的，读者可以在 U-Boot 的 `arch/arm/Kconfig` 和 `boot/Kconfig` 里搜 `select LIB_BOOTM`。
- `$(PHASE_)` 的赋值行，要到 `scripts/` 或顶层 `Kbuild` 里去搜 `PHASE_`。
- `rtconfig.h` 是哪个工具生成的，笔者没查到。
- `port.c` 怎样编进镜像，要看应用工程，本册里没有。

下一编讲的是“复位、取指和最早可用的内存”，咱们从头一篇《上电、软件复位与看门狗复位：哪些状态需要重新查》就能接着读，问的是复位以后哪些状态要重新查一遍。
