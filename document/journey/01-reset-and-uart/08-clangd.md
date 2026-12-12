---
title: "让编辑器认识交叉工具链"
description: "编辑器里的 clangd 报 cstdint 头文件找不到，真构建却一切正常，原因在它默认不运行交叉编译器去问头文件路径，修法是在 .vscode/settings.json 里给 clangd 加上 --query-driver。"
chapter: 1
order: 8
platform: qemu
difficulty: beginner
language: c++23
tags:
  - qemu
  - clangd
  - vscode
  - cross-toolchain
---

# 让编辑器认识交叉工具链

这一页还是写给跟着走到这里的你，你会 C 或 C++ 的基本语法，命令行你也用过，汇编、链接脚本和 CMake 你都不用会。前提我只多加一条，你的编辑器里装了 clangd 插件，clangd 是替编辑器在后台分析 C++ 代码的语言服务器。我用的编辑器是 VS Code，这一页验过的也只有它。读完以后你再看 `main.cpp`，红线就没了。

走到这里你手里已经有一个在 QEMU 里打出 `hello world` 的固件，最前面的 8 个字节你也在[亲眼核对那 8 个字节](07-verify.md)那一页亲手对过。代码其实没毛病，这一点你在上一页验证过了。可你回到 `main.cpp` 想再改点什么，编辑器不这么想，第 12 行的 `#include <cstdint>` 下面多了一条红线，你把鼠标悬上去，看到的提示是 `'cstdint' file not found`。

## 编辑器报错，构建却通过

标红的不止一行。第 17、18、19 三行你在[串口与第一行 hello world](06-uart.md)那一页见过，对应的是入口函数开头的三个指针，每一行都报了两条错，其中一条写的是 `use of undeclared identifier 'std'`，另一条说的是 `auto` 推不出类型。第 27 行往数据寄存器里写的那一句，又报了一次 `std` 没声明。入口函数里用到的 `std::uint32_t` 和 `std::uint8_t`，声明它们的头文件都是 `<cstdint>`。

最让我发懵的是 `use of undeclared identifier 'std'` 这一句。我盯着第 17 行看了半天，C++ 里没有比 `std` 更平常的名字了，怎么会没声明？后来我才明白，编辑器报的是它自己没找到 `<cstdint>`，跟我的代码写没写错没有关系。头文件打不开的时候，里面的 `std::uint32_t` 也就跟着不存在了，`std` 这个名字也就成了没声明的，后面用到它的行自然全报错。

更怪的是终端里的构建一个错都不报。前面你敲过的 `cmake --build build` 照样通过，`cmake --build build --target run` 也照样打出了 `hello world`。同一个文件在编辑器里报了一串错，而编译器一个错都没报。我当时头一个念头是代码里有哪一行只有编辑器看得见的问题，我查了一圈才明白，出毛病的是编辑器这一边。

## clangd 不知道交叉工具链的头文件在哪

要弄懂编辑器里为什么会这么报，咱们得把编辑器和 clangd 的分工看明白。编辑器本身其实不会分析 C++，所以它会把代码交给前面提过的语言服务器 clangd。你装了 clangd 插件以后，画红线、补全、跳到定义都是它做的。

你要让 clangd 读懂一个文件，得让它知道这个文件在真构建里是怎么编译的，也就是构建时用了哪个编译器、带了哪些开关，不然的话它只能靠猜，猜不准的时候就会乱报。这些信息在工程里其实早就备好了，你看 `CMakeLists.txt` 开头的这两行：

```cmake
# Features for dev
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
```

上一行是 `CMakeLists.txt` 里原有的注释，意思是给开发用的功能。下一行打开一个 CMake 的开关，配置的时候 CMake 会把每个源文件的编译命令写进构建目录，文件的名字是 `compile_commands.json`。这类文件的名字叫编译数据库，后面我就用这个名字叫它。这个开关我在[CMake 怎么分层](05-build-system.md)那一页提过一句，说它是给编辑器看的，指的就是现在这件事。

你打开构建目录里的 `compile_commands.json`，能找到写着 `main.cpp` 的那个条目。它记的编译器是 `arm-none-eabi-g++`，交叉工具链里管 C++ 的那个编译器。交叉工具链说的是在开发电脑上编出给另一种芯片跑的程序的那一整套工具。后面跟着的开关里有 `-mcpu=cortex-m3`、`-std=c++23`，跟你构建时真正执行的命令是同一条。clangd 把它读完以后就知道了，`main.cpp` 该当成给 Cortex-M3 编的 C++23 来读。

