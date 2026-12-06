---
title: "05 · 点火并亲眼核对那 8 个字节"
description: "用 CMake 配置并构建固件，在 QEMU 里跑出那一行问候，跑一遍自动自检，再用 objdump 和 nm 亲手核对向量表开头的 8 个字节。"
chapter: 1
order: 5
platform: qemu
difficulty: beginner
language: c17
tags:
  - cmake
  - qemu
  - objdump
---

# 点火并亲眼核对那 8 个字节

这一页是接着 [UART：给固件一张嘴](04-uart.md) 讲的。`uart_init` 和 `main` 咱们都已经写好，接下来咱们把它们构建出来、跑起来，然后咱们回头用命令核对向量表开头的那 8 个字节。
## 构建

构建这一步咱们交给 CMake。它读的是咱们放 `src` 和 `CMakeLists.txt` 的那个目录里的 `CMakeLists.txt`，下面笔者叫它仓库根目录。用哪套编译器、加什么样的选项、按哪份链接脚本链接，都是由它和配套的交叉工具链文件决定的。

### 工具链文件

咱们看 `CMakeLists.txt` 的开头：

```cmake
cmake_minimum_required(VERSION 3.20)

# 交叉工具链必须在 project() 之前定下来
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake
      CACHE FILEPATH "bootflint cross toolchain")
endif()

project(bootflint C ASM)

add_executable(bootflint.elf
  src/startup.S
  src/uart.c
  src/main.c
)
```

交叉工具链的意思是在一台电脑上给另一种芯片编译程序，这里指的就是 `arm-none-eabi-gcc` 这一套。第一页说的交叉编译器，就是这套工具链里打头的编译器。描述它的文件是 `cmake/arm-none-eabi.cmake`，这个 `if` 里的 `set` 做的是在 CMake 开始干活之前把 `CMAKE_TOOLCHAIN_FILE` 指到它身上。条件 `NOT DEFINED` 是给咱们留的余地，只有咱们自己没指定工具链文件的时候它才成立，咱们用 `-DCMAKE_TOOLCHAIN_FILE=` 指定了别的，这里就不改咱们的。

为什么非得在 `project()` 之前？因为 CMake 是在执行 `project()` 的时候才去认编译器的，它认的依据就是咱们指过去的工具链文件。咱们要是等 `project()` 这一行过了再去指，那就已经晚了。

工具链文件的全文不长，咱们贴在这里：

```cmake
# bootflint 交叉编译工具链:arm-none-eabi-gcc,目标 Cortex-M3。
# 不用 -D 指定,CMakeLists.txt 会在 project() 之前自动指到本文件。

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m3)

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_SIZE arm-none-eabi-size)

# 裸机目标没有能在这台电脑上运行的产物,
# 不让 CMake 在配置期试着编译并运行一段探测程序
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
```

咱们看它把 C 编译器、汇编器、`objcopy` 和 `size` 都指到了 `arm-none-eabi-` 这套工具上。它把 `CMAKE_SYSTEM_NAME` 也设成了 `Generic`，咱们这个目标不对应任何已知的操作系统，`Generic` 说的就是这件事。

CMake 默认把配置期的探测程序链接成可执行文件。工具链文件末尾的 `STATIC_LIBRARY`，是让 CMake 配置期的探测只编译、不运行。因为裸机目标在咱们写代码用的电脑上跑不起来，所以运行那一步去掉了。

### 编译选项

`CMakeLists.txt` 里跟在后面的三段，管的是编译和链接时用的选项，咱们看原文：

```cmake
target_include_directories(bootflint.elf PRIVATE include)

target_compile_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -std=c17 -O2 -g3
  -Wall -Wextra -ffreestanding
  -ffunction-sections -fdata-sections
)

target_link_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -nostdlib
  -T ${CMAKE_CURRENT_SOURCE_DIR}/src/linker.ld
  -Wl,--gc-sections
  -Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map
)
```

