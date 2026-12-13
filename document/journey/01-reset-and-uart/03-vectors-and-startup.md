---
title: "链接脚本与启动代码"
description: "写出链接脚本和启动代码，弄清启动代码里三句伪指令各管什么，漏了会看到什么。"
chapter: 1
order: 3
platform: qemu
difficulty: beginner
language: c++23
tags:
  - linker-script
  - startup
  - assembly
---

# 链接脚本与启动代码

这一页还是写给会 C 或 C++ 基本语法、用过命令行的你，汇编和链接脚本你没碰过也不要紧。你读到页尾的时候，手里就多了两个文件。你写的链接脚本叫 `linker.ld`，它住的地方是 `src/machine/mps2-an385/` 下面。你写的启动代码叫 `bootstrap.s`，它住的地方是 `src/arch/arm-cortex-m3/` 下面。咱们还会看到，我把启动代码里最不起眼的三句删掉以后，固件在 QEMU 里是什么下场。

上一页的[内存地图与复位那一刻](02-memory-map.md)里，咱们看到了硬件复位时从地址 0 读走的两个字。它们是谁放进去的？是链接脚本定下它们的位置，启动代码填上它们的值。所以这一页咱们从头写它们。

## 链接脚本

链接脚本是写给链接器看的文件。汇编和编译各自交出来的东西叫目标文件，也就是还没拼起来的半成品，文件名是以 `.o` 结尾的。链接器就是把目标文件拼成一个固件的程序，拼接的时候每样东西放在内存的什么地方，它都是从这个文件里读来的。链接脚本有它自己的一套语法，跟 C 的写法不沾边，不过你只要认得咱们用到的几种写法就够了。我把 `linker.ld` 分成五段贴出来，每段的后面我都讲一讲它为什么这样写。

```ld
/* bootflint linker script: memory layout of QEMU mps2-an385.
 *
 * 0x00000000  ZBT SSRAM1. Code and the vector table live here, because on reset a Cortex-M3
 *             always reads the initial SP and the reset vector from 0x00000000.
 * 0x20000000  ZBT SSRAM. Globals live here, we only use the first 64K,
 *             and the stack top sits at the end of that 64K, growing downwards.
 */
/* 
  As Requested in ARM, We Point the Entry for Reset_Handler
 */
ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
```

开头那段注释讲的是内存的地址，跟上一页的地图是同一件事。注释把 `0x00000000` 起的那一块叫作 ZBT SSRAM1，上一页 `info mtree` 里你见过的 `mps.ssram1` 就是它，住的是代码和向量表，原因是在 Cortex-M3 复位的时候，硬件是固定到 `0x00000000` 去读栈指针初值和复位向量的。注释把 `0x20000000` 起的那一块叫作 ZBT SSRAM，这一块住的是全局变量，咱们只用开头的 64K，栈顶放在这 64K 的末端，栈是往下长的。斜杠星号包起来的是注释，跟 C 里的写法一样，全文的注释都是这个样子。

`ENTRY(Reset_Handler)` 声明的是入口符号，它上面那三行注释说的就是这件事：按 ARM 的要求，咱们把入口指向 `Reset_Handler`。我的意思是告诉链接器，固件是从 `Reset_Handler` 这里开始执行的，链接器会把这个地址记进 ELF 文件的头部，那是给读 ELF 的工具看的。不过板子上真正决定从哪儿开始执行的，是向量表的第 1 字，讲到只漏 `.global` 的那个实验时，你会看到证据。

`MEMORY` 是地图的机器可读版，咱们给两块内存各起一个名字、一个起点和一个长度。代码区我起了 `FLASH` 这个名字，RAM 区的名字就是 `RAM`。起 `FLASH` 这个名字是为了跟真正的开发板上的叫法保持一致，那上面代码通常放在掉电不丢的 Flash 里。不过在 QEMU 的 `mps2-an385` 上，这块 `FLASH` 其实是普通内存。括号里写的是每块内存允许的操作，`r`、`w`、`x` 的意思分别是可读、可写、可执行。

内存的范围划好了以后，接下来的 `SECTIONS` 是脚本的正文，它交代的是代码、带初值的变量、没初值的变量和栈顶各自住到哪一块内存里，咱们一段一段看。