可这个记录只告诉 clangd 用什么开关，却没有告诉它头文件放在了哪。你看跟头文件目录有关的开关只有 `-I`，它指向的是工程自己的 `include/` 目录。`<cstdint>` 在工程里是找不到的，它是跟着交叉工具链一起装进来的头文件。在我的开发电脑上，放它的目录是 `/usr/arm-none-eabi/include/c++/16.2.0/`，其中 `/usr/arm-none-eabi/` 是工具链装在电脑上的位置，`c++/16.2.0/` 是它带给 C++ 用的头文件目录，`16.2.0` 是工具链的版本号。这个路径是跟着工具链变的，你的版本号那一层多半跟我的不一样。不过命令行里没有任何一个开关提到这个目录，真构建是用不着提的，`arm-none-eabi-g++` 自己知道自己的头文件放在哪。

这里我得说一下尖括号的意思。`#include <cstdint>` 的尖括号是在告诉编译器，要找的头文件在系统头文件目录里。系统头文件目录是编译器自带的一串路径，`arm-none-eabi-g++` 的那一串里才有交叉工具链的头文件，`-I` 开关是往上加目录用的。带引号的 `#include "bootflint/base/macro/help.h"` 走的是另一种找法，它从当前文件所在的目录找起。两种写法在 `main.cpp` 里你都写过，带引号的那一行一直没标红，因为 `help.h` 在工程的 `include/` 目录里，`-I` 已经把它交给了 clangd。标红的只有尖括号的那一行，因为尖括号要找的那些目录，clangd 当时是一个都没拿到的。

你看到的报错，恰恰就是 clangd 卡在了这里。它和 `arm-none-eabi-g++` 其实是两个程序，那个内置的目录它手里没有。它默认把自己当成在开发电脑上跑的 `clang`，也就是另一套独立的 C/C++ 编译器，clangd 就按 `clang` 的默认路径去找头文件，那些路径里偏偏没有交叉工具链的目录，所以 `<cstdint>` 找不到。还有一点我得说清，我没有怪 clangd 偷懒的意思。它里面自带 `clang` 的前端，也就是编译器里专门读和解析源码的那一部分，解析 C++ 这件事它自己就做得了，所以用不着每次都去调用 `arm-none-eabi-g++`。我看下来，它要从交叉编译器那里拿的只有系统头文件目录的清单。每个编译器的清单都不一样，clangd 自己是猜不出来的，所以只能去问。

不过运行哪个程序，这得由你说了算，clangd 默认的情况下一个都不运行。它只认一份你交给它的名单，名单写在它的启动参数 `--query-driver` 里，参数名里的 driver 说的是编译器这个程序，它跟硬件驱动其实没有关系。你给了名单，编译命令里的编译器又对得上名单里的某一项，你等于允许 clangd 去运行那个编译器，它要的系统头文件目录这才问得到。

## 在终端里复现编辑器的报错

上面是我的推断，咱们得拿证据对一下。我没有只在编辑器里看，特意到终端里跑了一遍。终端里的命令是一条完整的 clangd 启动命令，带了还是没带 `--query-driver`，你看一眼命令就能分清，而编辑器里的 clangd 是由插件启动的，它到底带了什么参数，你在界面上看不到。而且同一条命令你能原样再跑一遍，改了名单再跑，结果变了没有，你当场就知道。

下面贴出来的输出，是我用 VS Code 插件自带的 clangd 在终端里跑出来的，跟我编辑器里跑的是同一个程序。要是你的电脑在终端里另装了 clangd，你直接敲 `clangd` 来跑也行，参数是一样的，你在编辑器里看到的提示，跟终端里打出来的头一行是同一句，看的都是同一个毛病。

clangd 自带了一个复现的办法，它有一个叫 `--check` 的启动参数，用了它，clangd 就不是在当语言服务器了，它替你把一个文件从头到尾分析一遍，把它看到的错一行一行打出来。另一个 `--compile-commands-dir=build` 的意思是让它去构建目录里找 `compile_commands.json`，这个文件你前面构建的时候已经生成好了，它读文件的方式就跟还没改设置的编辑器一样了。这一步要你的终端里敲得出 `clangd`，敲不出来的话也不要紧，它的用处只是帮咱们看清证据，你跳过去直接改配置也行。你在工程根目录下敲：

```bash
clangd --check=src/arch/arm-cortex-m3/main.cpp --compile-commands-dir=build
```

我这次敲完，省掉前面和中间的过程信息行，留下的报错和汇总就是下面这些：