其中有几个选项是配套的，跟 [内存地图与复位那一刻](02-memory-map.md) 讲的 Thumb 位、跟 [链接脚本与启动代码](03-vectors-and-startup.md) 讲的链接脚本和启动代码都要对上，咱们得知道它们的用意。

`-mcpu=cortex-m3` 和 `-mthumb` 在编译和链接两处都出现了，咱们两处看到的值是一样的，它们定的是目标芯片和指令集。讲内存地图的页面说过，复位向量的最低位是 1，那个 1 就是那里叫的 Thumb 位，它的来源就是 `-mthumb`。`target_include_directories` 的作用是让 `#include "uart.h"` 能找到 `include/uart.h`。

剩下的几个选项咱们扫一眼就行。`-std=c17` 选的是 C 标准，优化的级别开到 `-O2`，`-g3` 管的是调试信息记多细，`-Wall -Wextra` 把常见的警告都打开。`-Wl,-Map,...` 交给链接器的任务是写一份映射表到 `build/bootflint.map`，哪个符号最后落在了哪个地址，那个文件里都查得到的。

下面这几组会改变固件里装了什么，咱们得知道它们各管什么：

- `-ffreestanding -nostdlib`：前一个告诉编译器，这里没有标准库，也没有操作系统垫在底下。后一个是说给链接器听的，C 运行时和标准库都不接进来。`main` 之前的事，咱们的启动代码自己干了，用不着别人代劳。
- `-ffunction-sections -fdata-sections` 配 `-Wl,--gc-sections`：前两个让编译器把每个函数、每个变量各放进一个自己的小段。`-Wl,` 后面的选项会原样交给链接器，`--gc-sections` 让链接器把没人引用的段扔掉，固件里就不带用不着的代码。讲链接脚本的页面里咱们给向量表包 `KEEP`，就是怕它也被裁掉。
- `-T src/linker.ld`：让链接器用咱们的链接脚本，不用工具链自带的那份。内存怎么分区、向量表是不是放在最前面，都是讲链接脚本的页面里的脚本说了算。

### 构建命令与输出

接下来两段管的是构建完以后的事，`run` 和 `check` 两段咱们后面再贴，现在看的是这两段：

```cmake
# 裸二进制:objcopy 从 ELF 抽出纯字节,烧写与签名用的就是它
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/bootflint.bin
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:bootflint.elf>
          ${CMAKE_BINARY_DIR}/bootflint.bin
  DEPENDS bootflint.elf
)
add_custom_target(binary ALL DEPENDS ${CMAKE_BINARY_DIR}/bootflint.bin)

# 体积报告跟着默认构建一起出
add_custom_command(TARGET binary POST_BUILD
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:bootflint.elf>
)
```

前一段让 `objcopy` 干的活是从 ELF 里抽出纯字节，写成的文件是 `build/bootflint.bin`，注释里说的裸二进制就是它。ELF 是带头的可执行文件格式，咱们链接出来的 `bootflint.elf` 就是，`bootflint.bin` 比它少了头信息，只剩要放进内存的内容。后一段干的是在构建结束时跑 `size`，给咱们把固件的大小打印出来。

咱们在仓库根目录下敲两条命令。前一条做的是配置，CMake 读的是 `CMakeLists.txt`，生成的构建文件放在 `build` 目录里。后一条才是真正的编译和链接。

```bash
cmake -B build
cmake --build build
```

咱们跑完以后，笔者这边终端里是这九行，中间还夹了一张小表：

```text
[ 20%] Building ASM object CMakeFiles/bootflint.elf.dir/src/startup.S.obj
[ 40%] Building C object CMakeFiles/bootflint.elf.dir/src/uart.c.obj
[ 60%] Building C object CMakeFiles/bootflint.elf.dir/src/main.c.obj
[ 80%] Linking C executable bootflint.elf
[ 80%] Built target bootflint.elf
[100%] Generating bootflint.bin
   text	   data	    bss	    dec	    hex	filename
     200	      0	      0	    200	     c8	/tmp/bootflint-proto/build/bootflint.elf
[100%] Built target binary
```

