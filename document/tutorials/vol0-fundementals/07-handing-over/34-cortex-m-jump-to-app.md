---
title: "34 · Cortex-M 怎样切换向量表和栈，再进入应用的启动代码"
description: "跟着 MCUboot 的 `do_boot` 看 MSP、VTOR 与跳转三步怎么摆，再跟 RT-Thread 的启动汇编看应用怎么接住，读完能说出向量表的两字在两边怎么对上。"
chapter: 7
order: 34
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - cortex-m
  - rt-thread
  - vtor
---

# Cortex-M 怎样切换向量表和栈，再进入应用的启动代码

上一篇咱们停在[交接约定从哪里查：寄存器、执行权限、地址映射与内存归属](33-handover-contracts.md)的那一篇里，MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，它的 `do_boot` 在那边只报了位置与行号，跳转内部的机制留给了本篇，所以咱们就从这些行号接着往下走，把 MSP（主栈指针）与 VTOR（管向量表基址的寄存器）是怎么改的，控制权又是怎么递的讲开。

本篇假设咱们会 C 的基本语法，讲过的 `.data` 复制与 `.bss` 清零咱们还要再见一次，汇编咱们用到的只是取数与跳转几条，读 `Reset_Handler` 的时候笔者会把每一步摆开讲，不要求咱们写过启动汇编。手边要有的还是两个工作副本，行号全部对着各自工作副本的提交。

咱们本篇读两条腿。MCUboot 腿取的提交是 `e78d55046bc3`，跳转的本体在它的 Zephyr 移植层里，而 Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面，最后跳到应用的那一步由移植层做，移植层是留给各平台自己写的那一层。RT-Thread 是一个开源的实时操作系统（RTOS），腿上的提交是 `b3e0697cd21d`，咱们看它的启动代码怎么接住 MCUboot 递过来的控制权。证据的话笔者照实说，本篇只看了源码，构建与运行咱们都没有做过。

## 向量表两字怎么换成栈与跳转目标

跳转的起点咱们在上一篇见过了，`boot_go` 把选中的镜像装进 `boot_rsp` 回给移植层，移植层带着回答进了 `do_boot`（`boot/zephyr/arch/arm.c` 第 68 行）。它的开头声明了一份向量表结构，向量表就是硬件取初始栈指针与第一条指令地址的地方，Cortex-M 的变体只有两个字，咱们贴出来看。

```c
struct arm_vector_table {
#if defined(CONFIG_CPU_CORTEX_M)
	uint32_t msp;
	uint32_t reset;
#else
	uint32_t reset;
	uint32_t undef_instruction;
	uint32_t svc;
	uint32_t abort_prefetch;
	uint32_t abort_data;
	uint32_t reserved;
	uint32_t irq;
	uint32_t fiq;
#endif
};
```

两字的分工源码注释自己讲明了（第 78 到 82 行），写的是镜像开头就是 ARM 向量表，初始栈指针与复位向量是挨着的，咱们照全册的数法从 0 起头，第 0 字放的是 `msp`，第 1 字放的是 `reset`，后文的叫法就定为第 0 字与第 1 字。Cortex-A 与 Cortex-R 的变体（后文简称 A 类与 R 类）是八个字的完整表（第 56 到 64 行），本篇就不展开了。

`vt` 指针声明成了静态（第 70 到 73 行），注释里写了缘故，因为跳以前栈指针是要被改掉的，所以它得住静态区，放在栈上的话，改完栈指针就找不到它了。镜像地址的算法两路二选一，咱们分开看，`MCUBOOT_RAM_LOAD` 开着的时候取装载地址加头长（第 85 行），默认的一路算 flash 基址加槽偏移加头长（第 97 到 99 行），`flash_device_base` 拿不到基址的话就走 `FIH_PANIC`（第 91 到 95 行），它是 MCUboot 抗故障注入那套记号里的故意挂死。

跳以前的清理咱们按顺序数。系统定时器能停的就停掉（第 102 到 104 行），USB 的 CDC（虚拟串口一类的设备）与 DFU（固件升级一类的设备）各关一遍，防的是它们在跳转跟前生出中断（第 106 到 125 行）。