```text
E[20:17:41.943] [pp_file_not_found] Line 12: 'cstdint' file not found
E[20:17:41.950] [undeclared_var_use] Line 17: use of undeclared identifier 'std'
E[20:17:41.950] [auto_var_deduction_failure] Line 17: variable 'kData' with type 'auto *const' has incompatible initializer of type 'unsigned int'
E[20:17:41.950] [undeclared_var_use] Line 18: use of undeclared identifier 'std'
E[20:17:41.950] [auto_var_deduction_failure] Line 18: variable 'kstate' with type 'auto *const' has incompatible initializer of type 'unsigned int'
E[20:17:41.950] [undeclared_var_use] Line 19: use of undeclared identifier 'std'
E[20:17:41.950] [auto_var_deduction_failure] Line 19: variable 'kctrl' with type 'auto *const' has incompatible initializer of type 'unsigned int'
E[20:17:41.950] [undeclared_var_use] Line 27: use of undeclared identifier 'std'
I[20:17:41.961] All checks completed, 11 errors
```

每行的开头有个字母，`E` 代表的是错误，`I` 代表的是信息，方括号里跟着的是时间。再往里一层的方括号是诊断的名字，`pp_file_not_found` 说的是预处理的时候找不到文件，预处理是编译前面的一步，管的就是 `#include` 那些行，`undeclared_var_use` 说的是用了一个没声明的名字。你不用把这些名字背下来，看行号和后面的英文就够了。

头一行跟你编辑器里看到的提示是同一句，行号 12 也跟编辑器里的对得上。后面的 `Line 17`、`Line 18`、`Line 19` 三处各占两行，对应的是入口函数里的三个指针，`Line 27` 是往数据寄存器写字节的那一句。这个清单是截过的，`Line 27` 后面还有一些由 `cstdint` 连带出来的报错，我截掉了一部分，没贴的那些里有一类是 IncludeCleaner 报的，那是 clangd 里管头文件取舍的一项检查。最后一行是 clangd 自己数出来的总数，我这一次看到的是 11 个，你的数跟我的可能不一样。

报错里提到的 `auto *const` 和 `unsigned int`，你对着代码就能对上。出问题的是入口函数开头的这三行：

```cpp
    auto* const kData = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x00);
    auto* const kstate = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x04);
    auto* const kctrl = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x08);
```

我是这样读第 17 行的报错的，等号左边写的是 `auto* const`，它的意思是一个常量指针，类型是让编译器自己推的。你看等号右边，我原本写的是用 `reinterpret_cast` 把一个整数变成指针，要变的类型是 `std::uint32_t*`。但是里面的 `std` 没声明，这个转换也就立不住了，clangd 看到的等号右边就只是一个 `unsigned int`。整数是变不成指针的，所以 `auto` 也就推不出来了，报错里说的正是这个。

## 给 clangd 一份允许运行的名单

名单走的就是 `--query-driver` 这个启动参数。我把名单加上再跑一次，命令多了一段，别的我都没动：

```bash
clangd --query-driver=/usr/bin/arm-none-eabi-*,/usr/sbin/arm-none-eabi-* --check=src/arch/arm-cortex-m3/main.cpp --compile-commands-dir=build
```

这一次省掉中间展开完整编译命令的那一行，我留下的头尾两行是这样：

```text
I[20:17:41.972] System includes extractor: successfully executed /usr/sbin/arm-none-eabi-g++
I[20:17:41.996] All checks completed, 0 errors
```

头一行是我想看到的那一句，clangd 说它去运行了 `/usr/sbin/arm-none-eabi-g++`，从它那里要来了系统头文件目录。前面省掉的中间那一行里，你能看到它添上的一串 `-isystem` 开关，指的就是这些目录。在 clangd 里面负责这件事的部件，日志里给它的名字是 System includes extractor，它的活就是向编译器把目录清单要过来。`arm-none-eabi-g++` 这个名字我没在命令行上告诉过它，它只能是从 `compile_commands.json` 里读来的，这也说明它确实读了那个文件。有了这些目录，clangd 再去找 `<cstdint>` 就找得到了，后面的 `std::` 也就都有着落了。最后一行是它给出的结果，11 个错全没了。编辑器和构建对不上的原因，到这里就对上号了，差的只是让 clangd 去问交叉编译器这一步。

## 把启动参数写进 VS Code 的设置

终端里的 clangd 我是用命令行喂参数的，编辑器里的 clangd 是由插件启动的，你得把启动参数写进 VS Code 的设置里。位置是你工程根目录下的 `.vscode/settings.json`，放在这里的是工作区设置，只对你打开的这个工程生效。这个文件是我本机的编辑器设置，没有放进 bootflint 的代码仓库，因为仓库的 `.gitignore` 让 git 忽略了 `.vscode/`，所以工程快照里也不带它，你得自己新建一份。

新建的时候，你在工程根目录下建一个 `.vscode` 目录，你再在里面建一个 `settings.json`，内容照我下面的写。如果你的电脑上已经有这个文件，就不用重建了，把 `clangd.arguments` 那几行加进最外层的花括号里去。那个文件里要是已经有别的设置项，你得用逗号把它和原来的设置项隔开，因为 JSON 是靠逗号分项的。

