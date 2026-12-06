---
title: "08 · 看懂早期内存图：程序、栈和外设寄存器各在哪"
description: "从 bootflint 的链接脚本读起，看两段地址怎样分出程序、栈和外设寄存器三个去处，再拿 QEMU 的地址表核对，并对照 RT-Thread、U-Boot 和 GRUB 各自定地址的做法。"
chapter: 2
order: 8
platform: cortex-m
difficulty: beginner
language: ld
tags:
  - linker-script
  - memory-map
  - stack
  - peripheral
---

# 看懂早期内存图：程序、栈和外设寄存器各在哪

本篇接着咱们读过的[片内启动 ROM、传统 BIOS 与 UEFI 固件怎样选下一段](07-how-firmware-picks-the-next-stage.md)往下读，那一篇停在芯片固件把处理器交出去的地方，处理器手上已经有了一个能跑代码的地址。咱们要问的是程序、栈和外设寄存器各占哪一块地址，这三样其实都排在同一张地址表上。

四个项目对着同一样东西问出了答案，问到了地址写在哪，也问到了谁定的。四个项目停在了四个提交上，bootflint 的提交是 `0e4010541b8c`，RT-Thread 的提交是 `b3e0697cd21d`，U-Boot 的提交是 `40bafcab3bea`，GRUB 的提交是 `b07cc37ca64f`。下面写的行号都是笔者对着四个提交取的，其中 bootflint 的链接脚本、启动汇编和串口驱动还没有被 git 跟踪，提交号能定位的只是仓库，管不到的还有这几个文件的版本。

四个名字得咱们再交代一遍。bootflint 是咱们自己在写的启动程序。RT-Thread 是一个开源的实时操作系统。U-Boot 属于嵌入式板子上常用的启动程序，拿它启动 Linux 内核的场合很多。GRUB 属于 PC 上常用的启动程序，它管住了启动菜单，启动操作系统内核的场合也常经过它。

四个项目笔者都没有构建，开发板上跑过的次数是零。本篇的证据是读源码，另外还加了一项 QEMU 监视器实验，笔者用 `info mtree` 和 `info qtree` 打出了模拟器给 mps2-an385 搭的地址空间。

## 起点：链接脚本把两段地址写成两个名字

处理器进到咱们的代码以后，第一件要看的事是代码和变量落在哪块存储上，这件事笔者在 bootflint 的 [`src/linker.ld`](../../../../src/linker.ld) 里读到了答案。链接脚本是告诉链接器各段放到哪个地址的描述文件，它第 11 到 15 行的 `MEMORY` 块只有五行，两段存储的起点和长度都写在了里面。

```ld
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}
```

笔者读出了两段存储。`FLASH` 的起点落在 0x00000000，长度取了 4M 字节，`rx` 的意思是可读可执行。`RAM` 的起点落在 0x20000000，长度取了 64K 字节，`rwx` 的意思是可读可写可执行。两个地址是咱们自己写进脚本的，换了板子就得改这两行。

咱们得让构建系统把链接脚本传给链接器，`CMakeLists.txt` 第 27 行的 `-T` 选项做的就是这件事。第 48 行定下的目标板是 `mps2-an385`，处理器型号传的是 `cortex-m3`。

`FLASH` 的起点为什么是 0，脚本开头的注释第 3 到 4 行给了理由，Cortex-M3 复位的时候，硬件从 0x00000000 处取走了两个字，栈指针初值和复位向量都装了进去。硬件这个动作咱们在第 06 篇里核过。`RAM` 在脚本里只占了 64K，不是这块板子的上限，QEMU 报出来的同一个区有 4M，脚本自己挑了开头的 64K，理由写在注释的第 5 到 6 行，注释里写的是全局变量住那里，栈顶设在这 64K 的末端。

## 三个去处：`.text` 留在 Flash，初值和变量分住两处