```ld
SECTIONS
{
  .text :
  {
    /* Listen up! we need to Keep the vectors even if we dont
       use it later :_ */
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
    _etext = .;
  } > FLASH
```

`.text` 段收的是代码和只读常量。我头一个放进去的是 `.vectors`，也就是启动代码里的向量表。它排在最前面是有原因的，因为复位的时候硬件固定从代码区的起点读走第 0 字和第 1 字，所以向量表非得待在那个位置上不可。行尾的 `> FLASH` 是说这个段住在 `FLASH` 那块内存里。

`KEEP` 是写给链接器看的一句话，它说的意思是这一段不参加裁剪。咱们这个工程链接的时候带着 `--gc-sections` 开关，它的意思是没有代码引用的段一律删掉，这样固件就能小一点了。向量表恰恰是没有代码引用的，因为读它的是复位硬件。所以这里要加 `KEEP`，不然开了裁剪的链接器会把向量表当成没人用的段删掉。我没有真的把 `KEEP` 删掉试过，这句是照着两个写法各自的含义说的。那个开关是搭建构建系统的时候带上的，[CMake 怎么分层](05-build-system.md)那一页会讲它。

`*(.text*)` 收的是所有的函数，`*(.rodata*)` 收的是只读常量，星号在这里是通配符的意思。段尾那两句我解释一下：`ALIGN(4)` 把位置对齐到 4 字节的边界，`_etext` 则记下代码区的末尾，那个点表示当前的位置。`_etext` 是链接器算出来的一个地址，它是个不占内存的数，下面的 `.data` 段马上要用它。

带初值的全局变量住在接下来的 `.data` 段里。这是整个脚本里我觉得最绕的一个地方，因为它有两个地址。

```ld
  .data : AT (_etext)
  {
    . = ALIGN(4);
    _sdata = .; /* Start Data Position Place of the Aligned with 4 bytes */
    *(.data*) /* And We place data here :_ */
    . = ALIGN(4);
    _edata = .; /* End Data Position Place of the Aligned with 4 bytes */
  } > RAM
  _sidata = LOADADDR(.data); /* _sidata is yje loader address locate in Flash */
```

两个地址我分开讲，你也别把它们当成一回事。运行地址说的是变量跑起来以后的住处，脚本里写的是 `> RAM`，所以它们住在 RAM 区。加载地址说的是固件文件里初值的位置，也就是这些变量的初值放在哪儿，`AT (_etext)` 说的就是这件事，初值紧跟在代码的后面，住的地方是代码区。

为什么要这么绕？你从全局变量的角度想一下就好懂了。程序运行的时候它要能改，所以得住进可以读写的 RAM。不过初值又不能放在 RAM 里，RAM 一掉电内容就没了。所以初值在固件文件里存在代码区，等启动代码跑起来了，搬运的活儿再交给它。

`_sdata`、`_edata`、`_sidata` 是三个地址标记，搬运的起点和终点，启动代码都是从它们三个的值里读来的。三个标记我是这样记的：`_sdata` 和 `_edata` 在段的开头和结尾各记一次位置，那是变量在 RAM 区里的起点和终点。`LOADADDR(.data)` 记的是加载地址，也就是初值在代码区的位置，你回头对一下就会发现，它跟 `AT` 后面写的 `_etext` 是同一个数。它们现在只是链接器算出来的三个数，搬运怎么写是启动代码的事，咱们到那儿再对着代码看。

```ld
  /* Keep the BSS */
  .bss (NOLOAD) :
  {
    . = ALIGN(4);
    _sbss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM
```

没初值的全局变量住在 `.bss` 段里。C 和 C++ 都要求这类变量读出来的值是 0，不过脚本里没有地方存这个 0，固件文件里也没有它的位置。所以这个 0 我交给启动代码来写，从 `_sbss` 到 `_ebss` 一个字一个字地填。`_sbss` 和 `_ebss` 是这段开头和结尾的两个标记，意思跟 `.data` 段里的标记一样。

段名后面括号里的 `NOLOAD` 的意思是这一段不装进固件文件，它占的只有地址。`*(COMMON)` 收的是编译器放在 `COMMON` 这一块里的全局变量，咱们这一章用不上它，你也照着写上，因为它是没初值的那一类，所以它也跟着一起被清成了 0。

