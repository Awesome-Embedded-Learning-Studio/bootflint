---
title: "CMake 怎么分层"
description: "把上一页手工敲的汇编、编译、链接三条命令交给 CMake：写好工具链、功能、内核、板子四层构建文件，弄清开关为什么装在 INTERFACE 目标上，最后用 cmake --build build 把上一页的固件重新构建出来。"
chapter: 1
order: 5
platform: qemu
difficulty: beginner
language: c++23
tags:
  - cmake
  - toolchain
  - build-system
---

# CMake 怎么分层

这一页是接着上一篇讲的，上一篇的题目是[第一个 C++ 函数与第一次链接](04-first-function.md)。上一页咱们用三条命令手工汇编、编译、链接，得到了一个入口函数还空着的 `bootflint.elf`，入口函数说的就是 `boot_strap_main`。这一页咱们一起把同样的事交给 CMake。要写进构建文件的是这几样，用的是哪套编译器，带的是哪些开关，按的是哪份链接脚本链接。写好了以后，一条命令就能把上一页的活儿重做一遍。你只要会 C 或 C++ 的基本语法、用过命令行就够了，CMake、汇编和链接脚本都不用你提前会。

## 配置和构建是两步

咱们从这一页起把构建交给 CMake。CMake 其实自己不汇编也不编译，它读咱们写的构建文件，生成一份给构建工具用的文件，汇编、编译、链接是构建工具照着生成的文件做的。所以在工程根目录下要敲的命令有两条，一条管的是配置，另一条管的才是构建。

配置的命令是 `cmake -B build`。`-B build` 告诉 CMake 把生成的文件放进 `build` 目录，这个目录咱们叫它构建目录。配置的时候 CMake 读根目录的 `CMakeLists.txt`，编译器也是在这一步认的，认完了再把构建文件写进构建目录。这一步不碰咱们的源文件。

构建的命令是 `cmake --build build`。`--build build` 的意思是进 `build` 目录，把上一步生成的构建文件交给构建工具去执行，执行的也就是咱们上一页手工做过的汇编、编译、链接。

手工走的三条命令，就是做出固件要做的全部动作。CMake 并没有替咱们加别的工序，它替咱们把每条命令里该带哪些开关记了下来。我在根构建文件里另外挂了两个收尾的动作，都是围着链好的固件转的，抽纯字节文件和报体积说的就是它们，它们是不碰固件本身的，讲到 `binary` 目标的时候我会说到。

## 工具链要赶在 CMake 认编译器以前定下来

上一页咱们直接敲的是 `arm-none-eabi-gcc` 和 `arm-none-eabi-g++`，用哪套编译器是敲命令的人自己定的。轮到 CMake 来做的时候，CMake 该用的编译器是哪一套，这是由一个文件告诉它的，这个文件叫的就是工具链文件。交叉工具链就是在一种电脑上编出给另一种芯片跑的程序的那一整套工具，咱们用的 `arm-none-eabi-gcc` 就是其中的一套。工具链文件我放在了 `cmake/` 下面。`cmake/` 下面是按目录分成四层的，`base` 里放的是挑工具链的那一句，`compiler_feature` 对应的是功能层，`arch` 对应的是内核层，`machine` 对应的是板子层。咱们看原文，头一个要看的是 `cmake/base/auto_select_toolchain.cmake`。

```cmake
# If we dont
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_SOURCE_DIR}/cmake/arm-none-eabi.cmake
        CACHE FILEPATH "bootflint cross toolchain")
endif()
```

`CMAKE_TOOLCHAIN_FILE` 是 CMake 认的一个变量，它的值是工具链文件的路径。CMake 看到这个变量有了值，就会去读路径指的那个文件，编译器也是按那个文件里写的去找的。`NOT DEFINED` 判断的是变量有没有被定义过，条件成立的场合就是咱们没有自己指定工具链文件，这时候 `if` 里面的 `set` 才把路径指到 `cmake/arm-none-eabi.cmake`。要是咱们在命令行里用 `-DCMAKE_TOOLCHAIN_FILE=` 指定了别的文件，这里就不改咱们的。

咱们接着往下，`${CMAKE_SOURCE_DIR}` 的值是工程根目录，也就是根 `CMakeLists.txt` 所在的目录。

头一行的注释只有半句，意思得从下面的 `if` 读：咱们没有自己指定工具链文件的时候，就用工程里自带的那个。

> `CACHE FILEPATH` 把这个值记进了构建目录的缓存，下次配置的时候它还在。引号里那串字是写给咱们看的说明。

真正描述工具链的是另一个文件 `cmake/arm-none-eabi.cmake`，它的全文我整个贴在这里：

```cmake
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m3)

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_CXX_COMPILER arm-none-eabi-g++)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_SIZE arm-none-eabi-size)

# baremetal cannot runs dynamic, so set as STATIC_LIBRARY
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
```

咱们一行一行看这几个 `set`，每一行都是向 CMake 报的一件事。`CMAKE_SYSTEM_NAME` 说的是程序要跑在什么系统上，`Generic` 的意思是哪个已知的操作系统都对不上，咱们这个程序跑在裸机上，上面其实一个都没有。`CMAKE_SYSTEM_PROCESSOR` 报的是处理器叫什么名字。