咱们原以为链接脚本只是排个顺序，打开第 17 行开始的 `SECTIONS` 块才发现，三个输出节各管各的去处。`.text` 的位置在第 19 到 26 行，节里装了 `KEEP(*(.vectors))`，还放进了 `*(.text*)` 和 `*(.rodata*)` 两样内容，末尾的 `_etext` 记下了这个节的结束地址。`KEEP` 的作用是让链接器别把没人引用的节删掉，向量表因此保住了，讲复位向量的那一篇核过这一点。接着要看的第二处是 `.data`，第 28 到 36 行的写法跟 `.text` 不一样，运行地址和装载地址分成了两个。

```ld
  .data : AT (_etext)
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM
  _sidata = LOADADDR(.data);
```

`.data` 的运行地址在 RAM 里，装载地址贴在 `.text` 的末尾，第 28 行的 `AT (_etext)` 把两者接在了一起，第 36 行的 `_sidata` 又把这个装载地址留了下来。两个地址的用途不一样，`.data` 的初值留在了 Flash 里，跑起来的时候读到 RAM 里的副本，搬运靠的是启动代码。`AT` 的来历和搬运的过程归讲 `.data` 复制的那一篇，笔者在本篇只把三个地址分开。上一段留下的疑问是把两个地址分开写，第三处要看的就是 `.bss`，第 38 行开头的括号里多了 `NOLOAD`。

```ld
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

咱们数到这里，`.bss` 前面多了 `NOLOAD`，意思是这个节只占 RAM 里的位置，不占镜像文件里的字节。`_sbss` 和 `_ebss` 标出了这段位置的两头，清零的事在启动代码里，讲 `.data` 复制和 `.bss` 清零的那一篇会读到。栈的位置写在文件末尾，用的是一句赋值，而不像前面那样另开一个输出节。

```ld
  _estack = ORIGIN(RAM) + LENGTH(RAM);
```

`_estack` 的算法是 RAM 的起点加长度，笔者按 0x20000000 加 0x10000 算，得到的值是 0x20010000，栈是从那里往下长的。这个符号在启动汇编里出现了，它的位置在 [`src/startup.S`](../../../../src/startup.S) 第 13 行。

```asm
.word _estack          /* 第 0 字:MSP 初值,由链接脚本给到 RAM 顶 */
```

`src/startup.S` 第 13 行把 `_estack` 放进了向量表第 0 字，处理器复位的时候把它装进了 `MSP`，栈指针就有了初值。笔者在启动代码里找不到算这个地址的指令，算它的是链接脚本，往表里写它的是汇编。

咱们把三个去处摆在一起看：`.text` 留在 Flash，`.data` 的初值装载期也归 Flash（运行时才读 RAM 的副本），变量分住 RAM 的低处，栈顶定在 RAM 的末端。三个去处都在链接脚本里定下来了，这里面没有硬件的事，它管的是复位时从地址 0 读走两个字。

## 外设寄存器的地址写在驱动代码里

链接脚本安排了程序和栈的地址，外设寄存器就不归它管了，笔者在 bootflint 的串口驱动里看得很清楚。外设寄存器是芯片上处理器之外那些部件的控制窗口，读写它的动作就是下命令和问状态。`src/uart.c` 第 13 到 17 行只用五行就把串口定在了地址上。

```c
#define UART0_BASE 0x40004000u

#define UART_DATA  (*(volatile uint32_t*)(UART0_BASE + 0x00))
#define UART_STATE (*(volatile uint32_t*)(UART0_BASE + 0x04))
#define UART_CTRL  (*(volatile uint32_t*)(UART0_BASE + 0x08))
```

笔者从这几行读出了三样。基地址 0x40004000 写在普通的 `#define` 里，访问三个寄存器用的偏移是 0x00、0x04、0x08，偏移和用途的对照表在文件开头注释的第 3 到 6 行。`volatile` 的意思是每次都真的去读那个地址，编译器因此不会去缓存它的值，外设寄存器的值会自己变。写出这个基地址的地方不是 `MEMORY` 块，链接器也不知道它的存在，它是编译进指令里的一个常量。所以外设地址跟程序地址不是一处定的，程序和栈归的是链接脚本，外设寄存器的地址归驱动代码，改了一边也不会动到另一边。0x40004000 落在从 0x40000000 起的外设区里，区段的划分是 ARM 手册定的，笔者在源码里只核到链接脚本和 QEMU 的内存树。