最后要定的是栈顶。脚本在 `_estack` 那一行上面还有一段我写给自己看的注释，这里我就不贴了，贴出来的只有最后两行。

```ld
  _estack = ORIGIN(RAM) + LENGTH(RAM);
}
```

`_estack` 就是栈顶的地址，它的值是 RAM 区的起点加上长度，我算出来是 `0x20010000`，跟上一页 gdb 里看到的 `sp` 是同一个数。栈是从高地址往低地址长的，所以栈顶要放在 RAM 的末端。变量从 RAM 的起点往后排，而栈从末端往前长，中间剩下的地方都归它们用。

写完的脚本对不对，我拿这一章走完以后的固件看过，那一版的入口函数已经会往串口打字了，入口函数就是启动代码跳进去的那个 C++ 函数。你读到这儿还没写到入口函数，所以下面这些输出你现在做不出来，等你读到[串口与第一行 hello world](06-uart.md)那一页以后，就可以回头自己复现了。这一页后面的实验也都是拿走完以后的固件做的。`nm` 列的是固件里的符号，地址也是从低到高排的，字母表示的是符号的类型，细讲我留到下一页。后面实验表里用到的那几个字母，我到表后面再补一句，咱们这里只看地址。跟链接脚本有关的几行，我挑出来放在下面：

```bash
arm-none-eabi-nm -n build/bootflint.elf
```

```text
00000008 T Reset_Handler
00000048 T boot_strap_main
00000080 T _etext
00000080 A _sidata
20000000 B _ebss
20000000 D _edata
20000000 B _sbss
20000000 D _sdata
20010000 T _estack
```

`_etext` 和 `_sidata` 的值是同一个数，说明 `.data` 的加载地址确实紧跟在代码的后面。后面四个标记的值都是 `20000000`，因为这一章的代码里一个全局变量都没有，`.data` 和 `.bss` 都是空的，两段的开头和结尾重合在了同一个地址上。`Reset_Handler` 的地址是 `00000008`，正好是 8 个字节的向量表后面的头一个地址。`00000080` 和 `00000048` 是我这一次构建出来的数，你的可能不同。

## 我写错的地方：链接脚本里的注释

链接脚本的注释只有星号斜杠一种写法，我第一版在 `SECTIONS` 的大括号里面、`.bss` 段的上面多写了一行 `// Keep the BSS`，也就是紧跟在第 42 行 `/* Keep the BSS */` 的下面，大概是以为它跟 C 一样是认双斜线的。链接的时候链接器报的是这样一句，命令你下一页会学到，这里只看它报的错：

```bash
grep -n 'Keep the BSS' src/machine/mps2-an385/linker.ld
```

```text
42:  /* Keep the BSS */
43:  // Keep the BSS
```

```bash
arm-none-eabi-ld -T src/machine/mps2-an385/linker.ld -o build/bootflint.elf build/bootstrap.o build/main.o
```

```text
/usr/bin/arm-none-eabi-ld:src/machine/mps2-an385/linker.ld:43: syntax error
```

`grep -n` 把带着 Keep the BSS 字样的行连行号一起列了出来，第 42 行是原来的那句，第 43 行是我多写的。链接器的报错只给了行号和一句 `syntax error`，别的一个字都没提。开头的 `/usr/bin/arm-none-eabi-ld` 你不用管，它是链接器在我的开发电脑上的位置，你的电脑上可能是别的路径。把第 43 行删掉就通了，现在脚本里的注释全是星号斜杠。

## 启动代码

地址标记摆好了，接下来的活儿是启动代码，我把文件放在了 `src/arch/arm-cortex-m3/` 下面，名字用的还是 `bootstrap.s`。它是用汇编写的，比这一章里所有的 C++ 代码都跑得早，干的活儿是把 `.data` 的初值搬进 RAM、把 `.bss` 清成 0，然后就跳进入口函数了。入口函数就是你下一页要写的第一个 C++ 函数。全文我分成五块贴，每块的后面讲它在做什么。注释是英文的，里面还夹了点玩笑，我用中文把意思讲出来。