中间那几行把五种工具都指到了 `arm-none-eabi-` 这一套上，咱们一样一样认过去。C 和 C++ 用的是两个不同的编译器，汇编用的也是 `arm-none-eabi-gcc`，汇编器是它带过来的。`objcopy` 你是头一回见，它是交叉工具链里管转换文件格式的工具，咱们用它从链接好的固件里抽出纯字节。`size` 是上一页用过的，报体积的那个，它们俩都是根构建文件后面要用的，所以一起写在这里。

末尾那一句是关于 `CMAKE_TRY_COMPILE_TARGET_TYPE` 的，我得多说几句。CMake 配置的时候会拿编译器编一小段探测程序，确认这套编译器真的能用，按默认的设置，探测程序是要被链接成可执行文件的。咱们这个工程的程序是给另一块芯片跑的，它的底下没有操作系统，C 运行时也是没有的，C 运行时就是平时在 `main` 以前替咱们准备全局变量和栈的那一小段代码。注释说的就是这件事。设成 `STATIC_LIBRARY` 的意思是探测只编到一个静态库为止，静态库说的是把编好的 `.o` 文件打成的包，打包的时候不用链接，链接可执行文件那一步也就不做了。

两个文件跟 `project()` 都有个前后的讲究。`project()` 是根构建文件里的一句，它声明工程的名字、打开工程要用的语言，CMake 就是在执行它的时候才去认编译器的，它认的依据就是 `CMAKE_TOOLCHAIN_FILE` 指过去的那个文件。所以根构建文件里包含 `auto_select_toolchain.cmake` 的那一句，必须写在 `project()` 的前面，你要是等 `project()` 过了再去指，那就晚了。`CMAKE_TRY_COMPILE_TARGET_TYPE` 那一句也是同样的道理，探测是在 `project()` 里面做的，那一句也就得赶在探测的前面。

## 开关装在变量里会怎样

上一页手工编译 `main.cpp` 的时候，命令行上跟了 `-mcpu`、`-mthumb`、`-ffreestanding`、`-std` 这样几个开关。这些开关现在是交给构建文件来带的。CMake 里有两类常见的放法，有一类的做法是把开关装进一个变量，用到的时候展开它，而另一类放法是把开关装在 INTERFACE 目标上。我在这个工程里用的是后一类，INTERFACE 目标是个不编译任何源文件的目标，它做的只有一件事，装的只是一组开关，挂上它的目标就会带上这些开关。

两类放法我都试过把名字写错一个字母，看 CMake 各是什么反应。

装在变量里的那一次，我做实验用的根构建文件把编译用的开关装进了一个变量 `BOOTFLINT_COMPILE_OPTIONS`，链接用的开关装进了另一个变量，展开两个变量的地方是第 11 行和第 12 行。`grep` 是按内容在文件里找行的工具，我用它从里面摘出了带着变量名的四行：

```bash
grep -n OPTION CMakeLists.txt
```

```text
5:set(BOOTFLINT_COMPILE_OPTIONS -mcpu=cortex-m3 -mthumb -O2 -g3 -ffreestanding
8:set(BOOTFLINT_LINK_OPTIONS -mcpu=cortex-m3 -mthumb -nostdlib -Wl,--gc-sections)
11:target_compile_options(bootflint.elf PRIVATE ${BOOTFLINT_COMPILE_OPTIONZ})
12:target_link_options(bootflint.elf PRIVATE ${BOOTFLINT_LINK_OPTIONS}
```

`grep` 只打出带着 `OPTION` 这个词的行，所以第 5 行和第 12 行都是半截，括号里的内容换到了下一行。要紧的是第 11 行，展开的时候变量名拼错了一个字母，拼成了 `BOOTFLINT_COMPILE_OPTIONZ`。配置照常通过了，输出跟正常配置的一模一样，只有路径是不一样的，我截了最后三行。输出里的 `<工程根目录>` 是我留的占位，你看到的是自己电脑上工程根目录的完整路径：

```bash
cmake -B build
```

```text
-- Configuring done (0.3s)
-- Generating done (0.0s)
-- Build files have been written to: <工程根目录>/build
```

一个字的提醒都没有。变量没定义过的时候 CMake 不报错，直接当成了空字符串，所以 `target_compile_options` 里展开出来什么都没有，编译 `main.cpp` 的命令行里也就一个开关都不剩。咱们往下构建，编译那一步也过了，到链接的时候才停下：

```bash
cmake --build build
```