咱们从上往下看，前三行是三个源文件各自的编译，`startup.S` 用的是汇编器，另外两个用的是 C 编译器。接下来链接出的就是 `bootflint.elf`，也就是咱们的固件。然后 `objcopy` 抽出来的是 `bootflint.bin`，`size` 跟在后面打出的是体积报告。

体积报告里的几列，`text` 是代码和只读数据占的字节数，`data` 是带初值的全局变量，`bss` 是不带初值的全局变量，`dec` 是前三者的十进制和，`hex` 是同一个和的十六进制。[链接脚本与启动代码](03-vectors-and-startup.md) 那一页咱们用 `readelf -S` 看过，`.data` 和 `.bss` 是空的，所以这里 `data` 和 `bss` 两列也都是零。最右边的一列是文件路径，咱们机器上的路径跟笔者这里的不一样。
## 运行

`run` 是 `CMakeLists.txt` 里自定义的一个目标。CMake 里的目标，就是一条咱们能叫它执行的动作，`run` 替咱们敲了 QEMU 的命令行，QEMU 就是把这块板子模拟出来的程序：

```cmake
# 一条命令点火:cmake --build build --target run
add_custom_target(run
  COMMAND qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic
           -kernel $<TARGET_FILE:bootflint.elf>
  DEPENDS bootflint.elf
)
```

`-M mps2-an385` 选的是板子，`-cpu cortex-m3` 选的是内核，`-nographic` 关掉了图形输出，把串口接到咱们的终端上。`-kernel` 让 QEMU 按物理地址把 ELF 装进内存，所以咱们在 [内存地图与复位那一刻](02-memory-map.md) 看过的代码区，0 地址有了内容。

所以咱们要跑固件，要敲的命令只有一行，咱们照着敲：

```bash
cmake --build build --target run
```

笔者这边终端里出现的是：

```text
[100%] Built target bootflint.elf
bootflint v0 · hello from QEMU mps2-an385
```

第一行 `[100%] Built target bootflint.elf` 的意思是 `run` 目标依赖固件，CMake 在跑 QEMU 之前确认它已经构建过了。第二行就是全章一直等着的那一行。笔者看到它的时候还是会愣一下，它真的是从地址 0 那几个字节一路跑出来的。