```asm
// Well, Our Journey Bootstrap from here :_
// When Machine Ask for A Reset, including the bootstrap
// PC Points to the Reset Handler, Puts by the linker

// using unified asm, im lazy to differ the syntax :)
.syntax unified
.cpu cortex-m3
.thumb
```

开头三行注释是我写给自己的开场白，意思是咱们的引导从这里开始，机器请求复位的时候，复位处理函数的地址就在 `PC` 里了，那个地址是链接器放好的。`PC` 是存着当前指令地址的寄存器。下面三行是写给汇编器看的，汇编器就是把汇编文本翻译成机器码的工具，以点开头的是伪指令，也就是写给汇编器看的指示，你要执行的指令里并没有它们。`.syntax unified` 的意思是用 ARM 汇编里比较新的那套统一写法，注释里我承认自己懒得区分语法。`.cpu cortex-m3` 交代的是目标内核 Cortex-M3。`.thumb` 交代的是后面的指令要按 Thumb 指令集来写，Cortex-M3 执行的也只有 Thumb 指令。

```asm
// This Section we specified to KEEP
// in the linker scripts
.section .vectors, "a"
// OK, place where we store at the TOP of the RAM address
// Think it as uint32_t here :)
.word _estack // uint32_t kEstack = address_of(RAM) + sizeof(RAM);
.word Reset_Handler // uint32_t Reset_Handler = AddressOfChipEntry
```

`.section` 开头的那一行把下面的内容放进 `.vectors` 段，上面两行注释说的是这一段就是链接脚本里 `KEEP` 要保的那个。后面的字母 `a` 表示的是段的属性，意思是这一段是要占内存地址的，所以链接器会给它安排位置。接下来的两个 `.word` 就是向量表的全部内容了，`.word` 的意思是在这儿放一个 4 字节的字。头一个 `.word _estack` 放的是第 0 字，它的值是栈顶，行尾的注释是我给自己写的对照，我把它想成一个 `uint32_t`。第二个 `.word Reset_Handler` 放的是第 1 字，它的值是复位处理函数的地址，注释里我管它叫芯片的入口。上一页你在 gdb 里看到的地址 0 开始的两个字，就是它们俩了。

```asm
// The two words above are the whole vector table. Everything from here on is code,
// so leave .vectors and switch into .text before the handler starts.
.section .text
// Mark the label below as a Thumb function. That is what puts bit0 = 1 into
// the address stored in the vector table. Miss it and it locks up at reset.
.thumb_func
// Export the name: ENTRY(Reset_Handler) in the linker script only sees global symbols.
.global Reset_Handler
Reset_Handler: // OK, here we get the texts
    // Step 1: Migrate the Data located in flash to the RAM
    
    // R0 stores the Start Position of .data located in flash
    ldr r0, =_sidata // uint32_t pData = kBeginAddressDataInFlash

    // R1 R2 stores the place of the data positions
    // | |========| | <- Datas, which is Aligned with 4bytes  
    /* 
        Well, We can explain this by:
        uint32_t start = kBeginAddressExpectedForDataInRAM
        uint32_t end = kEndAddressExpectedForDataInRAM
    */
    ldr r1, =_sdata
    ldr r2, =_edata

/*
    uint32_t index = start
    while(index != end) {
        *start = *pData
        pData++;
        index++;
    } 
 */
CopyBytesOfData:
    cmp r1, r2
    // If Start Is End, Then we finish the Migrations, Stop
    // And Goto Clean BSS as second Stage
    bcs CleanBssStart
    // Oh, Complex Instruction, 
    // after we load the data R0 points to to R3 Register
    // we Add R0 with 4, let R0 points to next generations
    ldr r3, [r0], #4 
    // Store Also
    str r3, [r1], #4
    b CopyBytesOfData // Finish this session
```

开头两行注释说的事情是，上面两个 `.word` 就是向量表的全部了，从这儿往后的都是代码。`Reset_Handler:` 上面的三行是三句伪指令，我第一版把它们全漏了，漏了以后固件直接死在复位上。

这三句我一句一句说。头一句 `.section .text` 管的是换段。向量表到两个 `.word` 就为止了，从 `Reset_Handler` 开始的都是代码，所以代码该住的是 `.text` 段。

