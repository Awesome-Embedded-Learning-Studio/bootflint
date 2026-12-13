---
title: "亲眼核对那 8 个字节"
description: "用 objdump、nm、readelf、size 和 gdb 核对构建出来的固件，对上 bootflint.bin 和映射文件，再停在复位那一刻看内核手里的两个值，最后交代工程快照在哪。"
chapter: 1
order: 7
platform: qemu
difficulty: beginner
language: c++23
tags:
  - qemu
  - cortex-m
  - objdump
  - gdb
---

# 亲眼核对那 8 个字节

这一页还是写给会 C 或 C++ 基本语法的你，你用过命令行就够，汇编、链接脚本和 CMake 你都不用会。咱们接着 [串口与第一行 hello world](06-uart.md) 往下走。上一页收尾的时候，你的终端里打出了那一行 `hello world`。

那行字既然出来了，就说明固件确实跑到了入口函数，也说明串口是通的。开头那 8 个字节你是见过的，你在 [第一个 C++ 函数与第一次链接](04-first-function.md) 那一页里读到过它们，用的是你自己手工链接出来的文件，只是那一版的入口函数还空着。现在打得出字的这一版固件，咱们只翻过入口函数那一段的反汇编，它开头的 8 个字节咱们还没有核过。

所以这一页咱们停下写代码，改当查东西的人。我带你在构建目录里把 `build/bootflint.elf` 和 `build/bootflint.bin` 翻开，对着符号和地址一样一样地对：地址 0 开始的 8 个字节是不是还跟手工链接那一版一个样，复位向量指向的地方是不是真是 `Reset_Handler`，QEMU 装进内存的是不是真是这些字节。查到末尾的时候，咱们用调试器 `gdb` 把板子摁在复位那一刻，看内核手里的两个寄存器是什么值。

## 地址上写着的字节

咱们从最前面的 8 个字节查起。`objdump` 是交叉工具链里带的查看程序，它能按十六进制把 ELF 文件里某个段的内容打出来。ELF 是一种带头的可执行文件格式，咱们链接出来的 `build/bootflint.elf` 就是。看开头 8 个字节的命令是：

```bash
arm-none-eabi-objdump -s -j .text --stop-address=8 build/bootflint.elf
```

我这边打出来是这样，头一行里的文件名就是我命令行里给的那个，你不用管它：

```text
build/bootflint.elf:     file format elf32-littlearm

Contents of section .text:
 0000 00000120 09000000                    ... ....        
```

命令里 `-s` 让它把段的内容按十六进制打出来，`-j .text` 说的是只看 `.text` 这一段，`--stop-address=8` 让它打到地址 8 就停。咱们只看 `.text` 就够了，因为向量表被链接脚本排在了 `.text` 的最前面，看 `.text` 的开头就是看向量表的开头。

输出的最后一行才是咱们要的，咱们从左往右读。最左边那一列 `0000` 是地址，说的是这一行从地址 0 开始。中间的 `00000120` 和 `09000000` 就是那 8 个字节，4 个一组分成了两组。右边那一串点是 `objdump` 把字节当成字符显示的结果，这 8 个字节里能打印的只有一个空格，其余的都不是能打印的字符，所以拿点顶替。

`file format elf32-littlearm` 那一行里的 `little` 说的是小端。小端的意思是，一个 32 位的字里，最低位上的字节放在最低的地址上。所以咱们读的时候要把 4 个字节反过来拼，最低地址上的那个字节放在最右边，最高地址上的放到最左边。

咱们照这个读法拼，`00000120` 是地址 0 到地址 3 上的 4 个字节 `00 00 01 20`，拼回去得到的是 `0x20010000`。`09000000` 是地址 4 到地址 7 上的 `09 00 00 00`，拼回去得到的是 `0x00000009`。第 0 个字的值是 `0x20010000`，第 1 个字的值是 `0x00000009`，跟 [内存地图与复位那一刻](02-memory-map.md) 里咱们从链接脚本算出来的一模一样。