```text
[ 33%] Building ASM object CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
[ 66%] Building CXX object CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj
[100%] Linking CXX executable bootflint.elf
/usr/arm-none-eabi/bin/ld: CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj(boot_strap_main): Unknown destination type (ARM/Thumb) in CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj: in function `BootStrap':
(.text+0x24): dangerous relocation: unsupported relocation
collect2: error: ld returned 1 exit status
make[2]: *** [CMakeFiles/bootflint.elf.dir/build.make:115: bootflint.elf] Error 1
make[1]: *** [CMakeFiles/Makefile2:87: CMakeFiles/bootflint.elf.dir/all] Error 2
make: *** [Makefile:91: all] Error 2
```

头三行说的是两个源文件的编译和一次链接的尝试，后面的就全是报错了。链接器报的是重定位，重定位说的是链接器把各个 `.o` 文件拼起来以后，给指令里引用的地址填上最终的数值，报错里是找不到变量名的。最后三行是构建工具在说链接失败了。原因和报错之间隔着的是三步，变量名拼错了，变量是空的，开关跟着全丢了。输出里的路径是跟着机器变的，`/usr/arm-none-eabi/bin/ld` 是我电脑上链接器的位置，你看到的可能是别的目录。

开关全丢了这件事是有据可查的。实验用的构建文件里也打开了 `CMAKE_EXPORT_COMPILE_COMMANDS`，构建目录里也就多了一份叫 `compile_commands.json` 的文件，它记着每个源文件实际用的命令行。我用 `grep` 把编译 `main.cpp` 的命令摘了出来：

```bash
grep -o '"command": "[^"]*main.cpp[^"]*"' build/compile_commands.json
```

```text
"command": "/usr/sbin/arm-none-eabi-g++  -I<工程根目录>/include  -o CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj -c <工程根目录>/src/arch/arm-cortex-m3/main.cpp"
```

你看编译器后面跟着的只有 `-I`、`-o` 和 `-c`，`-mcpu`、`-mthumb`、`-std` 这些开关都不在里面了，这就是变量空了以后的样子。

## 开关装在 INTERFACE 目标上会怎样

另一类放法是把开关装在 INTERFACE 目标上的，挂它的是 `bootflint.elf`，这一回我也把名字写错一个字母，CMake 的反应完全不一样。我在根构建文件的 `target_link_libraries` 里多写了一个不存在的目标，名字写成了 `bootflint::warningz`，正确的那个叫 `bootflint::warnings`，两个名字只差了最后一个字母。`target_link_libraries` 是根构建文件里的一句，它列的是 `bootflint.elf` 要挂上哪些目标，根构建文件的原文我放在后面贴。

用 `grep` 能看到我多写的那一行在第 35 行，它在 `target_link_libraries` 的括号里：

```bash
grep -n warningz CMakeLists.txt
```

```text
35:    bootflint::warningz
```

```bash
cmake -B build
```

```text
-- Configuring done (0.3s)
CMake Error at CMakeLists.txt:32 (target_link_libraries):
  Target "bootflint.elf" links to:

    bootflint::warningz

  but the target was not found.  Possible reasons include:

    * There is a typo in the target name.
    * A find_package call is missing for an IMPORTED target.
    * An ALIAS target is missing.



-- Generating done (0.0s)
CMake Generate step failed.  Build files cannot be regenerated correctly.
```

配置当场就停了，最后两行说的是生成构建文件的那一步也跟着失败了。报错指着的是第 32 行，也就是 `target_link_libraries` 开头的地方，写错的名字在第 35 行，两处是对得上的。原因也列了出来，头一条说的就是目标名里可能有拼写错误，正是我干的事。

> 你想亲手看一遍的话，等根构建文件写好了以后，在 `target_link_libraries` 那一串目标的末尾加上 `bootflint::warningz`，然后你再配置一次。

我把两个实验摆在一起，差别在什么时候停、停的时候说了什么。开关装在变量里的时候，名字拼错了要到链接才停，停的时候报的是一句跟原因对不上的错。开关装在 INTERFACE 目标上的时候，名字拼错了在配置就停，报错直接指着出错的那一行。所以功能、内核、板子三层的开关都装在 INTERFACE 目标上，根构建文件里也就没再出现装开关的变量。

## INTERFACE 目标是什么

前面我说过一句，INTERFACE 目标是一类不编译源文件的目标，只装着挂上它的目标要带的开关。功能层里的文件全是照着它的样子写的，咱们拿最小的 `cmake/compiler_feature/concrete/warnings.cmake` 看清楚：

```cmake
# Warnings: turn on -Wall and -Wextra
add_library(bootflint_warnings INTERFACE)
add_library(bootflint::warnings ALIAS bootflint_warnings)

target_compile_options(bootflint_warnings INTERFACE -Wall -Wextra)
```

CMake 里的 `add_library` 平时是用来建库的，这里我建的是一个没有源文件的库。它后面那个 `INTERFACE` 说的是这个库的性质，它自己其实什么都不编译，装的只有一组开关。文件开头那行注释说的是打开警告，`-Wall` 和 `-Wextra` 就是让编译器把常见的警告、再多一些的警告都报出来的开关。`target_compile_options` 那一行把它们挂了上去，目标名后面又跟着的是 `INTERFACE`，意思是这些开关留给挂上它的目标，它自己是用不上的。

第二行的 `ALIAS` 你可能是头一回见，它给这个目标另起了一个名字，CMake 管它叫的是别名，`bootflint::warnings` 和 `bootflint_warnings` 指的是同一个目标。根构建文件里写的、报错里出现的，都是带 `::` 的那个名字。

接下来我想让你看 `cmake/compiler_feature/concrete/section_gc.cmake`，它是一个两半必须在一起的例子：

```cmake
# Section-level dead code elimination. The two halves only work together:
# the compiler puts every function and every variable into its own small section,
# and the linker drops the sections nobody references.
add_library(bootflint_section_gc INTERFACE)
add_library(bootflint::section_gc ALIAS bootflint_section_gc)