第二句 `.thumb_func` 我多说两句。它说的是自己下面那个标号是个 Thumb 函数，标号就是给某个位置起的名字。汇编器算这个标号的地址时，会把最低位的那个 1 加上去，也就是上一页讲的 Thumb 位。上面两行注释说的就是这件事。

剩下那句 `.global Reset_Handler` 你对着注释读就行。它管的是导出，也就是让这个名字变成全局的符号，因为链接脚本里的 `ENTRY(Reset_Handler)` 只认全局符号。

标号 `Reset_Handler` 下面是搬 `.data` 的循环，上面那段注释里我写的是第一步，把代码区里的 `.data` 搬到 RAM。三条 `ldr` 把三个地址标记的值装进了寄存器，等号的意思是取符号的值，`_sidata` 给了 `r0`，`_sdata` 给了 `r1`，`_edata` 给了 `r2`。所以 `r0` 是读的位置，也就是初值在代码区的地址，`r1` 是写的位置，`r2` 是写到的终点。你对照上面那两段 C 风格的注释读会快一些，`start` 对应的是 `r1`，`end` 对应的是 `r2`，`pData` 对应的是 `r0`。

标号 `CopyBytesOfData:` 是循环开始的地方，咱们一句一句读。`cmp r1, r2` 是比较写的位置和终点。接着的 `bcs CleanBssStart` 我想让你停一下，它的意思是比较的结果如果是大于或等于，就跳到名为 `CleanBssStart` 的地方。所以写到了终点，循环就结束了。

没到终点的话，轮到的是 `ldr r3, [r0], #4` 这一句。它从 `r0` 指着的地方读 4 个字节放进 `r3`，你注意方括号后面的 `#4`，它的意思是读完再把 `r0` 自己往前挪 4 个字节。如果你是头一回见到这样的写法，它是值得你多看两眼的：读数据和挪地址这两件事，它一条指令就做完了。

写的样子是跟读的一样的，我就不再重复了：`str r3, [r1], #4` 把 `r3` 写到 `r1` 指着的地方，`r1` 也跟着往前挪了 4 个字节。末尾的 `b CopyBytesOfData` 是无条件跳回循环头。所以照我读下来的样子，循环每转一圈搬的就是一个字，读的和写的各往前走 4 个字节，直到 `r1` 追上了 `r2`。

```asm
CleanBssStart:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0    
ContinueClean:
    cmp r1, r2
    bcs BootStrap // Equal? We finish clean the BSS lol
    str r3, [r1], #4 // Well, Place it with 0
    b ContinueClean
```

`CleanBssStart:` 下面是清 `.bss` 的循环，它的样子跟搬运的循环几乎一样，不同的地方是它只写不读。`_sbss` 和 `_ebss` 给了 `r1` 和 `r2`，`movs r3, #0` 把 0 装进了 `r3`，然后就是 `str r3, [r1], #4` 一路把 0 写过去了，写完同样把地址往前挪了 4 个字节。`bcs BootStrap` 的意思是到了终点就跳到 `BootStrap`，行尾那句 lol 是我在开玩笑。注释里我写的 Equal 其实不太准，大于的时候也是一样的。

```asm
BootStrap:
    bl boot_strap_main // Good, Go Main, As the entry

FailedFromMain:
    b FailedFromMain // Dead here

```

`BootStrap:` 下面我只写了一句 `bl boot_strap_main`，行尾那句注释的意思是，好了，可以跳进入口函数了。`bl` 是一种会记下返回地址的跳转，跳过去的时候它会把回来的地址记下来，这样函数执行完了才知道回到哪儿。入口函数没有可以返回的地方，按理它是永远不会回来的。万一它真回来了，就会落到下面的 `FailedFromMain` 上。那一句的 `b FailedFromMain` 是跳到它自己，CPU 就在原地转圈了，明明白白地停在了一个有名字的地方。我让它停在明处，是为了出了事的时候能认出它停在了哪儿。注释里我写的是 Dead here。

## 三句伪指令各管什么