咱们看核心的清理，它跟着 `CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 的开关走，默认是开着的，没开的核退成一句 `irq_lock()` 把中断锁住（第 150 到 152 行）。

开关开了才轮到全套的活儿，咱们挨着数，中断关了并确认一遍（第 127 行），开着 `CONFIG_BOOT_DISABLE_CACHES` 的时候指令缓存与数据缓存刷了再关（第 129 到 135 行），MPU（内存保护单元）的配置清掉（第 137 到 139 行），带栈限界寄存器的核把 `PSPLIM` 与 `MSPLIM` 也归了零（第 141 到 148 行），应用拿到的核就接近复位后的形状。

向量表与栈指针的交接代码占第 154 到 177 行，咱们把它贴出来。

```c
#ifdef CONFIG_BOOT_INTR_VEC_RELOC
#if defined(CONFIG_SW_VECTOR_RELAY)
	_vector_table_pointer = vt;
#ifdef CONFIG_CPU_CORTEX_M_HAS_VTOR
	SCB->VTOR = (uint32_t)__vector_relay_table;
#endif
#elif defined(CONFIG_CPU_CORTEX_M_HAS_VTOR)
	SCB->VTOR = (uint32_t)vt;
#endif /* CONFIG_SW_VECTOR_RELAY */
#else /* CONFIG_BOOT_INTR_VEC_RELOC */
#if defined(CONFIG_CPU_CORTEX_M_HAS_VTOR) && defined(CONFIG_SW_VECTOR_RELAY)
	_vector_table_pointer = _vector_start;
	SCB->VTOR = (uint32_t)__vector_relay_table;
#endif
#endif /* CONFIG_BOOT_INTR_VEC_RELOC */

#ifdef CONFIG_CPU_CORTEX_M
	__set_MSP(vt->msp);
#endif

#if CONFIG_MCUBOOT_CLEANUP_ARM_CORE
#ifdef CONFIG_CPU_CORTEX_M
	__set_CONTROL(0x00); /* application will configures core on its own */
	__ISB();
```

咱们把这段分开看，VTOR 的写法按 `CONFIG_BOOT_INTR_VEC_RELOC` 分岔（第 154 到 168 行），开着的时候 `SCB->VTOR` 指到应用的向量表，带软件中继的核改挂中继表，软件中继（`CONFIG_SW_VECTOR_RELAY`）按惯例的说法是给没有 VTOR 的核准备的软件代转，配置的本体在 Zephyr 的仓库里，本仓能看到的只有引用，没开的话原表就不动。MSP 这边第 171 行把 `vt->msp` 的值装进了栈指针，这一步是由 `CONFIG_CPU_CORTEX_M` 门着的，门的是编译期的核型，没有别的运行时开关管它，应用侧的栈从这儿起换成应用自己的了。CONTROL 的清零在第 176 行，注释的意思是核心的配置交给应用自己做。

最后的跳转有两形，默认的一形咱们贴出来（第 224 到 237 行）。

```c
#else

#ifdef CONFIG_CPU_CORTEX_M
	((void (*)(void))vt->reset)();
#else
	/* Some ARM CPUs like the Cortex-R5 can run in thumb mode but reset into ARM
	 * mode (depending on a CPU signal configurations). To do the switch into ARM
	 * mode, if needed, an explicit branch with exchange instruction set
	 * instruction is needed
	 */
	__asm__("bx %0\n" : : "r" (&vt->reset));
#endif

#endif
```

咱们把两形分开看，默认的一形是第 227 行的函数指针调用，`((void (*)(void))vt->reset)()` 把控制权递给了第 1 字的值，也就是应用的复位处理，按设计它是不返回的。`CONFIG_MCUBOOT_CLEANUP_RAM` 开着的时候换另一形（第 196 到 223 行），内联汇编把选中的 SRAM 区域清零，r0 里装的是 `vt->reset`，清完了从第 218 行的 `bx r0` 跳出去。R 类的变体要用 `bx` 换指令集（第 228 到 235 行），位置本篇就报到这儿了。

管着清理与向量表的开关都写在 `boot/zephyr/Kconfig` 里，咱们把两个默认值贴出来看。

```kconfig
config MCUBOOT_CLEANUP_ARM_CORE
	bool "Perform core cleanup before chain-load the application"
	depends on CPU_CORTEX_M || ARMV7_R
	default y
	help
	  This option instructs MCUboot to perform a clean-up of a set of
	  architecture core HW registers before jumping to the application
	  firmware. The clean-up sets these registers to their warm-reset
	  values as specified by the architecture.