咱们看到那一行以后，QEMU 是不会退出的，咱们不用等它。固件打完了那一行就一直停在那里，因为 `main` 末尾那个空循环是笔者有意留的，它自己是没有出口的，QEMU 也就没有理由退出了。咱们按 Ctrl+A 再按 X 就能退出，是因为 `-nographic` 默认启用了多路复用，出处是 [QEMU 文档里讲字符后端多路复用按键的那一页](https://www.qemu.org/docs/master/system/mux-chardev.html)。
## 自检

`run` 是给咱们用眼睛看的，`check` 是给机器判的。以后咱们改了代码，跑的就是 `check`，它告诉咱们的是固件还能不能启动、还能不能把那一行说出来。注释里的冒烟自检，意思是只查最基本的一件事通不通，就像电器插上了电，看的是它冒不冒烟。

`check` 目标做的事只有一件，就是把固件的路径交给 `scripts/qemu-smoke.sh`，咱们看原文：

```cmake
# 冒烟自检:cmake --build build --target check
# 固件停在死循环里不会自己退出,所以判定不看 QEMU 的退出码,只看串口里有没有那一行。
add_custom_target(check
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/scripts/qemu-smoke.sh $<TARGET_FILE:bootflint.elf>
  DEPENDS bootflint.elf
)
```

脚本的全文咱们也贴在这里：

```sh
#!/usr/bin/env sh
# QEMU 冒烟自检:起 mps2-an385,看串口里有没有出现固件的那一行问候。
#
# 用法: scripts/qemu-smoke.sh build/bootflint.elf
#
# 固件打完招呼就停在死循环里,QEMU 不会自己退出,所以这里用 timeout 到点收掉它。
# 判定只看输出里有没有那一行,不看 QEMU 的退出码。

set -eu

expected='bootflint v0 · hello from QEMU mps2-an385'
elf="${1:?用法: scripts/qemu-smoke.sh <bootflint.elf 的路径>}"

log="$(mktemp)"
trap 'rm -f "$log"' EXIT

timeout 10 qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic -kernel "$elf" \
    >"$log" 2>&1 </dev/null || true

# QEMU 的串口输出可能夹带终端控制字符,所以 grep 加 -a 按文本处理
if grep -a -q -F "$expected" "$log"; then
    printf 'PASS: %s\n' "$expected"
else
    printf 'FAIL: 没等到这一行: %s\nQEMU 的输出如下:\n' "$expected" >&2
    cat "$log" >&2
    exit 1
fi
```

咱们看它是怎么判的？`set -eu` 让脚本在任何一步出错、或者用到没定义的变量时立刻停下。`expected` 是它等的那一行，`elf` 是传进来的固件路径，没传的话它就直接报用法退出。

`timeout 10` 解决的是固件不会退出这件事。前面说过固件打完了那一行就一直停着，QEMU 也就跟着一直跑下去了，`timeout` 给 QEMU 的时间是 10 秒，到点了就把 QEMU 强行收掉。`timeout` 的退出码说明不了固件好不好，所以脚本把判定放在输出上。QEMU 的输出全都写进一个临时文件，然后 `grep` 去里面找的是 `expected` 那一行。找到了就打印 `PASS`。找不到的话就往标准错误里打印 `FAIL`，再把 QEMU 实际打印的内容也写到标准错误上给咱们看，所以咱们把输出重定向到文件的时候，咱们得去错误输出那边找 `FAIL`。

`|| true` 跟在 `timeout` 那一行的后面，咱们别把它当成多余的写法。（咱们等一下，QEMU 都收掉了，为什么后面还要接一句？因为 `timeout` 到点收掉 QEMU 的时候，它自己的退出码是 124，是非零的，脚本里用 `|| true` 让这一行出了错也不算脚本的错，所以脚本才不会停在这里，咱们才能走到判定那一步）

`grep` 加的 `-a`、`-F`、`-q` 咱们都认一下。`-a` 是把输出当成文本处理的，因为 QEMU 的串口输出里可能夹着终端控制字符。`-F` 把要找的那一行当成固定文字，而不当成正则表达式。`-q` 要的是找到或没找到的结果，匹配的行不打印。

咱们跑它的命令是：

```bash
cmake --build build --target check
```

笔者这边只多出三行：

```text
[100%] Built target bootflint.elf
PASS: bootflint v0 · hello from QEMU mps2-an385
[100%] Built target check
```

`PASS` 后面跟着的就是它在 QEMU 的输出里找到的那一行。哪天咱们看到的是 `FAIL`，后面会跟着 QEMU 实际打印的全部内容，固件卡在了哪一步，咱们就从那里查起。
## 亲眼核对那 8 个字节

到了这里，固件跑起来了，自检也过了。不过咱们到现在看到的都只是串口上的那一行，[内存地图与复位那一刻](02-memory-map.md) 说的向量表开头那 8 个字节，咱们还没有亲眼见过。向量表在 `.text` 段的最前面，这是 [链接脚本与启动代码](03-vectors-and-startup.md) 的链接脚本安排的，所以看 `.text` 的开头就是看向量表的开头。咱们用 `objdump` 把 `.text` 段开头的内容打印出来，只打最前面的 8 个字节：

```bash
arm-none-eabi-objdump -s -j .text --stop-address=8 build/bootflint.elf
```

打印出来的一共五行，咱们要的在最后一行：

```text

build/bootflint.elf:     file format elf32-littlearm

Contents of section .text:
  0000 00000120 09000000                    ... ....        
```

咱们给 `objdump` 加了三个选项。`-s` 让它按十六进制打印段的内容，只看 `.text` 这一段是 `-j .text` 的事，到地址 8 就停是 `--stop-address=8` 定的，咱们要的只是开头那 8 个字节。

> 不加 `--stop-address=8` 的话，`objdump` 打出来的就是整个 `.text` 段。咱们如果用 `head -4` 去截，只能看到开头的四行文件信息，看不到十六进制的那些内容。

输出里最左边的那一列是地址，`0000` 说的就是从地址 0 开始。中间的两列是字节本身，`00000120` 和 `09000000` 合起来一共给了咱们 8 个字节。右边那一串点是 `objdump` 把这些字节当成 ASCII 字符显示的结果，这 8 个字节里除了一个空格，其余都不是可打印的字符，所以 `objdump` 用点代替。

`file format elf32-littlearm` 那一行说的是这个 ELF 是小端的。小端的意思是，一个 32 位的字里，最低位的字节放在最低的地址上。所以咱们读的时候要把 4 个字节从右往左拼回去。`00000120` 对应的是 4 个字节 `00 00 01 20`，拼回来的就是 `0x20010000`。`09000000` 对应的是 4 个字节 `09 00 00 00`，拼回来的就是 `0x00000009`。

光有两个数是不够的，咱们再拿 `nm` 把符号表列出来，只留名字里带 reset 的：

```bash
arm-none-eabi-nm build/bootflint.elf | grep -i reset
```

```text
00000008 T Reset_Handler
```

`nm` 列出来的第一行，笔者看的是最左边那一列，它是地址。中间的字母表示符号在哪个段，`T` 表示的是代码段，最右边的一列是名字。符号的意思就是函数、变量在固件里的名字。

咱们把 `grep` 去掉再加上 `-n` 跑一次，符号就按地址从小到大排了，多出来的那几行才是咱们要对的表：

```bash
arm-none-eabi-nm -n build/bootflint.elf
```

```text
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
```

怎么对上呢？`objdump` 给咱们的是地址上写着的字节，`nm` 给咱们的是符号的地址。咱们拿 `objdump` 读出来的两个数，到 `nm` 的表里去查。第 0 字的值是 `0x20010000`，表里 `_estack` 的地址正是 `20010000`，它是讲链接脚本的页面里定下的栈指针初值，落在 RAM 区开头 64K 的末尾。第 1 字的值是 `0x00000009`，表里没有哪个符号的地址跟它一样，可咱们把最低位去掉，得到的是 `0x00000008`，表里 `Reset_Handler` 的地址正是这个。最低位那个 1 就是讲内存地图的页面说的 Thumb 位，它的作用是告诉内核 `Reset_Handler` 用的是 Thumb 指令集。

内存地图和链接脚本两页讲的那些地址，现在是咱们自己从固件里读出来的。
## 收工

咱们手里现在有一个能在 QEMU 里跑起来的最小固件：`src/linker.ld`、`src/startup.S`、`src/uart.c`、`src/main.c`，外加的就是 `CMakeLists.txt`、`cmake/arm-none-eabi.cmake` 这套构建和 `scripts/qemu-smoke.sh` 这个自检脚本。还有一条咱们亲手验证过的复位链：复位硬件从地址 0 取栈指针、从地址 4 取复位向量，启动代码把全局变量准备好了，`main` 经 UART 把那一行送了出来。复位链开头两个位置上的内容，咱们都用命令亲自看过了。

咱们从[复位之后，咱们手里有什么](01-why.md)那一页一路走到了这里，那一页答应过咱们的东西，现在咱们手里都有了。