那三句为什么省不得，我是拿实验看出来的。做法是把这一章走完以后的固件拿来，一次只删掉其中的一句，另外做了一遍三句全删的。每一回我都看同样几处：目标文件里的段是什么样，固件开头的 8 个字节变成了什么，QEMU 里是什么下场。目标文件 `build/bootstrap.o` 是我手工汇编出来的，手工汇编的命令是下一页的内容，这里你只看结果。

### 三句全删

`.section .text`、`.thumb_func`、`.global Reset_Handler` 这三句我一句都没写，这就是我第一版交上来的样子。`objdump -h` 列的是目标文件里的段，我头一回看到下面的结果时愣住了：

```bash
arm-none-eabi-objdump -h build/bootstrap.o
```

```text
Idx Name          Size      VMA       LMA       File off  Algn
  0 .text         00000000  00000000  00000000  00000034  2**1
                  CONTENTS, ALLOC, LOAD, READONLY, CODE
  3 .vectors      00000048  00000000  00000000  00000034  2**2
                  CONTENTS, ALLOC, LOAD, RELOC, READONLY, DATA
```

`.text` 的大小是 0，`.vectors` 的大小却到了 `0x48` 个字节。本来向量表是只该占 8 个字节的，现在处理函数的代码全挤进了 `.vectors` 段，因为没有人告诉汇编器该换段了。链接器也提醒了我一句：

```text
/usr/bin/arm-none-eabi-ld: warning: cannot find entry symbol Reset_Handler; defaulting to 00000000
```

`Reset_Handler` 这个名字我没有导出，所以链接器找不到入口符号，ELF 头里的入口地址也就被填成了 0。固件开头的 8 个字节我贴在下面：

```bash
arm-none-eabi-objdump -s -j .text --stop-address=8 build/bootflint.elf
```

```text
build/bootflint.elf:     file format elf32-littlearm

Contents of section .text:
 0000 00000120 08000000                    ... ....        
```

第 0 字还是对的，栈顶的 `20010000` 没有变。第 1 字却变成了 `08000000`，上一页正确的样子是 `09000000`，现在最低位那个 1 没了，丢了 Thumb 位的向量就是它了。我把固件丢进 QEMU：

```bash
qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic -kernel build/bootflint.elf
```

```text
qemu: fatal: Lockup: can't escalate 3 to HardFault (current priority -1)
R12=00000000 R13=2000ffe0 R14=fffffff9 R15=42914a0a
XPSR=41000003 -Z-- T handler
```

我在串口里一个字都没等到，QEMU 报了一句 Lockup 就停下了，寄存器那几行我只贴了要紧的。按 ARM 的说法，Lockup 是内核卡死的状态，出错以后连处理出错的程序都跑不下去了。`R13` 里装的是栈指针，它离栈顶的 `20010000` 只差 `0x20`，所以我猜栈指针的初值是装对了的。`R15` 里装的是 `PC`，`42914a0a` 这个数我看着也觉得怪，它既不在代码区的范围里，也不在 RAM 区的范围里，我没往下查它是怎么来的，现象我就记在这里。

### 一次只删一句

剩下三回我一次只删一句，四回的结果我摆成了一张表，头一列写的是我删掉了哪句：

| 我删掉的句子 | 目标文件里的段 | `nm` 里的 `Reset_Handler` | 第 1 字 | ELF 头里的入口 | QEMU 里 |
|---|---|---|---|---|---|
| 三句全删 | `.text` 的大小是 0，`.vectors` 的大小是 `0x48` | 一行 `U`，一行小写的 `t` | `08000000` | `0x0` | Lockup |
| `.section .text` | `.text` 的大小是 0，`.vectors` 的大小是 `0x48` | `00000008 T` | `08000000` | `0x8` | Lockup |
| `.thumb_func` | `.text` 的大小是 `0x40`，`.vectors` 的大小是 8 | `00000008 T` | `08000000` | `0x8` | Lockup |
| `.global Reset_Handler` | `.text` 的大小是 `0x40`，`.vectors` 的大小是 8 | 一行 `U`，一行小写的 `t` | `09000000` | `0x0` | 打出了 `hello world` |

表里的数是我在自己的电脑上这一次的结果，你的工具链版本跟我的不一样的话，段的大小和入口的值就可能是不同的，第 1 字的最低位才是要看的东西。大写的 `T` 是放在代码段里的全局符号，小写的 `t` 是文件内部的局部符号，大写的 `U` 是还没定义的外部符号。