target_compile_options(bootflint_section_gc INTERFACE -ffunction-sections -fdata-sections)
target_link_options(bootflint_section_gc INTERFACE -Wl,--gc-sections)
```

文件开头的注释说的是按段清理没人用的代码，照我看，两半是凑在一起才起作用的。前一半是编译这一侧的，`-ffunction-sections` 和 `-fdata-sections` 让编译器把每个函数、每个变量各放进一个自己的小段。后一半是链接这一侧的，`-Wl,--gc-sections` 里的 `-Wl,` 表示后面的东西原样交给链接器，`--gc-sections` 让链接器把没人引用的那些段扔掉。

为什么非得在一起？咱们只开后一半的时候，裁的单位还是编译器默认的那些段，一个 `.o` 文件里的函数通常挤在同一段里，用上的和没用上的分不开，链接器也就没什么可裁的了。只开前一半的时候，段是切细了，可是裁的那一步没有人做。两半装在同一个 INTERFACE 目标上的时候，挂上它的目标会把两半一起带上。

[链接脚本与启动代码](03-vectors-and-startup.md)里咱们给向量表包的 `KEEP`，防的就是这个裁剪。

同在 `cmake/compiler_feature/concrete/` 下面的其余功能文件，我也是照同一个 INTERFACE 目标的套路写的，各管的是一件事。它们的全文在工程快照 `example/journey/checkpoint1_start_our_journey/cmake/compiler_feature/concrete/` 里，你照着拿过来就行。其中有的是按语言分开给开关的，用的是生成器表达式，`$<$<COMPILE_LANGUAGE:C>:-std=c17>` 就是它的样子，外层的尖括号里写的是条件，开关是只发给 C 语言的，下面讲到 `bootflint.bin` 的时候，我还会用到生成器表达式。`optimization.cmake` 管的是优化级别和调试信息，优化开到了 `-O2`，调试信息记到最细的 `-g3`。`language_standard.cmake` 管的是语言标准，C 用的标准是 `-std=c17`，C++ 用的标准是 `-std=c++23`，汇编那一步是不吃 `-std` 的，所以没有它的份。

`freestanding.cmake` 我放在最后说。它用的开关是 `-ffreestanding`，向编译器说明的是这里没有标准库和操作系统。C++ 另外加的是三个开关。`-fno-exceptions` 是关掉异常的，代码里也就用不了 `throw` 和 `catch`。`-fno-rtti` 是关掉运行时类型信息的，就是 `dynamic_cast` 和 `typeid` 靠的那套。`-fno-unwind-tables` 是不生成栈展开用的表，栈展开说的是异常往外抛的时候一层一层退出函数。注释说的是，它们是裸机上跑 C++ 的常见配置。链接的时候带上的是 `-nostdlib`，它告诉链接器的是不要接标准库，也不要接工具链自带的启动代码，启动的活儿咱们自己的启动代码已经干了。

## 内核层和板子层

功能层装着的开关，换板子的时候不用动，换内核的时候也不用动。剩下的东西是跟硬件有关的，我把它们分成内核层和板子层，`cmake/arch/` 里放的是内核层，`cmake/machine/` 里放的是板子层，分的办法是问一句话：换一块同样是 Cortex-M3 的板子，这个东西需要改吗？要改的归板子层。不用改的再问一句，换成别的内核需要改吗？要改的归内核层，两问都不用改的归功能层。工程的分法在[复位之后，你手里有什么](01-why.md)那一页说过，这里说的是它在构建文件上的样子。

内核层的文件是 `cmake/arch/arm-cortex-m3.cmake`，我贴原文：

```cmake
# Core layer: the things that only change when the CPU core changes.
# Included by the machine files under cmake/machine/, never directly by the root CMakeLists.txt

set(BOOTFLINT_ARCH_CPU cortex-m3)

add_library(bootflint_arch_arm_cortex_m3 INTERFACE)
add_library(bootflint::arch::arm-cortex-m3 ALIAS bootflint_arch_arm_cortex_m3)

# Select the CPU. Compiling and linking must agree on the same core.
target_compile_options(bootflint_arch_arm_cortex_m3 INTERFACE -mcpu=${BOOTFLINT_ARCH_CPU} -mthumb)
target_link_options(bootflint_arch_arm_cortex_m3 INTERFACE -mcpu=${BOOTFLINT_ARCH_CPU} -mthumb)

# The startup code that belongs to this layer. The root CMakeLists.txt takes it from here.
set(BOOTFLINT_ARCH_STARTUP ${PROJECT_SOURCE_DIR}/src/arch/arm-cortex-m3/bootstrap.s)
```

头一行注释说的是这一层装的东西，只有换了处理器内核才要改的那些，你看它跟我的判断法是一个意思。它也做成了 INTERFACE 目标，挂上去的开关是 `-mcpu` 和 `-mthumb`，编译的时候挂一遍，链接的时候也挂一遍。两遍都是要的，是因为编译器按 `-mcpu` 生成对应内核的指令，链接器那一边的设置也得是同一个内核，注释里说的就是这个。`-mthumb` 管的是让编译器和链接器都按 Thumb 指令集生成和链接代码，[内存地图与复位那一刻](02-memory-map.md)里讲的 Thumb 位说的就是这个指令集。启动代码咱们是在链接脚本与启动代码那一页里写的，里面有一句管这个位的 `.thumb_func`，它负责的是把 `Reset_Handler` 标成 Thumb 函数。复位向量里最低位的那个 1 就是它放进去的，`-mthumb` 管不到向量表里的这个位。

`-mcpu` 的值我没有直接写 `cortex-m3`，写的是 `${BOOTFLINT_ARCH_CPU}`。这个变量的值只有文件开头 `set` 的那一句，写的是 `cortex-m3`。编译的 `-mcpu`、链接的 `-mcpu`，还有板子层要给 QEMU 的 `-cpu`，三处用的都是它。`cortex-m3` 当开关的值，出现的也只有这一句，所以我要改 CPU 的名字，改的就是这一句赋值，三处也就跟着一起变了。

末尾一句是向外面报启动代码的路径。启动代码 `bootstrap.s` 是属于内核层的，因为换的是同为 Cortex-M3 的另一块板子，启动代码是用不着改的，这一点我是按上面的判断法定下来的。根构建文件要用它的时候不自己写路径，路径是从这个变量取的。里面的 `${PROJECT_SOURCE_DIR}` 是工程根目录，它在别的文件里也是这个值。

板子层的文件是 `cmake/machine/mps2-an385.cmake`，原文我贴在下面。目录的名字用的是 `machine`，是因为 QEMU 自己管板子叫的是 machine，它选板子的参数就是 `-M`：

```cmake
# Machine layer: the things that only change when the machine changes.
# QEMU calls this machine mps2-an385 and its core is a Cortex-M3, so pull in the core layer first.
include(${CMAKE_CURRENT_LIST_DIR}/../arch/arm-cortex-m3.cmake)