```

```kconfig
config BOOT_INTR_VEC_RELOC
	bool "Relocate the interrupt vector to the application"
	depends on SW_VECTOR_RELAY || CPU_CORTEX_M_HAS_VTOR
	help
	  Relocate the interrupt vector to the application before it is started.
	  Select this option if application requires vector relocation,
	  but it doesn't relocate vector in its reset handler.
```

`CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 的默认值是 y（`boot/zephyr/Kconfig` 第 528 到 536 行），帮助文本把意图说明了，清的是核心寄存器，恢复到架构规定的暖复位值，暖复位指的是复位完成后寄存器的那组默认状态。`CONFIG_BOOT_INTR_VEC_RELOC` 依赖带 VTOR 的核或者软件中继（同文件第 1185 行），帮助文本把适用场景讲明了：应用要求向量重定位，而自己没在复位处理里搬表的时候（同文件第 1186 到 1189 行），这一项咱们就要打开。没开它的时候 MCUboot 不搬 VTOR，表的事就归应用的复位处理管，咱们到 RT-Thread 的 `SystemInit` 里就能看到接手的例子。

## 五家移植层各自的跳法

Zephyr 的移植层把 MSP 与 VTOR 都亲手摆了，别的移植层各有各的形状，MCUboot 是按操作系统分端口的，端口说的就是移植层在每一家平台上的实例，每个端口一份 `do_boot` 或者等价的函数，咱们把五家对照着过一遍。

头一家咱们看 cypress 的移植层，它对应的芯片是 Cypress 家的 PSoC 6，跑 MCUboot 的核是 CM0+，干活的应用核是 CM4，`do_boot` 的位置是 `boot/cypress/MCUBootApp/main.c` 的第 63 到 78 行。栈与表的活儿它都不干，算出来的只是镜像的起始地址（第 67 行），等串口把日志发完了，`hw_deinit()` 撤了硬件，然后把地址交给 `Cy_SysEnableCM4`（第 77 行）让 CM4 起来，CM0+ 自己留在第 159 行起的 `while (1)` 里。

CM4 在 MCUboot 干活期间是压着的，第 92 到 104 行的注释把缘故讲给了咱们，有的 PSoC 6 器件上电就把 CM4 默认使能了，而 flash 写入要求 CM4 禁用或者跑着有效应用，所以写 flash 以前 `Cy_SysDisableCM4()` 把它按住。镜像验过以后主流程还初始化了看门狗（第 149 行），注释写明喂狗的责任移交给了用户应用，喂不到的话就复位，走换版的回退，也就是回到还能用的旧版（第 144 到 148 行），都办完了才进 `do_boot`（第 150 行）。

nuttx 的移植层给的是 NuttX（一个开源的实时操作系统），跳转外包了出去，`do_boot` 的位置在 `boot/nuttx/main.c` 的第 47 到 71 行，它把槽偏移换算成 flash 区的编号，把区打开了拿路径（第 56 到 59 行），路径与头长填进的是 `boardioc_boot_info_s`（第 61 到 62 行），然后一句 `boardctl(BOARDIOC_BOOT_IMAGE, &info)`（第 66 行）把装载的活儿交了出去，接活的是 NuttX 内核的板级接口。MSP 与 VTOR 的实际写法在 NuttX 内核那一侧，仓库不在咱们的工作副本里，笔者核不到，这里就只到调用为止了。

mbed 的移植层给的是 Arm 家的 mbed-os，咱们看的时候更省事，交接的块在 `boot/mbed/mcuboot_main.cpp` 的第 75 到 92 行里，`boot_go` 成功以后把镜像的起始地址算出来，日志多打了一个换行，注释说明了缘故，因为跳的时候 `mbed_start_application()` 把栈毁了，多出的换行是给 trace 刷盘留的时间（第 84 到 87 行），然后一句 `mbed_start_application(address)`（第 91 行）就把交接办完了。失败的分支干脆，它连死循环都不设的，`exit(rc)` 直接把进程退掉了（第 77 到 80 行）。

mynewt 的移植层给的是 Apache 家的 Mynewt 物联网操作系统，调用点的位置是 `boot/mynewt/src/main.c` 的第 250 到 268 行，`boot_go` 成功了以后把回答换算成绝对地址，`hal_bsp_deinit()` 把板级交还了，`hal_system_start` 拿着镜像的起始地址跳出去（第 263 到 264 行），`BOOT_CUSTOM_START` 开着的时候换 `boot_custom_start` 来办（第 259 到 260 行）。`hal_system_start` 的本体在 mynewt-core 仓库里，本仓全树只有 `boot/mynewt/syscfg.yml` 第 29 行的说明加上调用点本身，栈与表怎么办笔者核不到，咱们只能写到调用约定为止，入口的约定与 Zephyr 端口是一致的，镜像开头就是向量表的布局。