## 在 QEMU 里拿板子的地址表核对三段地址

源码里的地址是咱们写的，板子上跑起来的样子得拿另一份东西对。QEMU 11.1.3 的监视器有一条 `info mtree` 命令，它打出了模拟器给 mps2-an385 搭的地址空间，笔者按下文的命令取了一次，`info qtree` 也用了同一次会话。

```bash
printf 'info mtree\ninfo qtree\nquit\n' | qemu-system-arm -M mps2-an385 -display none -monitor stdio -S
```

咱们在下面抄的是 `info mtree` 里 `address-space: memory` 的开头一段，跟两段地址和外设区无关的设备行没有抄进来，它们的原文都留在原输出里。

```text
address-space: memory
  0000000000000000-ffffffffffffffff (prio -1, i/o): system
    0000000000000000-00000000003fffff (prio 0, ram): mps.ssram1
    0000000000400000-00000000007fffff (prio 0, ram): alias mps.ssram1_m @mps.ssram1 0000000000000000-00000000003fffff
    0000000000400000-00000000007fffff (prio -1000, i/o): zbtsmram mirror
    0000000000800000-0000000000ffffff (prio -1000, i/o): RESERVED 1
    0000000001010000-000000001fffffff (prio -1000, i/o): RESERVED 2
    0000000020000000-00000000203fffff (prio 0, ram): mps.ssram23
    0000000020400000-00000000207fffff (prio 0, ram): alias mps.ssram23_m @mps.ssram23 0000000000000000-00000000003fffff
    0000000020800000-0000000020ffffff (prio -1000, i/o): RESERVED 3
    0000000021000000-0000000021ffffff (prio 0, ram): mps.ram
    0000000021000000-0000000021ffffff (prio -1000, i/o): PSRAM
    0000000040000000-000000004000ffff (prio -1000, i/o): CMSDK APB peripheral region @0x40000000
    0000000040004000-0000000040004fff (prio 0, i/o): uart
```

笔者对出了三样。`mps.ssram1` 占了 0x00000000 到 0x003fffff，跟链接脚本的 `FLASH` 起点和长度对得上。`mps.ssram23` 也占了 0x20000000 到 0x203fffff，同样是 4M 的容量，链接脚本只用了开头的 64K，后面的 3M 多没有用上。外设区的起点是 0x40000000，第一个 `uart` 的位置跟 `src/uart.c` 里的基地址一致，读出来的都是 0x40004000。还有一处是笔者从 `info qtree` 里补的，`chardev = "serial0"` 的那个 `cmsdk-apb-uart` 设备，它的 `mmio` 是 0x40004000，接终端的就是这个串口。这一项的证据等级是在 QEMU 里观察到，别的说法都没有跑过。

## 对照 RT-Thread：起点写死，长度由构建参数传进来

咱们换一个项目看同一件事，RT-Thread 的 Blue Pill 板子给了不一样的答案。Blue Pill 是一块用 STM32F103 芯片的小开发板，它的链接脚本在提交 `b3e0697cd21d` 的 `bsp/stm32/stm32f103-blue-pill/board/linker_scripts/link.lds` 里，第 6 到 15 行写的是开头这一段。

```ld
_ROM_SIZE = DEFINED(_ROM_SIZE) ? _ROM_SIZE : 128k;
_RAM_SIZE = DEFINED(_RAM_SIZE) ? _RAM_SIZE : 20k;

MEMORY
{
    ROM (rx) : ORIGIN = 0x08000000, LENGTH = _ROM_SIZE
    RAM (rw) : ORIGIN = 0x20000000, LENGTH = _RAM_SIZE
}
ENTRY(Reset_Handler)
_system_stack_size = 0x400;
```