只删 `.section .text` 的那一回，`.thumb_func` 是在的，我原以为 Thumb 位能回来。结果让我失望了，段的样子跟三句全删的那回一模一样，第 1 字还是不带 1 的 `08000000`。为什么 `.thumb_func` 在 `.vectors` 段里不起作用，我没有查手册，只记下了现象：标号跟向量表留在同一个段里的时候，这个最低位就是加不上的。只补 `.thumb_func` 不换段是没用的，换段和它两个都在的时候 Thumb 位才是对的，表里最后一行就是它的证据。

只删 `.thumb_func` 的那一回，段的大小全是对的，名字也导出了，`nm` 里那一行是干干净净的大写 `T`，地址是 `00000008`。ELF 头里的入口也是对的 `0x8`。可是第 1 字还是不带 1 的 `08000000`，QEMU 里的下场跟三句全删的那回一模一样，寄存器的值我也对过了，全都是三句全删那一回贴出来的那几个数。这一回我学到的是，地址对了还不够，Thumb 位是得靠 `.thumb_func` 来加的。

只删 `.global Reset_Handler` 的那一回最有意思。8 个字节是对的，第 1 字是带着 Thumb 位的 `09000000`，跟走完以后的固件是一样的。链接器却照样提醒我找不到入口符号，ELF 头里的入口又被填成了 0，`nm` 里 `Reset_Handler` 的那一行是小写的 `t`，上面还多了一行大写的 `U`。同一个名字出现两次的怪样子我没有去细究，我在意的是 `ENTRY` 找不到它。按理说入口是 0 的固件是不该跑起来的，可是它在 QEMU 里照样打出了 `hello world`。启动 QEMU 的命令跟上面的是同一条，这回的输出是这样的：

```text
hello world
qemu-system-arm: terminating on signal 15 from pid 112 (timeout)
```

我的理解是，QEMU 加载这个 ELF 以后走的仍然是复位那一套，硬件读的是地址 0 开始的向量表，ELF 头里的入口它是没有用上的。这是我从结果倒推的，QEMU 的源码我没有读过。后一行是说我到点把 QEMU 收掉了，收它用的是 `timeout` 这个工具，它的作用是到了指定的时间就把程序收掉。固件打完字是不会自己退出的，怎么退出我留到串口与第一行 hello world 那一页讲。

那 `.global` 是不是就能省了？我不敢省。ELF 头里的入口是给工具看的，工具要是照着入口的值开始执行，跑到的就会是向量表了，那里面放的全是地址。这个后果我没有实际试过，只是照着入口的用途推的。

## 试一试：搬运循环真的在干活

咱们这一章的固件里一个全局变量都没有，`.data` 和 `.bss` 都是空的，两个循环一进去就出来了，一步都没执行就完了。我说它们是能干活的，光说是算不了数的，所以我做了个检查。我动了 `src/arch/arm-cortex-m3/main.cpp`，往里面加了两个全局变量，再让入口函数检查它们的值，值对了就打印一句话，不对就打印的是另一句。下面贴的是我加的代码。串口那几行是怎么写出来的，是串口与第一行 hello world 那一页的事，这里你不用管它。

在 `#include <cstdint>` 的下面，我加了两个全局变量：

```cpp
volatile std::uint32_t g_initialized = 0x11223344u; // lives in .data
volatile std::uint32_t g_zeroed;                    // lives in .bss
```

入口函数里原来有一个往串口发 `hello world` 的 `for` 循环，我在它前面加了一句判断，又把它的字符串换成了按条件选的：

```cpp
    const bool startup_ok = (g_initialized == 0x11223344u) && (g_zeroed == 0u);
    for (const char* p = startup_ok ? "startup ok\r\n" : "startup bad\r\n"; *p != '\0'; ++p) {
```