## 把两个数对到符号上

两个数是读出来了，可它们凭什么该是现在这样的值，光看字节咱们答不上来。咱们再请 `nm` 把符号表列出来。符号就是函数和变量在固件里的名字，`-n` 让它按地址从小到大排：

```bash
arm-none-eabi-nm -n build/bootflint.elf
```

```text
00000008 T Reset_Handler
0000000e t CopyBytesOfData
0000001c t CleanBssStart
00000022 t ContinueClean
0000002c t BootStrap
00000030 t FailedFromMain
00000048 T boot_strap_main
00000080 T _etext
00000080 A _sidata
20000000 B _ebss
20000000 D _edata
20000000 B _sbss
20000000 D _sdata
20010000 T _estack
```

每一行的三列从左往右是地址、一个字母、名字，字母说的是这个符号住在哪类段里。字母的细讲在第一个 C++ 函数与第一次链接那一页，这里你只要认得大写 `T` 是代码段，`D` 和 `B` 是放全局变量的两段，就够往下看了。

怎么对呢？`objdump` 给咱们的是地址上写着的字节，`nm` 给咱们的是符号的地址。咱们拿前者读出来的两个数，到后者的表里去查。

第 0 个字的值是 `0x20010000`，咱们看表的最末一行，`_estack` 的地址正是 `20010000`。它是链接脚本定下的栈指针初值，放在 RAM 开头 64K 的末尾，它的来历在 [链接脚本与启动代码](03-vectors-and-startup.md) 那一页里讲过。

第 1 个字的值是 `0x00000009`，表里没有哪个符号的地址跟它相等。可咱们把最低位拿掉，得到的是 `0x00000008`，表的头一行里 `Reset_Handler` 的地址正是这个。最低位上的那个 1 是内存地图与复位那一刻那一页讲过的 Thumb 位，它的作用是告诉内核，`Reset_Handler` 用的是 Thumb 指令集。

表里剩下的行我也说两句，免得你对着它们发愣。小写 `t` 开头的那几行是启动代码里的标号，名字你可以在 `bootstrap.s` 里搜到：`CopyBytesOfData`、`CleanBssStart`、`ContinueClean`、`BootStrap`、`FailedFromMain`。`boot_strap_main` 是咱们写的入口函数，我这次构建出来它在 `00000048`，启动代码末尾的 `bl boot_strap_main` 跳的就是它。这个数是跟着代码和工具链变的，你构建出来的可能跟我的不一样，后面我写的地址和大小都是我这次的，你那边能对上的是它们之间的关系。

带下划线的那一串是我在链接脚本里立的标记。`_etext` 是代码的末尾，`_sidata` 是 `.data` 的加载地址，`_sdata` 和 `_edata` 是 `.data` 在 RAM 里的起点和终点，`_sbss` 和 `_ebss` 管的是 `.bss` 的起点和终点。`_sdata`、`_edata`、`_sbss`、`_ebss` 的值现在都是 `20000000`，因为 `.data` 和 `.bss` 还是空的，起点和终点重合了。

## 文件头、段和装进内存的样子

`objdump` 和 `nm` 读的都是 `build/bootflint.elf` 这个 ELF 文件，它里头除了要装进内存的字节，还有的是文件头、符号表和调试信息。读这些头信息的工具是 `readelf`，咱们分三次用它，每次咱们只看一样东西。

咱们头一个看的是文件头：

```bash
arm-none-eabi-readelf -h build/bootflint.elf
```

```text
ELF Header:
  Magic:   7f 45 4c 46 01 01 01 00 00 00 00 00 00 00 00 00 
  Class:                             ELF32
  Data:                              2's complement, little endian
  Version:                           1 (current)
  OS/ABI:                            UNIX - System V
  ABI Version:                       0
  Type:                              EXEC (Executable file)
  Machine:                           ARM
  Version:                           0x1
  Entry point address:               0x9
```