咱们读到的两个起点都写死了，Flash 的起点是 0x08000000，RAM 的起点是 0x20000000，长度却换成了 `_ROM_SIZE` 和 `_RAM_SIZE` 两个变量。`DEFINED(x) ? x : 默认值` 的意思是构建时传了这个符号就用传进来的数，没传的话就用 128k 和 20k。笔者读到的判断在 `rtconfig.py` 第 55 到 60 行的代码里，那段代码在 `rtconfig.h` 里找到 `SOC_STM32F103C6` 的时候，追加了 `-Wl,--defsym=_ROM_SIZE=32k,--defsym=_RAM_SIZE=10k`。Blue Pill 的 `rtconfig.h` 第 4 行写了 `SOC_STM32F103C8`，所以这个分支不走，脚本用的还是默认的 128k 和 20k。

`board/board.h` 第 21 到 28 行在 C8 的分支里写的也是 128K 和 20K，跟脚本的默认值对得上。第 30 到 36 行的 32K 和 10K 写在 `#else` 的分支里，给别的型号用的。脚本里的 128k、20k 只是脚本默认值，芯片容量得看 ST 的数据手册，这一点笔者没有核。咱们在 RT-Thread 里看到栈单开了一节，它的位置在第 96 到 103 行。

```ld
    .stack (NOLOAD) :
    {
        . = ALIGN(8);
        _sstack = .;
        . = . + _system_stack_size;
        . = ALIGN(8);
        _estack = .;
    } >RAM
```

`.stack` 排的位置在 `.data` 之后、`.bss` 之前，占了 `_system_stack_size` 个字节，它的值 0x400 写在 `link.lds` 第 15 行，换算出来的 1K 就落在这一段里。所以 RT-Thread 的 `_estack` 不是 RAM 的末尾，离末尾差了一段距离。堆的起点也不是这里，`link.lds` 第 122 行把 `__bss_end` 定在了 `.bss` 的结束处，`board/board.h` 第 47 行把它当成了 `HEAP_BEGIN`，第 50 行的 `HEAP_END` 指向了 `STM32_SRAM_END`。咱们从低地址往高地址数，排的次序是 `.data`、`.stack`、`.bss`、堆。

笔者读到串口的地址在 RT-Thread 里换了来路，`drivers/config/f1/uart_config.h` 第 24 到 32 行的 `UART1_CONFIG` 把实例指到了 `USART1`，`drivers/drv_usart.c` 第 69 到 70 行又把它放进了实例表。`USART1` 的地址值来自 ST 的 CMSIS 设备头文件，它是由 `stm32f1xx_hal.h` 一层层包含进来的。笔者的工作副本里 `bsp/stm32/libraries/HAL_Drivers/CMSIS/` 下只有 `Include`，少了一个 `Device` 目录，所以 `USART1` 展开成哪个地址，笔者没有核到。

## 对照 U-Boot：初始栈顶从配置来，早期堆和全局数据从栈顶往下切

咱们在 `arch/arm/lib/crt0.S` 第 103 到 114 行里看到的，是初始栈顶装好的过程，这一段 `_main` 开头的汇编定下了后面 C 代码能用的栈。

```asm
#if CONFIG_IS_ENABLED(HAVE_INIT_STACK)
	ldr	r0, =CONFIG_VAL(STACK)
#else
	ldr	r0, =(SYS_INIT_SP_ADDR)
#endif
	bic	r0, r0, #7	/* 8-byte alignment for ABI compliance */
	mov	sp, r0
	bl	board_init_f_alloc_reserve
	mov	sp, r0
	/* set up gd here, outside any C code */
	mov	r9, r0
	bl	board_init_f_init_reserve
```