在我新加的两个变量里，`g_initialized` 带着的是初值 `0x11223344`，它该住的地方是 `.data` 段。`g_zeroed` 是没有初值的，它该住的地方是 `.bss` 段。那句判断的意思是说，`g_initialized` 的值必须等于它的初值，并且 `g_zeroed` 的值必须等于 0，两个条件都成立了才打印 `startup ok`。我用 CMake 构建出来的是这样，构建是照常通过的。构建的末尾会自动跑一个叫 `size` 的工具，完整的命令名是 `arm-none-eabi-size`，它统计的是固件里各个部分各占多少字节，我只贴它打出来的那两行。那两行里咱们看 `data` 和 `bss` 两列，最后一列是固件的路径，里面的 `<工程根目录>` 只是个占位，你那边看到的是自己电脑上的绝对路径：

```bash
cmake --build build
```

```text
   text	   data	    bss	    dec	    hex	filename
    184	      4	      4	    192	     c0	<工程根目录>/build/bootflint.elf
```

`data` 和 `bss` 两列从 0 变成了 4，一边正好是一个 4 字节的变量。`nm` 里我也能看到它们住在了哪儿，相关的几行是这样的：

```bash
arm-none-eabi-nm -n build/bootflint.elf
```

```text
000000b8 T _etext
000000b8 A _sidata
20000000 D g_initialized
20000000 D _sdata
20000004 D _edata
20000004 B g_zeroed
20000004 B _sbss
20000008 B _ebss
```

`g_initialized` 的地址是 `20000000`，也就是 `_sdata` 的地址，`_edata` 则是在它后面 4 个字节的地方。`g_zeroed` 的地址是 `20000004`，那是 `.bss` 的起点 `_sbss`。初值在代码区的位置，靠的是上面 `nm` 里的 `_sidata`，我这次看到的值是 `000000b8`，紧跟在 `_etext` 的后面。初值确实写进了固件文件，我用 `objdump -s` 去看 `.data` 段的内容就能看到它：

```bash
arm-none-eabi-objdump -s -j .data build/bootflint.elf
```

```text
build/bootflint.elf:     file format elf32-littlearm

Contents of section .data:
 20000000 44332211                             D3".            
```

输出左边的 `20000000` 是运行地址，也就是上面 `nm` 里 `g_initialized` 的地址。右边的 `44332211` 倒着读就是 `0x11223344`，小端的读法上一页讲过。我把它跑起来以后看到的是这样：

```bash
cmake --build build --target run
```

```text
startup ok
make[2]: *** [CMakeFiles/Makefile2:155: CMakeFiles/run.dir/all] Terminated
make[1]: *** [CMakeFiles/Makefile2:162: CMakeFiles/run.dir/rule] Terminated
make: *** [Makefile:150: run] Terminated
```

一句 `startup ok` 说明的只是两个变量的值都对得上，也就是 `g_initialized` 读到了它的初值，`g_zeroed` 读到了 0。搬运循环是真的在干活还是碰巧，我是靠反过来的对照证明的。我把 `bootstrap.s` 里搬 `.data` 的循环拿掉了。具体删的是 `CopyBytesOfData:` 标号下面的那一段，开头的那句是 `cmp r1, r2`，结尾的那句是 `b CopyBytesOfData`。标号本身我是留着的，别的我一个字没动。入口函数还是上面那个会打字的版本，构建和运行的命令我没有换，构建是照样能过的，这回我看到的是：

```bash
cmake --build build --target run
```

```text
startup bad
make[2]: *** [CMakeFiles/Makefile2:155: CMakeFiles/run.dir/all] Terminated
make[1]: *** [CMakeFiles/Makefile2:162: CMakeFiles/run.dir/rule] Terminated
make: *** [Makefile:150: run] Terminated
```

`g_initialized` 的初值还躺在代码区，搬它的循环没了，它在 RAM 里的值就不该是它的初值了，入口函数里我那句判断也就没通过。`184`、`0xb8` 这些数是我这一次构建出来的，你的可能不同。

清零那一半我没做同样的对照，因为在 QEMU 里是看不出差别的。不过真正的开发板上 RAM 上电时是什么，我没试过，所以清零循环我一直留着，我也不敢删它。

启动代码末尾要跳进的 `boot_strap_main` 现在还不存在。下一页的[第一个 C++ 函数与第一次链接](04-first-function.md)里，咱们把它的空壳写出来，然后咱们手工把汇编、编译和链接各走一遍，你会亲眼看到自己链接出来的向量表和那 8 个字节。