后面的行说的是各种头在文件里的位置和大小，我省掉了。开头 `Magic` 那一行是文件最开头的 16 个字节，头 4 个 `7f 45 4c 46` 是 ELF 文件开头的记号，工具是靠它认出 ELF 文件的。`Data` 那一行的 `little endian` 说的是小端，跟刚才 `objdump` 里的 `little` 对上了。咱们这一趟要找的只有最后一行的 `Entry point address`，它的值是 `0x9`，这个数你在地址 4 上刚见过。它跟 `Reset_Handler` 的地址 `0x8` 差的就是最低位上那个 1。ELF 文件头里记的入口，跟咱们写进向量表第 1 个字的值是同一个数，两边的最低位上都是 Thumb 位。

接着咱们看段：

```bash
arm-none-eabi-readelf -S build/bootflint.elf
```

我的固件里有 19 个段，跟装进内存有关的头三个如下，其余的我省掉了：

```text
There are 19 section headers, starting at offset 0xa0b0:

Section Headers:
  [Nr] Name              Type            Addr     Off    Size   ES Flg Lk Inf Al
  [ 0]                   NULL            00000000 000000 000000 00      0   0  0
  [ 1] .text             PROGBITS        00000000 001000 000080 00  AX  0   0  4
  [ 2] .data             PROGBITS        20000000 001080 000000 00  WA  0   0  1
  [ 3] .bss              NOBITS          20000000 000000 000000 00  WA  0   0  1
```

咱们看 `Addr`、`Off`、`Size` 这三列就够了：`Addr` 是段被放到的地址，`Off` 是段的内容在文件里的偏移，`Size` 是段的字节数。我省掉的那些是调试信息和符号表之类的，是留给工具看的。`.text` 在地址 0，我这次看到的 `Size` 是 `000080`，也就是十进制的 128 字节，向量表和全部的代码都在它里面。`.data` 和 `.bss` 的 `Addr` 都是 `20000000`，它们的 `Size` 都是 0，因为咱们这一版代码还没有全局变量。

最后咱们看程序头：

```bash
arm-none-eabi-readelf -l build/bootflint.elf
```

```text
Elf file type is EXEC (Executable file)
Entry point 0x9
There is 1 program header, starting at offset 52

Program Headers:
  Type           Offset   VirtAddr   PhysAddr   FileSiz MemSiz  Flg Align
  LOAD           0x001000 0x00000000 0x00000000 0x00080 0x00080 R E 0x1000

 Section to Segment mapping:
  Segment Sections...
   00     .text 
```

程序头说的是哪些东西要装进内存、装到哪个地址。我数了数，打出来的只有一个程序头，它的类型是 `LOAD`，意思是要把它装进内存的。它的 `PhysAddr` 是物理地址，我这里是 `0x00000000`，`FileSiz` 的值是 `0x00080`。我再看最底下三行，它们说的是这个 `LOAD` 里装了哪些段，里面装的只有 `.text` 一个。

QEMU 启动的时候，`-kernel` 后面交的就是这个 ELF 文件，它是照着程序头装的，把 `LOAD` 段按 `PhysAddr` 装进它模拟出来的内存。所以照程序头说，QEMU 手里的内存从地址 0 开始放的就是文件里 `.text` 段的内容，咱们刚才用 `objdump` 看到的 8 个字节也在其中。这句话现在还只是我照着程序头推的，等一下停在复位那一刻的时候，咱们从内存里把它读出来对一遍。

## 体积报告的几列

上一页你跑 `cmake --build build` 的时候，输出的末尾有 `size` 打的两行。`size` 是交叉工具链里量体积的工具，根 `CMakeLists.txt` 里我让它跟在 `binary` 目标后面跑，量的就是 `bootflint.elf`。你自己想再看一遍，你直接对固件跑它就行：

```bash
arm-none-eabi-size build/bootflint.elf
```

我这次打出来是这样：

```text
   text	   data	    bss	    dec	    hex	filename
    128	      0	      0	    128	     80	build/bootflint.elf
```