add_library(bootflint_machine_mps2_an385 INTERFACE)
add_library(bootflint::machine::mps2-an385 ALIAS bootflint_machine_mps2_an385)

# Targets linked to this machine inherit the core options through this dependency
target_link_libraries(bootflint_machine_mps2_an385 INTERFACE bootflint::arch::arm-cortex-m3)
target_link_options(bootflint_machine_mps2_an385 INTERFACE
    -T ${PROJECT_SOURCE_DIR}/src/machine/mps2-an385/linker.ld)

# Arguments needed to run this machine under QEMU
set(BOOTFLINT_QEMU_MACHINE_ARGS -M mps2-an385 -cpu ${BOOTFLINT_ARCH_CPU})
```

头三行做的是包含内核层，咱们留意一下 `include` 的路径，它是从 `${CMAKE_CURRENT_LIST_DIR}` 出发的，这个变量是正在被读的这个文件所在的目录，在这里的值就是 `cmake/machine`，从那里往上走一级就到了 `arch` 目录，就找到了内核层的文件。板子层知道自己用的是哪个内核，所以由它去包含内核层，根构建文件包含的就只有板子层，也就用不着再单独去包含内核层了。

板子层自己也做成了一个 INTERFACE 目标，名字里是带两层 `::` 的。`target_link_libraries` 那一行让它依赖内核层的目标，注释的意思是，`bootflint.elf` 链接了板子层的目标以后，内核层的开关也就顺着这个依赖到了它身上。所以 `bootflint.elf` 只挂板子层的目标，`-mcpu` 和 `-mthumb` 就都到了，咱们在根构建文件里也就用不着单独去挂内核层。

板子层的开关，我只放了 `-T` 和链接脚本的路径。链接脚本我是归在板子层的，是因为换的是板子，内存布局也就跟着变了。链接了板子层目标的 `bootflint.elf`，链接的时候用的就是咱们前面写的 `linker.ld`。

末尾一句是给 QEMU 的参数，`-M mps2-an385` 选的是板子，`-cpu` 的值从内核层的变量取。根构建文件里 `run` 目标用的就是它，咱们讲到那里再说 `run`。

## 功能层的总入口

功能层的文件我都放在了 `cmake/compiler_feature/concrete/` 下面，根构建文件要用的也就是它们。要是根构建文件把每个文件的名字都写了一遍，功能文件一旦多了，根构建文件里那一串名字也就长了，挪动一个文件的时候也得回来改。所以我加了一个总入口 `cmake/compiler_feature/compiler_feature.cmake`，根构建文件包含的就只有它，它再去包含功能层的文件。全文的每一行都是一句 `include`：

```cmake
include(${CMAKE_CURRENT_LIST_DIR}/concrete/warnings.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/concrete/optimization.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/concrete/section_gc.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/concrete/language_standard.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/concrete/freestanding.cmake)
```

每行的路径用的都是 `${CMAKE_CURRENT_LIST_DIR}`，读到这里的时候，它的值是 `cmake/compiler_feature`。这个变量是我写错的地方。

### 我写错的地方

CMake 里另有一个长得很像的变量 `CMAKE_CURRENT_SOURCE_DIR`，它跟 `CMAKE_CURRENT_LIST_DIR` 之间只差了中间一个词。我当时把总入口里的 `CMAKE_CURRENT_LIST_DIR` 全写成了 `CMAKE_CURRENT_SOURCE_DIR`，配置一下就报了五个错。下面是我做实验用的那版总入口，我用 `cat -n` 把它连行号一起打出来，开头两行打印是我为了看清两个变量各是什么值加上的：

```bash
cat -n cmake/compiler_feature/compiler_feature.cmake
```

```text
     1	message(STATUS "CMAKE_CURRENT_SOURCE_DIR = ${CMAKE_CURRENT_SOURCE_DIR}")
     2	message(STATUS "CMAKE_CURRENT_LIST_DIR   = ${CMAKE_CURRENT_LIST_DIR}")
     3	include(${CMAKE_CURRENT_SOURCE_DIR}/concrete/warnings.cmake)
     4	include(${CMAKE_CURRENT_SOURCE_DIR}/concrete/optimization.cmake)
     5	include(${CMAKE_CURRENT_SOURCE_DIR}/concrete/section_gc.cmake)
     6	include(${CMAKE_CURRENT_SOURCE_DIR}/concrete/language_standard.cmake)
     7	include(${CMAKE_CURRENT_SOURCE_DIR}/concrete/freestanding.cmake)