espressif 的移植层给的是乐鑫的 ESP32 系列芯片，`do_boot` 的位置在 `boot/espressif/main.c` 的第 94 到 107 行，最终调的是 `start_cpu0_image`（第 106 行），本体在 `boot/espressif/port/esp_loader.c` 的第 169 行，位置笔者核到了，函数体咱们没有采，Xtensa 是乐鑫部分型号所用的指令集架构，走不了向量表的路子，交接形状本篇就不展开了。

Zephyr 的其余非 M 类端口也各有一份 `do_boot`，ARC 是 Synopsys 家的处理器架构，定义落在 `boot/zephyr/arch/xtensa.c` 的第 47 行，`boot/zephyr/arch/esp32.c` 的第 40 行，`boot/zephyr/arch/arc.c` 的第 27 行，`boot/zephyr/arch/riscv.c` 的第 26 行，`boot/zephyr/arch/default.c` 里剩的是个桩，每个端口一套交接的形状，咱们知道有这件事就够了。

## 跳进去落在哪，应用的启动代码怎么接

落点咱们换到 RT-Thread 这一边，全册的参考板是 Blue Pill，一块用 STM32F103 芯片的小开发板，它的启动汇编与 `system_stm32f1xx.c` 由 RT-Thread 的 `env` 工具下载的 STM32Cube 包提供，不过工作副本里没有，所以对照改用仓内自带完整 GCC 启动链的 `bsp/airm2m/air32f103/`，AIR32F103 是 STM32F103 的兼容芯片，算 Blue Pill 的近亲，机制是相同的，路径换了一条。

启动汇编住在 `bsp/airm2m/air32f103/libraries/Startup/gcc/` 的目录里，里头的文件是 `startup_air32f10x.s`，向量表与复位处理的原文都在里头，咱们把向量表的头部贴出来（第 130 到 152 行）。

```asm
  .section .isr_vector,"a",%progbits
  .type g_pfnVectors, %object
  .size g_pfnVectors, .-g_pfnVectors


g_pfnVectors:

  .word _estack
  .word Reset_Handler
  .word NMI_Handler
  .word HardFault_Handler
  .word MemManage_Handler
  .word BusFault_Handler
  .word UsageFault_Handler
  .word 0
  .word 0
  .word 0
  .word 0
  .word SVC_Handler
  .word DebugMon_Handler
  .word 0
  .word PendSV_Handler
  .word SysTick_Handler
```

咱们对着第 135 行的 `g_pfnVectors` 看表，第 0 字放的是 `_estack`（第 137 行），那是链接脚本给的栈顶，第 1 字放的是 `Reset_Handler`（第 138 行），MCUboot 摆的两字与这两字逐位对上了，`vt->msp` 接的就是 `_estack` 的值，`vt->reset` 接的就是 `Reset_Handler` 的地址。

复位处理 `Reset_Handler` 是从第 36 行起的，做的是启动代码的常规三步，启动代码说的是比 `main` 开跑得还早的那一小段，头两步是把 `.data` 的初值从 flash 复制到 SRAM（第 39 到 53 行），跟着把 `.bss` 清了零（第 55 到 67 行），细讲的版本在[启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](../03-from-asm-to-c-and-cpp/11-data-copy-and-bss-zero.md)的那一篇里，咱们在 air32f103 的启动汇编里把两个循环又见了一次。

第三步落的是三个调用（第 101 到 108 行），咱们贴出来。

```asm
/* Call the clock system intitialization function.*/
    bl  SystemInit
/* Call static constructors */
    bl __libc_init_array
/* Call the application's entry point.*/
  bl entry
  bx lr
.size Reset_Handler, .-Reset_Handler
```

第 102 行的 `SystemInit` 把时钟配好，它的展开在下一段，第 104 行的 `__libc_init_array` 跑 C 与 C++ 的全局构造，细节在讲 C++ 全局对象的那一篇里，第 106 行的 `bl entry` 落到 RT-Thread 的入口上。中间第 68 到 99 行的厂商寄存器序列咱们跳过没讲，注释里能看到的只有 `unlock` 与 `lock` 两个词，用途咱们核不到，就不猜了。末尾的 `bx lr` 与 `.size` 咱们也交代一下，按惯例的说法，复位处理是不回来的，`bx lr` 摆的是返回的形状，`.size` 给汇编器报的是函数的长度。