汇编要读的宏是 `SYS_INIT_SP_ADDR`，`HAVE_INIT_STACK` 没开的时候就取了它，低 3 位清成了 0，再对齐到 8 字节的边界，装进了 `sp`。接着调用了 `board_init_f_alloc_reserve`，把返回的更低的地址装回了 `sp`，还放进了 `r9`，ARM 上 `r9` 存的是全局数据指针 `gd`。笔者把这几行对着 `crt0.S` 核过一遍。咱们看到这个宏的来源有三条，`include/system-constants.h` 第 13 到 22 行按配置挑出了其中一条。

```c
#ifdef CONFIG_HAS_CUSTOM_SYS_INIT_SP_ADDR
#define SYS_INIT_SP_ADDR	CONFIG_CUSTOM_SYS_INIT_SP_ADDR
```

板子开了 `HAS_CUSTOM_SYS_INIT_SP_ADDR` 的时候，地址就是 defconfig 里写的 `CUSTOM_SYS_INIT_SP_ADDR`，`configs/stm32f746-disco_defconfig` 第 6 到 7 行的值就是 0x20050000，`configs/qemu_arm_defconfig` 第 6 行写的是 0x40200000。MIPS 走了另一条，算的是 `CFG_SYS_SDRAM_BASE + CFG_SYS_INIT_SP_OFFSET`。其余的板子走了最后一种，地址等于早期内存的末尾减去全局数据的大小，这个大小由 `lib/asm-offsets.c` 第 23 到 24 行的代码在构建时算出来。笔者核到的算法是 `CFG_SYS_INIT_RAM_ADDR` 加上 `CFG_SYS_INIT_RAM_SIZE` 再减去 `GENERATED_GBL_DATA_SIZE`，取得的结果按 `sizeof(struct global_data)` 向上对齐到 16。

`Kconfig` 第 276 到 278 行只写了这个选项的类型和依赖，第 279 到 283 行给五个平台补了 `default`，TFABOOT 用的就是 `TEXT_BASE`。咱们把栈顶定下来以后，剩下的活归 `common/init/board_init.c` 第 81 到 93 行的函数。

```c
ulong board_init_f_alloc_reserve(ulong top)
{
	/* Reserve early malloc arena */
#ifndef CFG_MALLOC_F_ADDR
#if CONFIG_IS_ENABLED(SYS_MALLOC_F)
	top -= CONFIG_VAL(SYS_MALLOC_F_LEN);
#endif
#endif
	/* LAST : reserve GD (rounded up to a multiple of 16 bytes) */
	top = rounddown(top-sizeof(struct global_data), 16);

	return top;
}
```

函数收到了栈顶地址，开头就减掉了 `SYS_MALLOC_F_LEN`，减掉的那一段留给早期堆用，也就是搬迁以前一小块能分配的空间，只有在 `CFG_MALLOC_F_ADDR` 没有定义、`SYS_MALLOC_F` 开着的时候才减。接着减掉了 `sizeof(struct global_data)`，再向下对齐到 16 的边界，返回的地址是 `gd` 的起点。咱们从栈顶往下数，排的是栈、早期堆、`gd`。`board_init_f_init_reserve` 把返回值当作 `gd` 清了零，第 157 到 158 行把 `base` 加上对齐后的 `gd` 大小，第 167 行把早期堆的起点记进了 `gd->malloc_base`。`SYS_MALLOC_F` 第 287 行的默认值跟着 `DM` 走，开了 `DM` 就默认开它。`SYS_MALLOC_F_LEN` 第 298 到 308 行按架构给了 `default`，值的范围是从 0x400 到 0x10000，没列到的板子用第 309 行的 0x2000。

U-Boot 自己的文档 `doc/develop/init.rst` 第 40 到 48 行把内存图写成了四条。`board_init_f` 阶段的栈在 SRAM 里，全局数据是能用的，`.bss` 这个时候还用不了，所以只能用栈上的变量和 `gd`。第 72 到 75 行交代了 `.bss` 清零的时机，那是在 `board_init_f` 之后的事情，完整的一份 U-Boot 搬到内存顶部运行的时候。笔者看到的早期内存图只撑到 `board_init_f` 结束，搬家以后的图归讲重定位的那一篇。