```

然后是配置的输出，前面认编译器的那些行我省掉了，从两行打印开始截的：

```bash
cmake -B build
```

```text
-- CMAKE_CURRENT_SOURCE_DIR = <工程根目录>
-- CMAKE_CURRENT_LIST_DIR   = <工程根目录>/cmake/compiler_feature
CMake Error at cmake/compiler_feature/compiler_feature.cmake:3 (include):
  include could not find requested file:

    <工程根目录>/concrete/warnings.cmake
Call Stack (most recent call first):
  CMakeLists.txt:16 (include)
```

输出里的 `<工程根目录>` 还是前面说过的占位，你看到的是自己工程根目录的完整路径。`Call Stack` 那两行说的是这个文件是从哪儿被包含进来的，根构建文件的第 16 行。剩下四个错的样子一样，不同的只是文件名和行号，配置最后是停在 `-- Configuring incomplete, errors occurred!` 那一句上的。

`CMAKE_CURRENT_SOURCE_DIR` 是当前正在处理的 `CMakeLists.txt` 所在的目录，而根构建文件住在工程根目录，所以它在哪里都是工程根目录，我看到的那一行打印也是这个值。`CMAKE_CURRENT_LIST_DIR` 是当前正在读的这个文件所在的目录，读到总入口的时候，它的值就是 `cmake/compiler_feature`。我把变量名写成了前面那个，结果 `include` 跑到工程根目录下面去找 `concrete/warnings.cmake`，那里当然没有这个文件，真正的位置是 `cmake/compiler_feature/concrete/warnings.cmake`。

报错里的行号是 3 到 7，比正确的文件里各行的行号多 2，因为多了开头那两行打印。板子层里包含内核层用的也是 `CMAKE_CURRENT_LIST_DIR`，那一句要是写错了，出错的道理也就跟我这里一样。

## 根构建文件

下面的构建文件咱们都写好了，剩下的就是最外面的根 `CMakeLists.txt`。它直接包含的是 `base`、`compiler_feature`、`machine` 三层的文件，`arch` 是没有直接包含的，是由 `machine` 带进来的，这一点前面讲板子层的时候说过。咱们分几段看，每段贴的都是原文，段与段之间的空行我省掉了。

### 开头几行

```cmake
cmake_minimum_required(VERSION 3.20)

# Features for dev
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The cross toolchain must be decided before project()
include(cmake/base/auto_select_toolchain.cmake)

# CXX is here for main.cpp. A target with C++ sources is linked by the g++ driver
project(bootflint
    VERSION 0.1.0
    LANGUAGES C CXX ASM)
```

头一行是 CMake 的固定写法，跟这一页讲的东西无关，我不展开。打开了 `CMAKE_EXPORT_COMPILE_COMMANDS` 以后，构建目录里就多出了前面用过的 `compile_commands.json`。它是给编辑器看的。编辑器怎么用它，[让编辑器认识交叉工具链](08-clangd.md)那一页是讲它的。

第三段的 `include` 就是前面的工具链那一步，你回头对照一下，它写在 `project()` 的前面。

再往下 `project()` 开的是工程，咱们把名字 `bootflint` 和版本 `0.1.0` 写在它的括号里，`LANGUAGES C CXX ASM` 打开的是三种语言。`CXX` 是给 `main.cpp` 的，注释的意思是，哪个目标里有 C++ 的源文件，链接这一步也就是 `g++` 做的，所以工具链文件里 C++ 编译器那一行也指到了交叉工具链。

### 选板子

```cmake
# Compiler features that depend on neither the core nor the machine, one INTERFACE target per file.
# An INTERFACE target compiles nothing. It only carries the options that targets linking to it must use.
include(cmake/compiler_feature/compiler_feature.cmake)

# Pick the machine, mps2-an385 by default. Switch with -DBOOTFLINT_MACHINE=<machine>.
# A machine file brings its own core, so cmake/arch/ is never included directly here.
set(BOOTFLINT_MACHINE mps2-an385 CACHE STRING "bootflint runs on which machine")
include(cmake/machine/${BOOTFLINT_MACHINE}.cmake)
```

头一段包含的是功能层的总入口，两行注释说的就是咱们前面讲过的东西：这些开关是跟内核、板子都无关的，一个文件里装的是一个 INTERFACE 目标。

第二段做的是选板子，靠的是 `BOOTFLINT_MACHINE`，它是选板子用的变量，默认的值是 `mps2-an385`，写成 `CACHE` 是为了能在配置的命令行上用 `-D` 改它，这一点你等一下看我的实验就明白了。下一行按这个名字去 `cmake/machine/` 里找同名的文件包含进来。注释的第二行说的是板子层包含内核层那件事，所以这里没有单独包含 `cmake/arch/`。

板子名要是写错了，配置期也就过不去了。我把板子名填成一个不存在的 `blue-pill`：

```bash
cmake -B build -DBOOTFLINT_MACHINE=blue-pill
```

```text
-- Detecting CXX compile features - done
CMake Error at CMakeLists.txt:21 (include):
  include could not find requested file:

    cmake/machine/blue-pill.cmake