```json
{
    "clangd.arguments": [
        "--query-driver=/usr/bin/arm-none-eabi-*,/usr/sbin/arm-none-eabi-*"
    ]
}
```

这个文件其实只有两处要解释。`clangd.arguments` 是 VS Code 的 clangd 插件认的设置项，数组里的每一项都会原样交给 clangd 当启动参数，clangd 的[官方文档](https://clangd.llvm.org/installation)在 VS Code 那部分写的也是它。数组里我现在只放了一项，`--query-driver=` 后面跟的是用逗号隔开的名单，星号是当通配符用的，`/usr/bin/arm-none-eabi-*` 匹配的是 `/usr/bin/` 目录下名字以 `arm-none-eabi-` 开头的所有程序。它的意思是，编译命令里的编译器只要对得上名单里的某一项，clangd 就可以拿它去提取系统头文件目录了。

名单你别写成 `*`。名单宽了以后，编译数据库里写了什么程序，clangd 就运行什么程序。`compile_commands.json` 这个文件是跟着工程一起走的，你哪天打开别人发来的工程，那个文件你一个字都没看过，我不想让它替我决定运行什么。所以名单里只写交叉工具链，别的程序我一概不列。

名单里我写了 `/usr/bin/` 和 `/usr/sbin/` 两个目录。在我的开发电脑上，两个目录里我都调得到交叉工具链，两个路径指向的是同一个程序。构建把哪个路径记进了 `compile_commands.json`，取决于什么我没有去追，所以两个我都写上了，记下的是哪个都对得上。你电脑上的路径很可能跟我的不一样，你得照着自己的改，改以前你打开 `build/compile_commands.json`，找到写着 `main.cpp` 的那个条目，命令开头就是编译器的路径，你的名单得匹配上它。

设置里写的都是我电脑上的路径，公共配置它是当不了的，我觉得它留在各人自己的电脑上正合适。

## 重启语言服务器才生效

设置存盘以后你未必马上看到红线退掉。`--query-driver` 是启动时才读的参数，clangd 只在启动的时候读它一次，此刻在你编辑器里跑着的那个 clangd，还是用旧参数启动的。你得让它重新启动一次，你在 VS Code 里打开命令面板，就是那个能搜命令的输入框，你可以在里面搜到 `clangd: Restart language server`，搜到以后你就运行它。

我重启完回到 `main.cpp`，第 12 行的红线没了，第 17、18、19 行和第 27 行的也跟着退了。编辑器现在跟终端里的构建说的是同一件事。

名单要是跟编译器的路径对不上，clangd 就还是没许可的状态，该问的目录它一个都问不到，红线多半是不会退的。所以改完以后红线没退，头一件要查的就是名单里的路径和 `compile_commands.json` 里记的对不对得上。官方文档还说了看日志的办法，VS Code 的输出面板里有一栏叫 Clang Language Server，clangd 的日志就在那里。你在里面找 System includes extractor 开头的那一行，照我在终端里看到的格式，它后面跟着的就是 clangd 实际运行的编译器路径。这一步我自己没有在编辑器里核对过日志，我只看了红线退没退。

## 只在 VS Code 上验过

这一页的做法，我只在 VS Code 的 clangd 插件上验过。用到的三样东西里，`--query-driver` 是 clangd 自己的参数，所以它的写法到了别的编辑器里也是一样的。`clangd.arguments` 这个设置项和 `clangd: Restart language server` 这个命令是 VS Code 的 clangd 插件的，Neovim、CLion、Visual Studio 这些编辑器我没试过，它们的插件是怎么把启动参数交给 clangd 的，我说不上来，你得去查自己那个编辑器的插件说明。前面咱们在终端里跑的两条 `clangd --check` 命令，其实都跟编辑器无关，它们判断的是 clangd 本身认不认这个参数，前提只是终端里装了 clangd。

> 插件装对了，红线才是 clangd 画的。clangd 的官方文档在 VS Code 那部分还提醒，微软自家的 C/C++ 插件不要跟 clangd 插件一起装。你看到的提示要是跟我贴的不一样，画红线的可能不是 clangd，那你得回头查一下装了哪些插件。

## 这一章走完了

你从一个空目录走到了这里，手里多了一个在 QEMU 里打出 `hello world` 的固件，一条把它构建出来的命令，亲眼核对过的最前面 8 个字节，编辑器也跟终端的说法对上了。这一章的完整工程在 `example/journey/checkpoint1_start_our_journey/` 下面，你可以拿自己的目录跟它比一比。这一章说的所有事情都只在 QEMU 里跑过，真正的开发板上我一页都没试过。往后你写固件的时候，编辑器要是又报出一句跟构建对不上的错，我希望你想起的是这一页，只要你的构建还能通过，就说明代码编译得了，报错的就是编辑器了，去查它缺的是什么。