几列的意思是，`text` 是代码和只读数据占的字节数，`data` 是带初值的全局变量占的字节数，`bss` 是不带初值的全局变量占的字节数，`dec` 是前三列加起来的十进制和，`hex` 是同一个和的十六进制写法，`filename` 是被量的文件。最后一列是跟着命令行走的，我给的是相对路径，它印的也就是相对路径，构建时跟着 `binary` 跑的那一遍印的是文件的完整路径，你在上一页的输出里见过。

我的 `text` 是 128，我的 `data` 和 `bss` 都是 0，所以 `dec` 也是 128，而 `hex` 那一列是 `80`。`80` 就是 128 的十六进制写法，它跟 `readelf -S` 里 `.text` 的 `Size` 那一列 `000080` 是同一个数，因为 `.data` 和 `.bss` 是空的，固件里装着东西的只有 `.text`。这里我得说明白，128 是我这次构建出来的数，你的数可能跟我的不一样，哪天代码动了一下它也会变，能对上的是这几列之间的关系。

## 纯字节文件的开头

ELF 文件里的头、符号表和调试信息是给工具看的，构建还另外给出了一个文件，`build/bootflint.bin`。构建文件里我给它的注释说的是，烧写和签名用的是它。构建的时候 `objcopy` 从 `bootflint.elf` 里把要装进内存的字节原样抽出来，写成的就是它，所以它里面没有头信息，剩下的就是纯字节。

我的 `bootflint.bin` 是 128 字节，你用 `ls -l` 看一眼就知道：

```bash
ls -l build/bootflint.bin
```

```text
-rwxr-xr-x 1 charliechen charliechen 128 Dec 11 20:17 build/bootflint.bin
```

这一行里的权限、属主和日期是跟着机器和构建时间变的，咱们只看字节数，就是文件名前面的 `128`。接着看文件开头的 16 个字节，我用的是 `xxd`，它是个按十六进制查看文件的小工具：

```bash
xxd -l 16 build/bootflint.bin
```

```text
00000000: 0000 0120 0900 0000 0a48 0b49 0b4a 9142  ... .....H.I.J.B
```

`-l 16` 的意思是只看头 16 个字节。最左边的 `00000000` 是偏移，说的是离文件开头多远。中间的是字节本身，按它们在文件里的顺序排，每个字节写成两个十六进制的数，每 2 个字节空了一格。咱们看最右边那一列，它是这些字节当成字符显示的结果。

头 8 个字节的值是 `0000 0120 0900 0000`，你把它跟 `objdump` 中间那两列 `00000120 09000000` 挨个比一遍，我对下来是一个字节都没差。`xxd` 其实不知道什么叫字，它只是把字节按原来的顺序摆出来，所以这也是对咱们读法的一次旁证：文件里存着的确实是 `00 00 01 20` 这个顺序，把它拼成 `0x20010000` 是咱们读的时候做的事。后面的 8 个字节 `0a48 0b49 0b4a 9142` 是指令，因为 `Reset_Handler` 是从 `0x8` 开始的。你别被最右边的 `H.I.J.B` 骗了，它是那几个字节的值碰巧落在字母的编号范围里，文件里存的并不是这几个字母。

咱们再把它跟 ELF 文件本身比一下开头。`readelf -h` 的 `Magic` 那一行里，ELF 文件的开头是 `7f 45 4c 46`，而 bin 的开头是 `00 00 01 20`。同一个工程出来的两个文件，开头是不一样的，差的就是 ELF 文件开头的那一段头信息。还有一处也对上了：`readelf -S` 里 `.text` 的 `Off` 是 `001000`，其中 `Size` 的值是 `000080`，`readelf -l` 里 `LOAD` 的 `Offset` 和 `FileSiz` 也是同样的两个数，而 bin 是 128 字节。三处报告各说各的，数是对得上的。

## 链接器写的映射文件