```

找不到的文件名是直接写在报错里的，文件和行号也都带上了。咱们把两个报错放在一起看，它跟 INTERFACE 目标那个实验的道理是同一个，名字对不上的东西，配置期就露了出来，不用等到构建的时候。

### 源文件和要挂的目标

```cmake
# Source list. The startup code belongs to the core, and cmake/arch/ reports where it is
add_executable(bootflint.elf
    ${BOOTFLINT_ARCH_STARTUP}
    src/arch/arm-cortex-m3/main.cpp
)

target_include_directories(bootflint.elf PRIVATE include)

# This target links the machine and the features it uses
target_link_libraries(bootflint.elf PRIVATE
    bootflint::machine::${BOOTFLINT_MACHINE}
    bootflint::warnings
    bootflint::optimization
    bootflint::section_gc
    bootflint::language_standard
    bootflint::freestanding
)
```

`add_executable` 建的是咱们真正要的那个目标 `bootflint.elf`，它的源文件有两个。启动代码的路径我没有写死，从内核层报出来的 `BOOTFLINT_ARCH_STARTUP` 取。`main.cpp` 的路径是直接写的，它是住在内核目录下面的。

再往下一句的 `target_include_directories` 管的是去哪儿找头文件，有了它，`#include "bootflint/base/macro/help.h"` 才找得到 `include/` 下面的头文件，上一页咱们手工编译的时候，这件事是 `-Iinclude` 替咱们做的。目标名后面那个 `PRIVATE` 的意思是这一行给的东西只给 `bootflint.elf` 自己用。

最后一句 `target_link_libraries` 列的是 `bootflint.elf` 要挂上的目标，就是前面写错名字的那个实验里，报错指着的那一句。头一个挂的是板子目标，名字是用 `BOOTFLINT_MACHINE` 拼出来的，它把内核层的开关也带了过来。剩下的是功能层的 INTERFACE 目标，挂上了它们以后，编译和链接的开关就全到了 `bootflint.elf` 身上，所以通用的开关咱们就不用写在根构建文件里了，只有下一节要讲的 `-Wl,-Map` 是例外。

### 映射文件

```cmake
# The map file records the result of this very link, so it stays here
target_link_options(bootflint.elf PRIVATE -Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map)
```

这一句是直接写在目标上的链接开关，是我没有放进功能层的，我的理由跟注释是一样的：`-Wl,` 后面的 `-Map` 和路径是交给链接器的，意思是写出来的映射文件放在 `build/bootflint.map`，路径里的 `${CMAKE_BINARY_DIR}` 指的就是构建目录。映射文件记的是这一次链接的结果，哪个符号最后落在哪个地址，它描述的是 `bootflint.elf` 自己的那一次链接，所以注释说它留在根构建文件里，功能层里放的是跟目标无关的东西。映射文件怎么读，[亲眼核对那 8 个字节](07-verify.md)那一页是讲它的。

### 纯字节文件和体积报告

```cmake
# Raw binary: objcopy pulls the bare bytes out of the ELF. Flashing and signing use this one.
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/bootflint.bin
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:bootflint.elf>
    ${CMAKE_BINARY_DIR}/bootflint.bin
    DEPENDS bootflint.elf
)
add_custom_target(binary ALL DEPENDS ${CMAKE_BINARY_DIR}/bootflint.bin)

# The size report rides along with the default build
add_custom_command(TARGET binary POST_BUILD
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:bootflint.elf>
)
```

`add_custom_command` 的 `OUTPUT` 说的是要产出 `build/bootflint.bin`，`COMMAND` 就是跑的命令，我用的是 `objcopy`，它从 `bootflint.elf` 里抽出的是纯字节。`${CMAKE_OBJCOPY}` 是工具链文件里指好的 `arm-none-eabi-objcopy`。`-O binary` 说的是产出的格式，只要装进内存的那些字节。这里又用到了生成器表达式，`$<TARGET_FILE:bootflint.elf>` 展开出来的是 `bootflint.elf` 那个文件的路径。`DEPENDS bootflint.elf` 说的是干这件事以前 `bootflint.elf` 得已经构建好了。

`bootflint.bin` 跟 `bootflint.elf` 的差别在头信息上。ELF 是带头的文件格式，头里写着哪一段该装到哪个地址，`bootflint.elf` 就是这样的文件。`bootflint.bin` 把头去掉了，只剩要放进内存的内容。注释里说的烧写和签名，这一章咱们都用不上，跑 QEMU 用的也一直是 `bootflint.elf`。

`add_custom_target(binary ALL ...)` 建的是 `binary` 这个目标，`ALL` 在这里的用处是，咱们敲构建命令不带目标名的时候，默认的构建也会带上它。它自己是没有任何命令要跑的，它做的只是依赖 `bootflint.bin`，所以每次默认构建都会把前面的 `objcopy` 跑一遍。开头说的收尾动作，头一个说的就是它。

到了后一段，我把 `size` 挂在了 `binary` 构建完以后，`POST_BUILD` 说的就是构建以后。`size` 把 `bootflint.elf` 的体积打成一张小表，咱们在构建输出里看到的 `text`、`data`、`bss` 那几行就是它打的。

### `run` 目标

```cmake
# The machine arguments come from cmake/machine/
add_custom_target(run
    COMMAND qemu-system-arm ${BOOTFLINT_QEMU_MACHINE_ARGS} -nographic
    -kernel $<TARGET_FILE:bootflint.elf>
    DEPENDS bootflint.elf
)
```