## SystemInit 把时钟与 VTOR 接回来

时钟与向量表的收尾在厂商库的 `SystemInit` 里，文件是 `bsp/airm2m/air32f103/libraries/AIR32F10xLib/src/` 下的 `system_air32f10x.c`，注释与本体占的是第 204 到 269 行，注释自述了它只在复位以后用一次（第 208 行）。开关宏 `VECT_TAB_SRAM` 与偏移宏 `VECT_TAB_OFFSET` 的声明落在第 125 到 129 行，赋值的部分占第 264 到 268 行，咱们把收尾的原文贴出来。

```c
#if defined (air32f10x_HD) || (defined air32f10x_XL) || (defined air32f10x_HD_VL)
  #ifdef DATA_IN_ExtSRAM
    SystemInit_ExtMemCtl();
  #endif /* DATA_IN_ExtSRAM */
#endif

  /* Configure the System clock frequency, HCLK, PCLK2 and PCLK1 prescalers */
  /* Configure the Flash Latency cycles and enable prefetch buffer */
  SetSysClock();

#ifdef VECT_TAB_SRAM
  SCB->VTOR = SRAM_BASE | VECT_TAB_OFFSET; /* Vector Table Relocation in Internal SRAM. */
#else
  SCB->VTOR = FLASH_BASE | VECT_TAB_OFFSET; /* Vector Table Relocation in Internal FLASH. */
#endif
}
```

贴出的这块是本体的后半，块开头的外部 SRAM 条件是给大容量型号用的（第 254 到 258 行），前半把 RCC（这颗芯片管时钟的控制器）的配置恢复到复位默认（第 214 到 252 行），然后 `SetSysClock()` 把主频配到了目标值（第 262 行），本体咱们没有逐行采，细节就不展开了。

VTOR 的两个分支咱们分开看，定义了 `VECT_TAB_SRAM` 就指 `SRAM_BASE | VECT_TAB_OFFSET`，默认的分支指 `FLASH_BASE | VECT_TAB_OFFSET`，第 267 行的写法是无条件的，`VECT_TAB_OFFSET` 固定的值是 `0x0`（第 128 行），两个分支都没算镜像的装载地址，`SystemInit` 并不知道镜像是被谁跳进来的。

这跟 MCUboot 那边的开关是两面，`CONFIG_BOOT_INTR_VEC_RELOC` 没开的时候 MCUboot 不搬表，应用的 `SystemInit` 在这里自己写了 VTOR，两边都对准了同一张表就相安无事，对不准的场景咱们放到走不通的那一段里讲。

## entry 把控制权递进 RT-Thread

启动代码的末尾接到 RT-Thread 的入口上，`Reset_Handler` 第 106 行的 `bl entry` 落在 `src/components.c` 的 `entry`（第 163 到 170 行的 GNUC 分支），咱们把原文贴出来。

```c
#elif defined(__GNUC__)
/* Add -eentry to arm-none-eabi-gcc argument */
int entry(void)
{
    rtthread_startup();
    return 0;
}
#endif
```

`entry` 干的事只有一件，做的是把 `rtthread_startup()` 调起来（第 167 行），GNUC 下的入口符号靠链接选项 `-eentry` 指过来（第 164 行的注释）。三种编译器各有各的入口包装，咱们也把 ARMCC 的 `$Sub$$main` 与 IAR 的 `__low_level_init` 找到了，占的是第 145 到 162 行一带，机制是一样的。`rtthread_startup` 之后的路是建线程，为的是把头一个线程跑起来，线程按本册的叫法是 RT-Thread 里的执行单元，剩下的路归下一篇走了，本篇的交接就到这儿。

## 走不通的几处

笔者把失败的路也走了一遍，nuttx 的装载交给内核办，内核侧办砸了的时候 `boardctl(BOARDIOC_BOOT_IMAGE, &info)` 返回非 `OK`（内核的仓库不在咱们的工作副本里），`boot/nuttx/main.c` 第 66 到 70 行打出 `Failed to load application image!` 以后就进了 `FIH_PANIC`，MCUboot 挂死了，跳的动作没有发生。