`nm` 的表是从 ELF 文件的符号表里读的。链接器在链接的时候还另外写了一个文件，`build/bootflint.map`，咱们叫它映射文件。让链接器写它的开关在根 `CMakeLists.txt` 里，是 `-Wl,-Map,` 后面跟文件路径的那一句，[CMake 怎么分层](05-build-system.md) 那一页里贴过。它是个纯文本的文件，我不整份贴，用 `grep` 把要看的行找出来。`grep` 是在文件里找行的工具，`-n` 的意思是把行号也一起打出来。头一条找的是带 `.vectors` 的行：

```bash
grep -n '\.vectors' build/bootflint.map
```

我这里打出来的是两行：

```text
33: *(.vectors)
34: .vectors       0x00000000        0x8 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
```

`34` 号那一行是咱们要的，行号后面跟着的是四样东西，咱们从左往右看：

- 段名，比如 `.vectors` 或者 `.text`。
- 段被放到的地址。
- 段的大小，按十六进制的字节数写。
- 这一段是从哪个 `.obj` 文件里来的。

`.obj` 是目标文件的一种，也就是汇编和编译出来、还没有链接的中间文件，跟第一个 C++ 函数与第一次链接那一页里的是同一种东西，只是那一页里你手工汇编出来的文件，后缀写成了 `.o`。咱们把 `34` 号那一行的数记一下：`.vectors` 是启动代码里放向量表的那一段，它的大小是 8 个字节，地址落在 0 上。`33` 号那一行对应的是链接脚本里 `KEEP(*(.vectors))` 那一句，它说的是 `.vectors` 被收进了 `.text` 段。

启动代码自己的 `.text` 在另一条命令的输出里，我让 `grep` 去找行首带一个空格、后面紧跟 `.text`、`.data` 或者 `.bss` 的行，引号里那一串是写给它的找法，竖线的意思是三者任选其一。引号末尾那个空格你别漏了，它跟的是段名后面的空格，不带的话，带函数名的 `.text.boot_strap_main` 也会被捞进来。咱们要跑的命令是：

```bash
grep -n -E '^ \.(text|data|bss) ' build/bootflint.map
```

我这里打出来六行：

```text
7: .data          0x00000000        0x0 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
8: .bss           0x00000000        0x0 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
16: .text          0x00000000        0x0 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj
17: .data          0x00000000        0x0 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj
18: .bss           0x00000000        0x0 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/main.cpp.obj
36: .text          0x00000008       0x40 CMakeFiles/bootflint.elf.dir/src/arch/arm-cortex-m3/bootstrap.s.obj
```

咱们看最底下 `36` 号那一行，它说的是启动代码自己的 `.text`，我这次构建出来它落在 `0x00000008`，它的大小是 `0x40` 个字节。你再看上面剩下的五行，它们的大小都是 0，在文件里是排在 `Discarded input sections` 这个标题底下的，属于链接器丢掉不用的空段，其中 `16` 号那一行是容易让人愣一下的。

你别当成入口函数没有代码：CMake 怎么分层那一页里贴过 `-ffunction-sections` 这个开关的注释，它的意思是在编译的时候给每个函数单开一段，入口函数的代码在它自己那一段里，不在名字正好叫 `.text` 的那一段，所以后者的 `Size` 才是 0。

咱们把这里的数跟前面的表连起来算一遍。启动代码的 `0x40` 个字节从 `0x8` 起算，它的末尾正好是 `0x48`，而 `nm` 的表里 `boot_strap_main` 我这次也正好落在 `00000048`。启动代码到 `0x48` 就结束了，入口函数的代码从 `0x48` 开始，两边是首尾相接的，咱们在中间找不到缝。我对到这儿是有点高兴的，因为三份来源对上了：`objdump` 里有的是字节，`nm` 里有的是符号，映射文件里有的是段的地址和大小，三处没有一处是打架的。