`run` 替咱们敲了 QEMU 的命令行。`${BOOTFLINT_QEMU_MACHINE_ARGS}` 是板子层报出来的参数，展开的值是 `-M mps2-an385 -cpu cortex-m3`，一个选的是板子，另一个选的是内核。`-nographic` 关掉的是图形输出，把串口接到咱们的终端上。`-kernel` 让 QEMU 把 `bootflint.elf` 按里面的地址装进内存再开跑。`DEPENDS bootflint.elf` 保证的是跑以前固件已经构建过。

入口函数还空着的时候我跑过一回 `run`：

```bash
cmake --build build --target run
```

```text
[100%] Built target bootflint.elf
make[2]: *** [CMakeFiles/Makefile2:155: CMakeFiles/run.dir/all] Terminated
make[1]: *** [CMakeFiles/Makefile2:162: CMakeFiles/run.dir/rule] Terminated
make: *** [Makefile:150: run] Terminated
```

头一行说的是跑以前固件已经构建好了。然后 QEMU 起来了，串口里其实一个字都没有，因为入口函数还是空的。它也是不会自己退出的，我等了一会儿，到点把它收掉了，后面三行 `Terminated` 是我收掉 QEMU 的时候构建工具报出来的。

## 配置并构建

构建文件都写好了，咱们在工程根目录下敲配置的命令：

```bash
cmake -B build
```

```text
-- The C compiler identification is GNU 16.2.0
-- The CXX compiler identification is GNU 16.2.0
-- The ASM compiler identification is GNU
-- Found assembler: /usr/sbin/arm-none-eabi-gcc
-- Detecting C compiler ABI info
-- Detecting C compiler ABI info - done
-- Check for working C compiler: /usr/sbin/arm-none-eabi-gcc - skipped
-- Detecting C compile features
-- Detecting C compile features - done
-- Configuring done (0.3s)
-- Generating done (0.0s)
-- Build files have been written to: <工程根目录>/build
```

输出里的路径是跟着机器变的。`/usr/sbin/` 是我电脑上交叉工具链装的位置，版本号那一段跟着你装的工具链变。

头四行就是前面说的认编译器，你逐行读下去，CMake 是照着工具链文件找到编译器的，认出了它是什么，三种语言各认了一次，认出来的都是 GNU 的，汇编器也是它找到的 `arm-none-eabi-gcc`。`Detecting` 开头的几行是探测，CMake 拿编译器各编了一小段程序，探的是它编出来的程序遵守什么约定、支持什么语言特性。C++ 那一半的探测跟 C 的是一样的，我省掉了。这些都是发生在 `project()` 里面的，所以工具链要在 `project()` 以前定下来。

接着咱们敲构建的命令：

```bash
cmake --build build
```

```text
[ 25%] Building ASM object CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
[ 50%] Building CXX object CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj
[ 75%] Linking CXX executable bootflint.elf
[ 75%] Built target bootflint.elf
[100%] Generating bootflint.bin
   text	   data	    bss	    dec	    hex	filename
     76	      0	      0	     76	     4c	<工程根目录>/build/bootflint.elf
[100%] Built target binary
```

咱们从上往下看，头两行是两个源文件各自的编译，`bootstrap.s` 走的是汇编器，`main.cpp` 走的是 C++ 编译器。接下来链接出来的就是 `bootflint.elf`，它就是咱们的固件。再往下的 `bootflint.bin` 是 `objcopy` 抽出来的，后面的小表是 `size` 打的体积报告。表里 `text` 是代码和只读数据占的字节数，`data` 是带初值的全局变量占的字节数，`bss` 是不带初值的全局变量占的字节数，`dec` 是前三列加起来的十进制数，`hex` 是同一个数的十六进制写法。最右边一列 `filename` 是被量的那个文件，我这次构建出来，真实输出里打的是它的完整路径，页面上我照样用 `<工程根目录>` 替掉了前半截，你看到的路径跟着自己的工程根目录变。

我这次构建出来 `text` 是 76，`data` 和 `bss` 我看到的都是 0。上一页手工链接出来的 `text` 是 92，两边的开关是不完全一样的，具体差在哪几项我没有逐项核过，所以这里不给原因。你自己的数字也可能跟我的不同。

咱们想看构建里都有哪些目标的话，下面的命令能列出来：

```bash
cmake --build build --target help
```

```text
The following are some of the valid targets for this Makefile:
... all (the default if no target is provided)
... clean
... depend
... edit_cache
... rebuild_cache
... binary
... run
... bootflint.elf
... src/arch/arm-cortex-m3/bootstrap.obj
... src/arch/arm-cortex-m3/main.obj
... src/arch/arm-cortex-m3/main.i
... src/arch/arm-cortex-m3/main.s
```

`bootflint.elf`、`binary`、`run` 是咱们在根构建文件里定义的，其余的是 CMake 和构建工具自带的。

到这儿的时候，构建目录里有了固件 `bootflint.elf`、纯字节文件 `bootflint.bin`、映射文件 `bootflint.map`，还有给编辑器看的 `compile_commands.json`，上一页的三条命令，现在咱们一条命令就能重做一遍。入口函数还是空的，下一页咱们到[串口与第一行 hello world](06-uart.md)里去把它填上，到时候咱们一起看着终端打出那一行字。