咱们再看 cypress 的板子，镜像全不可用的话，`FIH_CALL(boot_go, ...)` 给回的值偏离了 `FIH_SUCCESS`，两个记号都是前面交代过的抗故障注入那套里的，`FIH_CALL` 是带校验的调用，`FIH_SUCCESS` 是它的成功值，第 153 到 156 行打出的是 `MCUBoot Bootloader found none of bootable images`，`do_boot` 就进不去了，CM0+ 落进第 159 行起的 `while (1)`，CM4 就保持禁用了，系统停在 CM0+ 的死循环里。

咱们把镜像在外部 flash 的板子也看一眼，`CY_BOOT_USE_EXTERNAL_FLASH` 开着而 `qspi_init_sfdp` 没成功（返回值不是 `CY_SMIF_SUCCESS`）的话，第 127 到 135 行打出的是 `External Memory initialization w/ SFDP FAILED`，第 136 行的条件过不去，验镜像的整个块都跳过了，结尾还是同款的死循环，只是日志不同而已。

咱们再看 Zephyr 端口，它还给不返回的约定留了兜底，跳转的目标真的返回了（应用复位处理异常返回一类）的话，`boot/zephyr/main.c` 第 483 行的 `do_boot(&rsp)` 之后跟着的是第 485 到 489 行，状态回调报的是 `MCUBOOT_STATUS_BOOT_FAILED`，打印完 `Never should get here` 就进死循环了。

应用侧也有走不准的时候，应用要是被装到 `FLASH_BASE` 以外的位置执行，而 `SystemInit` 还是同一份，宏倒是没改，第 264 到 268 行的两个分支只认 `SRAM_BASE`（要手动定义 `VECT_TAB_SRAM`）与 `FLASH_BASE` 的写法，拼上的偏移固定为 `0x0`，没有按装载地址算的分支，VTOR 就被写成了 `FLASH_BASE`。写到这儿都是核到的事实，表错位以后中断取表跟着错的说法是机制推理，笔者没有运行证据，后果咱们按推定来写。

## 终点与交接

两条腿的终点咱们并排放着看，MCUboot 腿走到 `boot/zephyr/arch/arm.c` 第 227 行的跳转（`CONFIG_MCUBOOT_CLEANUP_RAM` 开着时是第 218 行的内联汇编），控制权进了应用的复位处理。RT-Thread 腿走到 `startup_air32f10x.s` 第 106 行的 `bl entry`，进了 `src/components.c` 第 165 行的 `entry`，`rtthread_startup()` 从这里开始跑了。

交接的时候 MCUboot 腿改的东西咱们数过了，把第 0 字的值装进了 MSP（第 171 行），按配置把 VTOR 指到应用的表或者中继表（第 154 到 168 行），跳前清掉了定时器与 USB，中断与缓存也关了，MPU 的配置与栈限界也归了零（第 102 到 152 行），末了把控制权递给了第 1 字的值（第 227 行）。应用侧的启动代码接住以后干的是常规的活，`.data` 的初值复制了（第 39 到 53 行），`.bss` 清了零（第 55 到 67 行），`SystemInit` 把时钟归了默认再配到目标主频，VTOR 也写回了 `FLASH_BASE`（第 264 到 268 行），末了从 `startup_air32f10x.s` 第 106 行进到 `components.c` 第 165 行的 `entry`。

证据的等级咱们照实说，本篇只看了源码，构建与运行咱们都没有做过，MSP 与 VTOR 改写后的实际表现与内联汇编清 SRAM 的效果，都停在静态代码的层面。向量表两字的架构出处是 ARM 的手册，仓库不在咱们手里，原文笔者没有核对过，站得住的依据是源码注释与两字布局本身。核不到的本体还有几处，`mbed_start_application` 的本体在 mbed-os 仓库，`boardctl` 的后端在 NuttX 内核，`Cy_SysEnableCM4` 的本体在 Cypress 的 PDL 库，`hal_system_start` 的本体在 mynewt-core，咱们都只写到调用为止，这些就是本篇留下的待验证项。

再往后的事咱们挪到[RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了](35-rtos-first-task.md)的那一篇里，调度器是怎么起来的，头一个线程是怎么真的开跑的，FreeRTOS 是一个开源的实时操作系统内核，它的 `xPortStartScheduler` 又怎么当对照，行号咱们从 `rtthread_startup()` 这一调接着数。