你再往下翻，全局的符号在映射文件里也各有各的行。`Reset_Handler` 那一行的值是 `0x00000008`，`boot_strap_main` 那一行的值是 `0x00000048`，我这次的数跟 `nm` 列的一样。启动代码里小写 `t` 的那几个标号，映射文件里是没有的，要查它们的话你还是得看 `nm`。往后你改了代码，想知道一个函数怎么就落在了某个地址，它的前后是谁，你就来这个文件里查。

## 停在复位那一刻

到这里咱们核对的都是文件，文件里的字节没错，可复位的时候硬件是不是真照着地址 0 和地址 4 上的两个数去做，咱们还没有看着它做过一遍。内存地图与复位那一刻那一页贴过一段 `gdb` 的输出，那时拿的是这一章走完以后的固件，说过等你自己构建出来可以回头核对。现在就是回头的时候，咱们把 `gdb` 那一段正式走一遍，也把每一句在做什么讲清楚。

咱们头一条命令起 QEMU：

```bash
qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic -kernel build/bootflint.elf -S -s &
```

跟 `run` 目标里的命令比，后面多了 `-S`、`-s` 和一个 `&`。`-S` 的意思是摁住不放。QEMU 还是照常把固件装进了内存，板子也照常复位了，内核是一条指令都还没执行的，停在了复位那一刻，等的是调试器发话。`-s` 做的是给 `gdb` 开一个口，口开在了 1234 端口上，下一条命令里 `gdb` 连的就是它。结尾的 `&` 是 shell 的写法，它把 QEMU 挪到了后台去跑，把终端让出来给咱们敲下一条命令。

另一条命令咱们请的是 `gdb`，它能连上一个停着的程序，看程序内部的寄存器和内存：

```bash
arm-none-eabi-gdb -batch -ex "target remote :1234" -ex "info registers sp pc" -ex "x/2wx 0" build/bootflint.elf
```

咱们把 `build/bootflint.elf` 放在结尾，为的是把固件文件交给它，它要的符号表和调试信息都在这个文件里，它靠这些才认得出 `0x8` 这个地址上的是 `Reset_Handler`。`-batch` 让它把交代的三句话执行完就退出。`-ex` 后面跟的是一句要它执行的话，这里跟了三句。头一句 `target remote :1234` 是连到 QEMU 开的那个口。第二句 `info registers sp pc` 看的是两个寄存器，`sp` 说的是栈指针，记的是栈顶在哪个地址，`pc` 说的是程序计数器，记的是下一条要执行的指令在哪个地址。第三句 `x/2wx 0` 看的是内存，从地址 0 开始看两个 32 位的字，显示成十六进制的数。

我这边打出来是这样：

```text
Reset_Handler () at <工程根目录>/src/arch/arm-cortex-m3/bootstrap.s:30
30	    ldr r0, =_sidata // uint32_t pData = kBeginAddressDataInFlash
sp             0x20010000          0x20010000
pc             0x8                 0x8 <Reset_Handler>
0x0:	0x20010000	0x00000009
[Inferior 1 (process 1) detached]
```

贴出来以前我省掉了几行东西。我这边的 `gdb` 一启动会多打几行 Python 模块的告警，那是我电脑上 `gdb` 的安装问题，跟固件是没有关系的，所以我没有贴。

最上面两行是 `gdb` 报告自己停在了哪。它停在的是 `Reset_Handler` 里，对应 `bootstrap.s` 的第 30 行，跟着的那一行就是第 30 行的源码。头一行里的 `<工程根目录>` 是我放的占位，替的是你工程根目录的路径，你那里显示的会是你电脑上的完整路径，后面的路径和行号是一样的。你翻回启动代码去看，第 26 行写的是 `Reset_Handler:` 这个标号，下面隔着的是两行注释和一个空行，第 30 行是标号下面的头一条指令。

咱们看 `sp` 那一行，它说的是栈指针，它的值是 `0x20010000`，就是地址 0 上写着的那个数。`pc` 那一行说的是程序计数器，它的值是 `0x8`，尖括号里的 `Reset_Handler` 是 `gdb` 按符号表给这个地址补上的名字。地址 4 上写的是 `0x00000009`，`pc` 里少了最低位，差的就是 Thumb 位。