## 走不通的时候：忙等、`hang()` 和讨不到的页

bootflint 这一路上留了一个等的地方，[`src/uart.c`](../../../../src/uart.c) 第 27 到 33 行的 `uart_putc` 每次写 `DATA` 以前都要看一眼 `STATE`，为的是确认 bit0 不是 1。bit0 为 1 的时候，发送缓冲还是满的，函数就停在了 `while` 里。注释第 29 到 30 行写的是 QEMU 的模型写完 `DATA` 当场就把字节取走，所以这个循环在仿真里一次也不转，笔者在 QEMU 里也就观察不到卡住的样子。

笔者看到 U-Boot 在 `board_init_f` 走完以后留了一条保护，`common/board_f.c` 第 1100 到 1104 行在非 ARM、非 sandbox、非 `EFI_APP`、非 `X86_64`、非 `ARC` 的构建里才调 `hang()`，`lib/hang.c` 第 23 到 35 行的函数打出 `### ERROR ### Please RESET the board ###`，接着用 `for (;;)` 停在了那里。这个时候栈还是在 SRAM 里的，前面画的早期内存图还算数，处理器不往下走了，能做的事就是复位。

笔者读到 GRUB 走的路失败点更靠前，它向固件要的是页，要不到的时候就没有堆可用。固件返回的状态不是 `GRUB_EFI_SUCCESS` 的时候，`grub-core/kern/efi/mm.c` 第 143 到 147 行记了一条 `out of memory`，返回的是 `NULL`。请求的地址超过 `GRUB_EFI_MAX_USABLE_ADDRESS` 的时候，第 128 到 139 行报了 `invalid memory address`。上层 `add_memory_regions`（`grub-core/kern/efi/mm.c` 第 492 行起）体内第 523 到 526 行再报了一条，它写的是 `Memory starting at %p (%u pages) marked as free, but EFI would not allocate`，最后 `grub_efi_mm_init` 第 663 行的 `grub_fatal` 把启动停住了。

## 终点：GRUB 把地址交给固件

咱们看到 GRUB 是跑在 UEFI（统一可扩展固件接口、主板上的那一段程序）上面的，它不写死 RAM 的地址，用的是向固件要来的页。

```c
  b = grub_efi_system_table->boot_services;
  status = b->allocate_pages (alloctype, memtype, pages, &address);
  if (status != GRUB_EFI_SUCCESS)
    {
      grub_error (GRUB_ERR_OUT_OF_MEMORY, N_("out of memory"));
      return NULL;
    }
```

`grub_efi_allocate_pages_real` 从系统表里取到了 `boot_services`，这一点笔者核过。第 142 行调用了固件的 `allocate_pages`，固件把分到的地址写回 `address`，GRUB 拿到的就是这个值。地址超过上限或者固件拒绝的时候，函数返回了 `NULL`，上一节写的就是这个失败。堆也是这么来的，`grub_efi_mm_init` 要的是 `DEFAULT_HEAP_SIZE`，第 42 行给的值是 0x2000000，换算过来的大小是 32M。

```c
void
grub_efi_mm_init (void)
{
  if (grub_efi_mm_add_regions (DEFAULT_HEAP_SIZE, GRUB_MM_ADD_REGION_NONE) != GRUB_ERR_NONE)
    grub_fatal ("%s", grub_errmsg);
  grub_mm_add_region_fn = grub_efi_mm_add_regions;
}
```

笔者读到 `grub_efi_mm_add_regions`（第 579 行）它头一步向固件要一块放得下两份内存图的页空间（页数按 `MEMORY_MAP_SIZE` 折算），`grub_efi_get_memory_map` 第 600 行要来了整张图，`filter_memory_map` 第 454 到 469 行只留 `GRUB_EFI_CONVENTIONAL_MEMORY` 并且不低于 1M 的那些段，`add_memory_regions` 第 520 到 522 行用 `GRUB_EFI_ALLOCATE_ADDRESS` 对每一段再要了一次，要到就交给第 528 行的 `grub_mm_init_region`。`grub_efi_init` 在控制台之后调用了它，笔者核到的文件是 `grub-core/kern/efi/init.c`，调用的位置在第 103 到 106 行，四个 EFI 平台的 `grub_machine_init` 都调了 `grub_efi_init`。

三种定地址的做法到齐了，bootflint 和 RT-Thread 把地址写在链接脚本里，U-Boot 用的是 Kconfig 加上构建期算出来的值，GRUB 走的是运行时向固件要的路。三路的对照就到这里，往下咱们把它们各自接到的东西分开看。bootflint 这一路做的事情只是读地址，留下的是 `_estack`、`_sdata`、`_edata`、`_sidata`、`_sbss`、`_ebss` 六个符号，讲 `.data` 复制和讲汇编进 C 函数的那两篇会读到。U-Boot 这一路装了 `sp`、`r9` 和 `gd`，`board_init_f` 因此就可以调起来了，搬家的那一步在讲重定位的那一篇。GRUB 这一路留下了能用的堆，接着往下走的是 `grub_efi_init`。

## 证据等级与待验证项

本篇的证据等级是只看了源码，四个项目笔者都没有构建，开发板上跑过的次数是零。笔者另做的一项实验是 QEMU 监视器实验，它的等级是在 QEMU 里观察到的，量的是 `mps2-an385` 的内存树和 QEMU 自己的设备信息树（别和第 19 篇讲的设备树混淆），笔者的 QEMU 版本是 11.1.3。

- Cortex-M3 的区段划分出自 ARMv7-M 架构参考手册，`src/linker.ld` 第 3 到 4 行的注释只提了一句，那是注释，不参与执行，笔者核到的地址值来自链接脚本和 QEMU 的内存树。
- STM32F103 的 Flash 从 0x08000000 起、SRAM 从 0x20000000 起，出处是 ST 的 RM0008 参考手册，本篇只核到链接脚本写了这两个数。
- 链接脚本里的 128k 和 20k 只是脚本默认值，芯片容量出自 ST 的数据手册，笔者没有核。
- `USART1` 的基地址出自 ST 的 CMSIS 设备头文件，这个工作副本里没有那个目录，地址值笔者没有核到。
- UEFI 的 `allocate_pages`、`get_memory_map` 各参数的含义和 `GRUB_EFI_CONVENTIONAL_MEMORY` 的定义出自 UEFI 规范，本篇只核到 GRUB 怎么调它们。
- 定义 `CFG_SYS_INIT_RAM_ADDR` 和 `CFG_SYS_INIT_RAM_SIZE` 的板子头文件是哪一个，定义 `CFG_MALLOC_F_ADDR` 的板子有哪些，笔者都没有查。
- `GENERATED_GBL_DATA_SIZE` 怎样从 `lib/asm-offsets.c` 的 `DEFINE` 变成链接时能用的常量，笔者没有核到，`scripts/` 下没有找到对应的 Makefile。
- `GRUB_EFI_MAX_USABLE_ADDRESS` 在 32 位和 64 位上的值是多少，笔者没有查。
- GRUB 自己在 EFI 上的栈在哪里，笔者没有走到，`grub_efi_init` 被调的时候栈已经由固件给的入口代码设好了。

下一编咱们读编三，它的题目是从汇编入口到 C 与 C++，接手的头一个问题是栈从哪一刻起真的可用、进 C 函数要满足哪几样条件，这些内容的具体细节在[汇编怎样进第一个 C 函数：栈何时可用，调用要满足什么条件](../03-from-asm-to-c-and-cpp/09-entering-the-first-c-function.md)的那一篇里，咱们从 `bl main` 那一行接着读。