`0x0:` 开头的那一行是 `x/2wx 0` 的结果，地址 0 开始的两个字就是 `0x20010000` 和 `0x00000009`。它们是 `gdb` 从 QEMU 模拟出来的内存里读出来的，读的时候并没有去碰文件，可它们跟 `objdump` 从文件里拼出来的两个数一模一样。`objdump` 给咱们的是 4 个一组的字节，`gdb` 的 `w` 是按字读，它替咱们把 4 个字节按小端拼好了才显示。

咱们把这一趟看到的连起来说。QEMU 把 `LOAD` 段装到了地址 0，板子复位了以后，内核从地址 0 取走了 `0x20010000` 放进 `sp`，从地址 4 读走的是 `0x00000009`，它看了最低位，把最低位抹掉了以后，放进 `pc` 的是 `0x8`。它是被 `-S` 摁住的，停在了 `Reset_Handler` 的头一条指令上，执行过的指令数是零。地址 0 的两个字引着内核跳进 `Reset_Handler`，这件事咱们原来都是靠推的，到这儿算是亲眼看见了。

末尾的 `[Inferior 1 (process 1) detached]` 是 `gdb` 说它断开了连接。`-batch` 让它把交代的事做完就退出，它退出以前自己就把连接断掉了。`gdb` 走了以后 QEMU 还在后台待着，你得自己把它收掉。

## 走到这里你手里有什么

你从空目录走到了这里，手里的东西我数一数。你从 [复位之后，你手里有什么](01-why.md) 出发，在链接脚本与启动代码那一页写下了 `linker.ld` 和 `bootstrap.s`。接着到了第一个 C++ 函数与第一次链接那一页，你写下入口函数的空壳和 `help.h`，手工链接出了头一个 ELF。再往后到了 CMake 怎么分层那一页，你把这些动作交给了构建系统。最后你到了串口与第一行 hello world 那一页，填满了入口函数，拿到了 `hello world`。

现在你手里有一个在 QEMU 里跑得起来的固件，一套换了板子只改板子层、换了内核只改内核层的构建，还有的是一套核对它的办法。地址 0 开始的 8 个字节你自己打开看过，拼回来的两个数是 `0x20010000` 和 `0x00000009`，头一个是栈指针的初值，后一个指的是 `Reset_Handler`。复位以后硬件拿它们做什么，你用 `gdb` 亲眼看见了。

这一章走完时的工程，我在仓库里留了一份完整的快照，它的位置是 `example/journey/checkpoint1_start_our_journey/`，里面带着的是构建文件、`cmake/`、`include/` 和 `src/`，内容就是你在这一章里写出来的那些文件。这一章里我是以它为准的，它跟仓库在提交 `feat(checkpoint01): add checkpoint` 时的工程逐字节相同，这一页贴的输出也都是我拿照着快照搭出来的工程跑出来的。仓库根目录下的工程往后还会接着改，你要对照的时候以快照为准。

哪一步你的结果跟教程里写的不一样，你可以把自己的工程根目录跟它比一比，看两边同一个文件差在什么地方。它自己也是一个完整的工程，你进到那个目录里，配置和构建用的还是这一章里的那几条命令，你不用回头翻。

没验证过的事在这儿说清楚。这一章我从头到尾都是在 QEMU 里做的，真正的开发板上一回都没试过。板上 RAM 上电以后是什么、Flash 怎么烧，我都没验过。所以 `bootflint.bin`、链接脚本里给代码区起的 `FLASH` 这个名字，到了真正的开发板上是什么情况，这一章是给不出保证的，你拿到板子以后得自己核。

固件核完了，编辑器那边还有一件事等着你去处理，就是 `main.cpp` 在 VS Code 里标红的问题，它的处理办法在下一页 [让编辑器认识交叉工具链](08-clangd.md)。
