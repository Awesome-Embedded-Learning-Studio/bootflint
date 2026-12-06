---
title: "19 · 板级代码和设备树：启动程序怎么知道板上有什么"
description: "从 RT-Thread 的板级宏表读到 U-Boot 的设备树扫描，看两个启动程序各自怎么弄清板上有什么，绑定为什么只建结构不碰硬件。"
chapter: 4
order: 19
platform: rt-thread
difficulty: intermediate
language: c
tags:
  - device-tree
  - driver-model
  - rt-thread
  - u-boot
---

# 板级代码和设备树：启动程序怎么知道板上有什么

本篇假设咱们会 C 的基本语法，也读过同一编前面的篇目，手边要有 RT-Thread 的提交 `b3e0697cd21d`，和 U-Boot 的提交 `40bafcab3bea`，各自取了工作副本。上一篇咱们读的是[从总线到启动介质：跟一次 SD/eMMC 或 SPI Flash 初始化](18-sd-emmc-spi-flash-init.md)的那一篇里，MMC 设备在绑定（把驱动和设备对上号）的阶段就建了起来，依据是描述板上有什么硬件的设备树（device tree），这个话头咱们在本篇接着走完。本篇只看了源码，构建笔者没有做，QEMU 与真正的开发板也没有跑过，下面的话全部来自读源码。

两条路咱们各跟一条。RT-Thread 是开源的实时操作系统，它的答案是板级代码，宏的定义写着板上有什么，设备按字符串的名字登记进对象表（RT-Thread 按名字索引设备、线程等对象的机制），咱们跟的是它的 Blue Pill 板级包（一块用 STM32F103 芯片的小开发板），板级包的目录在 `bsp/stm32/stm32f103-blue-pill/`，工作副本取的提交是 `b3e0697cd21d`。U-Boot 是嵌入式板子上常用的启动程序（bootloader），它的答案是设备树，固件带着一份编译好的树（编译产物叫 dtb），扫描的入口是 `dm_scan_fdt`，它本身做的是薄包装的活，对号的差事落在 `dm_scan_fdt_node` 里，认领靠的则是 `lists_bind_fdt`，咱们沿用讲启动介质那一篇的同一块板，也就是 `configs/rock_defconfig` 对应的 Rockchip RK3188 Radxa Rock 板，工作副本取的提交是 `40bafcab3bea`。文中的行号对着各自的提交，读者核代码的时候用得上。两条路的终点相同，板上有什么进了内存里的数据结构，寄存器层面只动了时钟使能，USART1 自身的寄存器没碰，这就是本篇的主线。

## 起点：复位交给板级初始化的位置，两边各有入口

RT-Thread 一侧的起点在 `src/components.c`，咱们跟着复位走进去。Cortex-M 的复位代码、工具链 C 库的入口 `__main`、C 运行时（编译工具链自带的一小段代码）的初始化走完以后，处理器进入的是第 239 行起的 `rtthread_startup`，它把中断关了，第 249 行调用的就是 `rt_hw_board_init`。函数里的注释提醒板级初始化要做堆，Blue Pill 的实现确实在里面做了，咱们下一节核。这一行往下就是分界了，向量表的就位、数据段的复制、BSS 的清零，都在这一行以前跟着芯片内核走完了，这一行起咱们才轮到“这块板有什么”的问题。U-Boot 一侧的入口有两个，都在初始化的序列里，咱们把它们对出来。重定位以前的那个是 `common/board_f.c` 第 861 行的 `initf_dm`，它传给 `dm_init_and_scan` 的实参是真，只绑带预重定位标记的设备，因为控制台的串口要在外部 DRAM（内存颗粒）带起来以前就能用。重定位以后的那个是 `common/board_r.c` 第 255 行的 `initr_dm`，实参传的是假，绑的是全量，笔者把它的原文贴在这里，占了第 255 到 273 行。

```c
static int initr_dm(void)
{
	int ret;

	oftree_reset();

	/* Drop the pre-reloc driver model and start a new one */
	gd->dm_root = NULL;
#ifdef CONFIG_TIMER
	gd->timer = NULL;
#endif
	bootstage_start(BOOTSTAGE_ID_ACCUM_DM_R, "dm_r");
	ret = dm_init_and_scan(false);
	bootstage_accum(BOOTSTAGE_ID_ACCUM_DM_R);
	if (ret)
		return ret;

	return dm_autoprobe();
}
```

咱们从上往下读。`oftree_reset` 把上一轮留下的树引用作废（第 259 行），`gd->dm_root = NULL`（第 262 行）把重定位以前的设备模型扔掉，因为设备结构里存着地址，地址跟着镜像搬家一起作废，模型的重建就不可避免了。真正的活是第 267 行的 `dm_init_and_scan(false)`，实参传的假表示全量绑定。收尾的 `dm_autoprobe` 只探测带 `DM_FLAG_PROBE_AFTER_BIND` 标志的设备（`drivers/core/root.c` 第 311 行），其余的设备等第一次使用时再探测，探测（真正去碰硬件、让设备可用）这件事是下一篇的主线。三个入口的差别是实参和使用场合的两层，咱们把实参的来龙去脉对了一遍。`initf_dm`（`common/board_f.c` 第 861 行）管的是重定位以前的活，传的实参是真，不过它手里还有一道 `SKIP_EARLY_DM` 的分支，这个开关开着的话，扫描就整个不跑了，只建一个空的设备模型，串口的绑定挪到后面再补上，开关没开的时候，扫描的实参才是真，第 876 行的调用就是 `dm_init_and_scan(true)`，这一轮绑的只有带 bootph 标记的设备，或者是带 `DM_FLAG_PRE_RELOC` 标志的，bootph 是设备树里标着哪一阶段就要用的属性。SPL 的入口是第三个（U-Boot 分两级的板子上，被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot），`common/spl/spl.c` 第 526 行传的实参是 `!CONFIG_IS_ENABLED(OF_PLATDATA)`。这块板的 SPL 开着 `CONFIG_SPL_OF_PLATDATA`（设备树在编译期展开成 C 结构的机制），传进去的实参就是假，配合 `drivers/core/root.c` 第 379 行的分支，扫描在 SPL 里就整个不跑了，设备的来源换成了编译期的表。两个名字的关系咱们顺带交代，`CONFIG_SPL_OF_PLATDATA` 是 SPL 侧的开关，`CONFIG_OF_PLATDATA_INST` 管的是展开出来的实例表，后者在 proper 侧是没开的，到了 SPL 里它是开着的，第 379 行的闸看的就是它。完整的 U-Boot 下文叫 U-Boot proper，`dm_scan_fdt` 的路径只在它里面跑。

## RT-Thread 一侧的答案：宏表写着板上有什么

板级包（RT-Thread 的 `bsp/` 下一板一份的目录，装的是 Kconfig、板级初始化和引脚配置）对“板上有什么”的回答，写成了一串宏的清单，咱们对着它念。`board/Kconfig`（第 59 到 76 行）用 Kconfig（内核社区那套配置选项的描述格式）列出可选项，`BSP_USING_GPIO` 默认是开的，还顺带把 `RT_USING_PIN` 选上了，`BSP_USING_UART1` 的默认值也是开，menuconfig（跑配置菜单的工具）跑完以后，结果写进了 `rtconfig.h`。笔者把结果文件的第 417 到 434 行贴在这里。

```c
#define SOC_FAMILY_STM32
#define SOC_SERIES_STM32F1

/* Hardware Drivers Config */

/* Onboard Peripheral Drivers */

#define BSP_USING_USB_TO_USART
/* end of Onboard Peripheral Drivers */

/* On-chip Peripheral Drivers */

#define BSP_USING_GPIO
#define BSP_USING_UART
#define BSP_STM32_UART_V1_TX_TIMEOUT 2000
#define BSP_USING_UART1
#define BSP_UART1_RX_USING_DMA
/* end of On-chip Peripheral Drivers */
```

咱们对着贴出来的宏把结果念一遍。片上的开关是 GPIO（第 429 行的 `BSP_USING_GPIO`）、UART（第 430 行的 `BSP_USING_UART`）、UART1（第 432 行的 `BSP_USING_UART1`）和 UART1 的接收 DMA（第 433 行的 `BSP_UART1_RX_USING_DMA`），四项全部是开的。清单里还有一项板载的 `BSP_USING_USB_TO_USART`（板上的 USB 转串口），默认值也是开的。配置落在了 `rtconfig.h` 里，menuconfig 再跑一遍就把它重写了，驱动代码里的 `#ifdef` 看的都是这里的宏。与登记直接相关的开关也在同一份 `rtconfig.h` 里，咱们把它们也点出来。`RT_USING_DEVICE`（第 105 行）打开的是设备框架，`RT_USING_SERIAL` 加 `RT_USING_SERIAL_V1`（第 150、151 行）管的是串口驱动，芯片型号选了 `SOC_STM32F103C8`，它的定义在第 4 行。另外三个开关咱们后面的小节都要碰到，它们的行号在这里一并摆出来，`RT_USING_CONSOLE`（第 106 行）与 `RT_CONSOLE_DEVICE_NAME "uart1"`（第 108 行）把控制台的名字定了下来，`RT_USING_COMPONENTS_INIT`（第 123 行）撑起的是自动初始化框架，`RT_USING_HEAP`（第 103 行）给堆留了地盘。设备树一侧的对照在这里就能给出，`RT_USING_DM`、`RT_USING_BUILTIN_FDT`、`RT_USING_OFW`、`RT_USING_DEVICE_OPS` 中的任何一个，笔者在 `rtconfig.h` 里都没有找到，它们对应的是 RT-Thread 自己的设备模型与设备树支持。也就是说 Blue Pill 没走设备树的路子，设备的登记靠的是板级代码，这个对照咱们到 U-Boot 一侧反着看一遍。宏的清单之外，板级包还有两条最基础的回答，答的都是“板上有什么”，咱们也把位置核了。时钟给多快的答案写在 `board/board.c` 的 `SystemClock_Config` 里，它让外部高速晶振起了振，预分频取的是 1，锁相环的倍频取的是 9，8 兆赫的晶振得到 72 兆赫的系统时钟（第 23 到 29 行），配置失败的出路是 `Error_Handler`。内存到哪为止的答案写在 `board/board.h` 第 21 到 37 行，`SOC_STM32F103C8` 命中的是 128 千字节 Flash 加 20 千字节 SRAM 的一支，SRAM 的顶在 0x20005000，另一支是 32 千字节加 10 千字节的小容量芯片。堆的终点 `HEAP_END` 用的就是 SRAM 的顶（第 50 行），起点的链接符号由编译器决定，GCC 下用的是 `__bss_end`（第 41 到 48 行）。

## 登记的扳机：rt_hw_board_init 的四件事

咱们凭直觉会把 `rt_hw_board_init` 放进板级包里，笔者核了文件，它其实不在那里。板级包的 `board/board.c` 全文只有 `SystemClock_Config` 一个函数，是个 54 行的文件，通用的实现住在 `bsp/stm32/libraries/HAL_Drivers/drv_common.c` 第 191 行，写成了弱符号（没人给出更强的实现时就用它，别的文件可以覆盖）。实现的出处是 RT-Thread 的提交 `b3e0697cd21d`，在 `drv_common.c` 的第 191 到 253 行，咱们贴它的后半（第 231 到 253 行），中间的第 214 到 229 行是 `RT_USING_BUILTIN_FDT` 下的设备树支持，Blue Pill 没定义对应的宏，整段就不编译了，笔者用转述带过。

```c
#if defined(RT_USING_PIN) && !defined(RT_USING_DM)
    rt_hw_pin_init();
#endif

#ifdef RT_USING_SERIAL
    rt_hw_usart_init();
#endif

#if defined(RT_USING_CONSOLE) && defined(RT_USING_DEVICE)
    /* Set the shell console output device */
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif

#if defined(RT_USING_CONSOLE) && defined(RT_USING_NANO)
    extern void rt_hw_console_init(void);
    rt_hw_console_init();
#endif

#ifdef RT_USING_COMPONENTS_INIT
    /* Board underlying hardware initialization */
    rt_components_board_init();
#endif
}
```

贴出的这段以前是前半，笔者转述在这里。`HAL_Init`（第 204 行）跑的是 HAL 库自己的初始化，`SystemClock_Config`（第 207 行）把系统时钟配了起来，它的内容来自板级包，咱们上一节看过。第 211 行的 `rt_system_heap_init` 把堆立了起来，起点用的是链接符号 `__bss_end`，终点定在 SRAM 的顶上。前半开头还有两组缓存的宏（`BSP_SCB_ENABLE_I_CACHE` 与 `BSP_SCB_ENABLE_D_CACHE`），Blue Pill 的配置里没定义，而且 Cortex-M3 上本来也没有这两级缓存。后半咱们对着宏开关读，`RT_USING_PIN` 开而 `RT_USING_DM` 没定义，所以 `rt_hw_pin_init`（第 232 行）编译了进去，pin 设备的登记就在这里面。`RT_USING_SERIAL` 是开着的，`rt_hw_usart_init`（第 236 行）也编译了进去，UART1 的登记同样在里面。`RT_USING_NANO` 在配置里是没有的，nano 控制台的分支也就不编译了。控制台与自动初始化的处理咱们各自交代一句。`RT_USING_CONSOLE` 与 `RT_USING_DEVICE` 都是开着的，控制台就定向到了 `RT_CONSOLE_DEVICE_NAME`，宏展开以后的值是 `"uart1"`（第 241 行），`rt_console_set_device` 的实现住在 `src/kservice.c` 第 193 行。最后的 `rt_components_board_init`（第 251 行）是自动初始化框架的入口，这一步的实情咱们放到登记的小节里交代。咱们对照着看，U-Boot 在同样的位置做的是扫树配驱动，两边在这一步回答的也是同一个问题，问的是板上有什么、各自交给谁来管。

## UART1 和 pin：一张编译期的表，一个全芯片的名字

UART1 的登记从一张表来。`uart_config[]` 数组（`drv_usart.c` 第 68 到 96 行）按 `BSP_USING_UARTx` 宏逐项展开对应的配置，宏把名字、寄存器实例和中断号拼成了表里的一项，这块板的表里只有 UART1 一项，数组的长度也就成了 1，`uart_obj`（第 98 行）的长度跟着数组走。注册的循环出自 RT-Thread 的提交 `b3e0697cd21d`，咱们把它贴在这里，位置是同一文件里 `rt_hw_usart_init`（第 1205 行起）的第 1212 到 1223 行，编译它靠的是 `RT_USING_SERIAL`、`RT_USING_SERIAL_V1` 与 `BSP_USING_UART1` 这三组宏。

```c
    for (rt_size_t i = 0; i < sizeof(uart_obj) / sizeof(struct stm32_uart); i++)
    {
        /* init UART object */
        uart_obj[i].config = &uart_config[i];
        uart_obj[i].serial.ops = &stm32_uart_ops;
        uart_obj[i].serial.config = config;

        /* register UART device */
        result = rt_hw_serial_register(&uart_obj[i].serial, uart_obj[i].config->name,
                                       RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_INT_TX | uart_obj[i].uart_dma_flag, NULL);
        RT_ASSERT(result == RT_EOK);
    }
```

循环以前的准备咱们补两句。第 1210 行的 `stm32_uart_get_dma_config` 因为 `BSP_UART1_RX_USING_DMA` 开着，把 `RT_DEVICE_FLAG_DMA_RX` 并进了标志，它的定义在第 916 到 930 行。操作表 `stm32_uart_ops` 的定义在第 1197 到 1203 行，五项的名字是 configure、control、putc、getc，最后的一项是 dma_transmit。循环体干的是挂接，配置表的地址、操作表、默认的串口参数都挂到了对象上，挂好了再交给 `rt_hw_serial_register`。哪几个 UART 编译进来的名单完全由宏决定，运行期没有任何发现的动作，这一点咱们记着。pin 的登记形状不同，咱们单说。`rt_hw_pin_init`（`drv_gpio.c` 第 759 到 825 行）把 HAL 头文件里有的每个 GPIO 端口时钟宏逐个检查，宏有定义的就把时钟开了，F103C8 上实际生效的是 GPIOA 到 GPIOC。收尾的注册在第 824 行，`rt_device_pin_register("pin", &_stm32_pin_ops, RT_NULL)` 注册的是全芯片共用的一个 pin 设备，引脚号的换算靠 `GET_PIN(端口, 序号)` 这个宏，`applications/main.c` 第 20 行的 `LED0_PIN` 就是一个现成的用例。注册的返回值直接往上传，`rt_hw_board_init` 拿到以后倒是也不检查，这点咱们记下，走不通的小节还会回来。

## 名字进对象表：注册落到框架，打开那一刻才碰寄存器

串口设备的注册中间隔着的一层咱们铺开来看。`rt_hw_serial_register`（`components/drivers/serial/dev_serial.c` 第 1519 到 1549 行）把 `struct rt_serial_device` 的头当成 `struct rt_device` 用（第 1530 行，C 里常见的嵌套复用），设备类型标成了字符设备，这块板的配置没开 `RT_USING_DEVICE_OPS`，六个操作函数逐字段填进了设备结构（第 1539 到 1544 行），然后交到了 `rt_device_register` 手里。`rt_device_register`（`components/drivers/core/device.c` 的第 67 到 80 行）要过两道检查，咱们把这两道也认了认，一道是空指针的检查，另一道是重名的检查（第 71 到 75 行），同名设备的第二次注册直接失败。检查过了，第 77 行的 `rt_object_init` 把设备挂进内核的对象表，从此 `rt_device_find` 按名字就能查到 `uart1` 了。对象表是登记的落点，名字是设备在框架里的唯一标识，框架里没有父子层级也没有总线的概念。

自动初始化的框架咱们也要交代，因为它的存在容易让人误会登记的方式。`rt_components_board_init`（`src/components.c` 第 91 到 110 行）扫的是 board 区间，`INIT_EXPORT` 宏（`include/rtdef.h` 第 183 到 185 行）把函数指针放进名为 `.rti_fn.<级别>` 的段里，链接脚本用 `SORT` 把它们按段名排成了一串（`link.lds` 第 47 到 49 行），首尾的哨兵定义在第 68 到 78 行。这块板的实情是区间为空，编译进固件的驱动文件（`drv_common.c`、`drv_dma.c`、`drv_gpio.c`、`drv_usart.c`、`board.c`、`main.c`）里没有任何 `INIT_BOARD_EXPORT`（把初始化函数登记进 board 区间的宏），笔者对着文件核过，编译的清单来自两个 `SConscript`。所以这个循环从哨兵走到哨兵，循环体是一次都没进过的，设备的登记发生在前面的显式调用里。登记与就绪的分界咱们看一眼。注册阶段只挂了结构，第一次有人打开 `uart1` 的时候，`rt_device_open` 才走到 `rt_device_init`（`device.c` 的第 186 行起），第 197 行调的是 `device_init`，然后 `rt_serial_init`（`dev_serial.c` 的第 745 到 764 行）把 configure 调了起来（第 761 行），波特率与时钟的配置发生在那里面。引脚与时钟的落地在 HAL 一侧的回调里，出处是 CubeMX 生成的 `stm32f1xx_hal_msp.c` 第 401 到 430 行，USART1 与 GPIOA 的时钟在这里打开，PA9 配成了复用推挽，PA10 配成了上拉输入。HAL 库是在线下载的包（`rtconfig.h` 第 293 行的 `PKG_USING_STM32F1_HAL_DRIVER`），包的源码不在工作副本里，HAL 内部的调用点在哪一行，笔者没核到，咱们写到这里为止。所以板上有 UART1 这个事实，注册时只进了对象表，硬件层面的动作到打开那一刻才发生。

## U-Boot 一侧：根设备立起来，扫描才有起点

U-Boot 的扫描从一个根设备开始，咱们顺着 `dm_init_and_scan`（`drivers/core/root.c` 第 370 到 395 行）看。它做的第一步是 `dm_init`（第 108 到 129 行的后半），一个名字叫 `root_driver` 的占位结构经 `device_bind_by_name` 绑成了整棵树里唯一没有设备树来源的设备，拿到 `ofnode_root()` 当自己的节点（第 120 行），马上被探测了一次（第 121 行）。根设备的探测没有什么硬件动作，它只是树的挂点。`ofnode` 是驱动模型里指向树中节点的统一句柄，咱们把它也认一认。这块板的配置没开 `CONFIG_OF_LIVE`，`ofnode_root()` 走的是 flat 分支（`include/dm/ofnode.h` 的第 326 到 327 行写的是 `node.of_offset = 0`），也就是说全程按偏移读 FDT（设备树编译产物在内存里的形态），展开成运行期树的走法，咱们这块配置没有选它。根节点在数据里对应的就是偏移 0，代码里对应咱们刚说的根设备，后面的节点都是从它的子节点一层层挂出来的。第二步 `dm_scan` 的次序是固定的，咱们顺着数。`dm_scan_plat`（编译期的表，第 349 行）跑完是 `OF_REAL`（它开着的时候固件才真去读树）打开时的 `dm_extended_scan`（第 356 行），收尾的 `dm_scan_other` 是个弱符号的空函数（第 363 行）。`OF_PLATDATA_INST` 的闸在第 379 行，咱们这块板的配置没开它，宏的名字是 `CONFIG_OF_PLATDATA_INST`，扫描就正常跑了，而 SPL 里它开着，咱们在起点对过的假实参就是从这里来的。`dm_scan_fdt` 的路径只在完整的 U-Boot（下文叫 U-Boot proper）里跑，跑它的就是预重定位与重定位后的两个入口。

这块板的配置来历咱们也交代一下，因为 defconfig 里找不到两个开关的行，`CONFIG_DM` 是驱动模型的总开关，`CONFIG_OF_CONTROL` 管的是用设备树取板级信息。两个开关是 SoC 级选中的，`arch/arm/Kconfig` 的 `ARCH_ROCKCHIP` 块里写着 `select DM`（第 2133 行）、`select OF_CONTROL`（第 2136 行）与 `select SPL_DM if SPL`（第 2137 行），第 2138 行的 `select SYS_MALLOC_F` 保证了早期堆的内存。defconfig 里同样没有 `CONFIG_OF_LIVE` 的行，咱们在 `arch/arm/mach-rockchip/Kconfig` 第 76 到 97 行的 RK3188 块里只找到 `imply OF_UPSTREAM`（表示设备树改从上游内核树取的配置选择），所以 live tree 也就没选上。树的数据从哪来也要有交代，咱们把查找的次序摆出来。`fdtdec_setup`（`lib/fdtdec.c` 第 1838 行起）按固定的次序找，bloblist（前一级留在内存里给后一级的数据记录）里有就用（第 1850 到 1857 行），没有就从第 1874 行起认定 dtb 跟在镜像的末尾。SPL 到 U-Boot proper 的树传递走哪条，defconfig 里没有 `CONFIG_BLOBLIST` 的行，笔者没核到，这个话头咱们不展开。

末尾假设的依据咱们也核了。`fdt_find_separate`（`lib/fdtdec.c` 第 1296 到 1298 行）在 U-Boot proper 里认的是 `_end` 符号，链接脚本把它定义在镜像的结尾（`arch/arm/cpu/u-boot.lds` 第 170 行），SPL 认的是 BSS 的末尾。defconfig 第 14 行写了 `CONFIG_DEFAULT_DEVICE_TREE="rockchip/rk3188-radxarock"`，构建侧由 `dts/Makefile` 的第 8 行把它接了进去。主 dts 的下落咱们也查过。dts 是设备树的源文件，编完了才成为 dtb，RK3188 的主 dts 不在这个工作副本里，`OF_UPSTREAM` 的取材来自上游内核树，`dts/upstream/src/arm32/` 下笔者没有找到 rk3188 的文件。本地有的是 U-Boot 自己的覆盖层，后缀 dtsi 的文件是设备树源码的分片，靠的是主 dts 把它们收进去编译，`arch/arm/dts/` 下的几个 `-u-boot.dtsi` 就是这类，板上节点的 compatible（节点用来声明身份的标准字符串）值从这里引不出来，正文涉及的节点以覆盖层为限。

## 逐层扫：每个使能的节点问一次谁认领

扫描的本体咱们贴出来，出处是 U-Boot 的提交 `40bafcab3bea`，在 `drivers/core/root.c` 的第 209 到 224 行，配置开的是 `CONFIG_OF_REAL`，它管的是固件真去读设备树的部分，函数的名字是 `dm_scan_fdt_node`，它头上的函数声明与 for 的起头在第 195 到 207 行，第 208 行的空行笔者略过了。

```c
		if (!ofnode_is_enabled(node)) {
			pr_debug("   - ignoring disabled device\n");
			continue;
		}
		err = lists_bind_fdt(parent, node, NULL, NULL, pre_reloc_only);
		if (err && !ret) {
			ret = err;
			dm_warn("%s: ret=%d\n", node_name, ret);
		}
	}

	if (ret)
		dm_warn("Some drivers failed to bind\n");

	return ret;
}
```

咱们把循环的形状说清。外层的 for 从父节点的头一个子节点起头，往后挪位置的活是 `ofnode_next_subnode` 干的，咱们扫到的只是直接子节点，它是不递归的，深层的节点靠总线的钩子补扫，补扫的专门交代在后面的一节里。每个节点过的检查有两道，节点的有效性是一道，`ofnode_is_enabled`（`drivers/core/ofnode.c` 第 718 到 726 行）读的是 `status` 属性，下一节咱们细看。过了检查的交给 `lists_bind_fdt`，最早的错误码被存进了 `ret`，扫描继续了下去（第 214 到 217 行），扫完的时候，咱们要是发现有错，能看到的就只有一行报错，写的是 “Some drivers failed to bind”。`dm_scan_fdt`（`root.c` 第 232 到 235 行）是它的薄包装，传进去的父节点固定是根，咱们再往下看 `dm_extended_scan`（第 246 到 273 行）多做的四路，按路径把 `/chosen`、`/clocks`、`/firmware`、`/reserved-memory` 四个节点各扫了一遍子节点，路径的名字写死在第 246 到 260 行的数组里，跑它们的循环在第 262 到 273 行。源码里的注释说明的是原因，这些节点自己其实往往不是设备，但是它们的子节点可能是。任何一路失败就直接返回了，后面的不等。深层节点的补扫靠的是 simple-bus，咱们把它的链路也对出来。compatible 为 `simple-bus` 或 `simple-mfd` 的节点被 `lists_bind_fdt` 绑到 `simple_bus` 驱动上，`drivers/core/simple-bus.c` 第 60 到 73 行是两者的对号表，绑成的下一刻 uclass（同一类设备的接口表）的 `post_bind` 被调了起来，落到的就是 `simple_bus_post_bind`（第 25 到 58 行）。它把 `ranges` 属性读了出来，存进的是平台数据，地址翻译用的就是刚存下的记录，然后第 56 行的 `dm_scan_fdt_dev(dev)` 又对总线的子节点跑了一遍同一套扫描，这一手在 `root.c` 的第 226 到 230 行。递归就是这么成立的，每层 simple-bus 被绑定时自动补扫自己的子节点，程序里没有任何显式的深度控制。SPL 的情形咱们也要说清，`OF_PLATDATA` 开着的时候 `simple_bus_post_bind` 第一行就返回 0（`simple-bus.c` 第 27 到 28 行），因为 SPL 的设备不从树里来，递归在它那里就不会发生了，这块板的 `CONFIG_SPL_SIMPLE_BUS` 也没开（`rock_defconfig` 第 48 行），等于双重的不编译，U-Boot proper 里的递归倒是全开的。

## 对号与建结构：compatible 对驱动表，命中只挂链

对号的规则集中在 `lists_bind_fdt`（`drivers/core/lists.c`）里，咱们把它的形状摆开。函数取节点的 `compatible` 属性（第 218 到 221 行），没有这个属性的节点不算错，被静默跳过了。往下的循环是双层的，外层的循环按 compatible 字符串逐个试，同一个节点带的 compatible 可以不止一个，排序按的是列表里的次序，每次步进的长度是串长加一，内层扫全量的驱动表，没有 `of_match`（驱动侧的比对表）的驱动就直接跳过了。单个 compatible 与单张表的比对由 `driver_check_compatible`（第 181 到 197 行）做，比对用的是逐项 `strcmp`，命中的把表项地址带回来。命中以后怎么绑，笔者把尾段也贴在这里，出处是 U-Boot 的提交 `40bafcab3bea`，在 `drivers/core/lists.c` 的第 265 到 289 行，配置开的是 `CONFIG_OF_REAL`。

```c
			ret = device_bind_with_driver_data(parent, entry, name,
							   id ? id->data : 0, node,
							   &dev);
			if (!drv && ret == -ENODEV) {
				log_debug("   - Driver '%s' refuses to bind\n", entry->name);
				continue;
			}
			if (ret) {
				dm_warn("Error binding driver '%s': %d\n", entry->name,
					ret);
				return log_msg_ret("bind", ret);
			}

			if (devp)
				*devp = dev;

			return 0;
		}
	}

	if (ret != -ENODEV)
		log_debug("No match for node '%s'\n", name);

	return 0;
}
```

命中的走向咱们逐段念。贴出的这段以前还有预重定位的闸（第 257 到 263 行），`pre_reloc_only` 为真的时候，节点没有 bootph 标记且驱动没有 `DM_FLAG_PRE_RELOC` 标志的就静默返回 0，重定位后的 `initr_dm` 那一路传的是假，闸直接就失效了。然后是贴出段头上的 `device_bind_with_driver_data`（第 265 行），`of_match` 表项的 `data` 字段（常放板型编号）作为驱动数据传了下去。绑定失败的走向分两类，一类是驱动自己拒收的，返回的是 `-ENODEV`，比如探到了硬件不对，这一类的处理是继续试下一个驱动，其他错误（uclass 缺失、内存不够）是当场返回的。两层循环都走完了还是没人认领的话，打出来的只有一条 debug 日志，返回的是 0（第 285 到 288 行）。绑定阶段的容错是宽的，代价是设备会悄悄地缺失，走不通的小节里咱们对着它看。绑定落地的动作在 `device_bind_common` 里，笔者把核心段贴在这里，出处是 U-Boot 的提交 `40bafcab3bea`，在 `drivers/core/device.c` 的第 59 到 80 行，配置开的是 `CONFIG_DM`。

```c
	ret = uclass_get(drv->id, &uc);
	if (ret) {
		dm_warn("Missing uclass for driver %s\n", drv->name);
		return ret;
	}

	dev = calloc(1, sizeof(struct udevice));
	if (!dev)
		return -ENOMEM;

	INIT_LIST_HEAD(&dev->sibling_node);
	INIT_LIST_HEAD(&dev->child_head);
	INIT_LIST_HEAD(&dev->uclass_node);
#if CONFIG_IS_ENABLED(DEVRES)
	INIT_LIST_HEAD(&dev->devres_head);
#endif
	dev_set_plat(dev, plat);
	dev->driver_data = driver_data;
	dev->name = name;
	dev_set_ofnode(dev, node);
	dev->parent = parent;
	dev->driver = drv;
```

咱们对着贴出的段看顺序。咱们查的头一件事是 uclass（第 59 到 63 行），看驱动 `.id` 指的是哪一类，类不存在的时候，绑定就失败了，打出来的是 “Missing uclass for driver”。过了这一关，咱们能看到的下一个动作是 `calloc` 分配出 `struct udevice`（第 65 行），三条链表头（兄弟、孩子、同类）的初始化也跟上了，驱动数据、节点、父设备、驱动指针各就了各位。再往后的 plat 与 uclass 私有数据的分配（第 104 到 133 行）笔者转述，第 173 到 181 行的两个钩子，父驱动的 `child_post_bind` 与 uclass 的 `post_bind`，都赶在设备挂进树以前发生了。咱们数到这里，寄存器被写过的记录还是零，设备只是内存里挂了三处链表的一条记录。

## 驱动表、status 与 bootph：比对原料和两道闸

比对的原料是驱动表，它的来历咱们也查了。每个驱动文件用 `U_BOOT_DRIVER(名字)` 声明的是自己的 `struct driver`，宏（`include/dm/device.h` 第 395 到 400 行）把它放进名为 `__u_boot_list_2_driver_2_<名字>` 的段里，链接脚本一条 `KEEP(*(SORT(...)))`（`arch/arm/cpu/u-boot.lds` 第 144 到 147 行）把全树的段收成一串，运行期的 `ll_entry_start` 与 `ll_entry_count` 用同段的边界符号拿到表头与个数，`lists_bind_fdt` 第 202 到 203 行用的正是它们俩。讲启动介质那一篇见过的 `rockchip_rk3288_dw_mshc` 就是表里的一项，笔者把它的声明核了一遍（`drivers/mmc/rockchip_dw_mmc.c` 第 171 到 188 行）。`of_match` 指向的三条 compatible 是 `rockchip,rk2928-dw-mshc`、`rockchip,rk3288-dw-mshc` 与 `rockchip,rk3576-dw-mshc`，它们是比对要用的原料，`.bind` 与 `.probe` 是探测那一路要用的钩子。驱动编进固件了才会进表，defconfig 决定的是编译与否，RT-Thread 的表记的是“板上有哪几样设备”，U-Boot 的表记的是“固件认得哪几样设备”，两边的分工正好互补。

两道闸的头一道是 status。`ofnode_is_enabled` 的 flat 分支转到了 `fdtdec_get_is_enabled`，咱们把它的全文贴在这里，出处是 U-Boot 的提交 `40bafcab3bea`，在 `lib/fdtdec.c` 的第 315 到 330 行，配置开的是 `CONFIG_OF_REAL`。

```c
int fdtdec_get_is_enabled(const void *blob, int node)
{
	const char *cell;

	/*
	 * It should say "okay", so only allow that. Some fdts use "ok" but
	 * this is a bug. Please fix your device tree source file. See here
	 * for discussion:
	 *
	 * http://www.mail-archive.com/u-boot@lists.denx.de/msg71598.html
	 */
	cell = fdt_getprop(blob, node, "status", NULL);
	if (cell)
		return strcmp(cell, "okay") == 0;
	return 1;
}
```

咱们对着代码把惯例说清。设备树里没写 `status` 的节点当使能（第 329 行的 `return 1`），写了的只认字符串 `okay`，注释专门交代了历史问题，写 `ok` 的树照样算禁用。status 的闸比 compatible 匹配还早，disabled 的节点连对表的机会都没有。live tree 的分支走的是 `of_device_is_available`，这块板是用不到它的。另一道闸查的是 bootph，咱们把它也翻一遍，U-Boot proper 的预重定位阶段在运行期查它。`ofnode_pre_reloc`（`drivers/core/ofnode.c` 第 1668 到 1692 行）的 else 分支查 `bootph-all` 与 `bootph-some-ram`，`bootph-pre-ram` 与 `bootph-pre-sram` 的节点在重定位以前放行，重定位以后（`GD_FLG_RELOC` 置位）的放行也照旧，其余的返回假。SPL 或 TPL（两者都是启动早期的小份固件，TPL 比 SPL 更靠前）的构建里这个函数直接返回真（第 1670 到 1675 行），能留在裁过的树里的节点本来就都过了筛。SPL 用的 dtb 不是全量的树，裁剪是在构建期做的，用的工具是 fdtgrep，咱们把两遍裁剪也看了一遍，`scripts/Makefile.lib` 第 697 到 705 行定的是要保的属性，第一遍 `-b`（keep branch）只保住带 `bootph-all` 或 `bootph-pre-ram` 的节点与它们上头的父节点链，外加 `/chosen` 与 `/config` 也在保下的名单里（第 718 到 719 行），第二遍（第 717 到 723 行）把标记本身与 `CONFIG_OF_SPL_REMOVE_PROPS` 列的属性删掉，这块板删的是 `pinctrl-0`、`clock-names` 一类（`rock_defconfig` 第 43 行）。成员名单咱们也核了，`rk3188-radxarock-u-boot.dtsi` 里带 `bootph-pre-ram` 的有 `&cru`、`&pinctrl`、`&timer3` 与 `&uart2`（第 15 到 17、45 到 56 行），`rk3xxx-u-boot.dtsi` 里带 `bootph-all` 的是 `noc`、`dmc`、`grf`、`pmu` 与 `xin24m`（互连、内存控制器、寄存器堆、电源管理、晶振一类的基础节点），咱们核到的行号在第 4 到 38 行。`rk3188-radxarock-u-boot.dtsi` 的 chosen（约定运行参数用的节点）里，`stdout-path` 写的是 `serial2:115200n8`（第 9 到 12 行），它解析到哪个驱动的路径笔者没展开，这些就是 SPL 小树的成员。这块板的 SPL 走的是 `OF_PLATDATA`，扫描在开头就说过是不跑的，运行期的这层检查在 SPL 里算是死代码，咱们列在这里，为的是把标记的两处用途说全。裁过之后的 SPL dtb 里剩了什么，笔者没有构建证据，正文只说到构建期的裁剪为止。

## 走不通的几种情形，与终点交接的东西

走不通的情形咱们一种一种数，头一种是最安静的。设备树里有使能的节点，固件的驱动表里没有任何驱动的 `of_match` 含它的 compatible，典型的情形是 defconfig 没把某个驱动编进来，这块板的配置没开 SPI Flash，`CONFIG_SPI_FLASH` 是不在 `rock_defconfig` 里的。这时候 `lists_bind_fdt` 的双层循环走完了（`lists.c` 的第 233 到 283 行），第 285 到 286 行打的是一条 `log_debug`，写的是 “No match for node”，返回的是 0，`dm_scan_fdt_node` 收到的是 0，当成功处理了。启动照常走完了，那个节点对应的硬件全程没有设备对象管着，错误的级别是 debug，正常构建里的输出看不见它，要在现场把它找出来的话，得开 `loglevel` 或者对具体的设备发命令看返回。第二种的情形更隐蔽，咱们对着 `fdtdec_get_is_enabled` 的第 326 到 328 行看，它拿 `status` 与 `"okay"` 做的是 `strcmp`，节点写了 `status = "ok"`（正确的写法是 `"okay"`），或者确实写了 `disabled` 的时候，结果不相等，返回的是 0，`dm_scan_fdt_node` 里的 continue（第 209 到 212 行）就把节点拦下了，连 `lists_bind_fdt` 的门都没进。结果与头一种同样静默，源文件的作者以为写了使能，dtsi 覆盖层救的也只是标记，过滤是在任何匹配以前做的。第三种是要停机的，咱们顺着错误码走一遍。驱动编译进了固件（`U_BOOT_DRIVER` 生效），但它 `.id` 指的设备类没编译进来，uclass 是否编译由另一组 `CONFIG_*_UCLASS` 或驱动 Kconfig 的 `select` 决定，两边配置不一致的时候出现。这时候 `device_bind_common` 第 59 到 63 行的 `uclass_get` 失败了，打出来的是 “Missing uclass for driver”，`lists_bind_fdt` 在第 272 到 276 行打完错误日志就返回了，打出来的日志是 “Error binding driver”，`dm_scan_fdt_node` 在第 214 到 217 行把错误码存了下来，第 220 到 221 行的打印，写的是 “Some drivers failed to bind”。错误沿着 `dm_extended_scan`、`dm_scan`、`dm_init_and_scan` 的链条层层上抛，`initr_dm` 第 269 到 270 行返回了非零，`INITCALL(initr_dm)` 的打印规则在 `include/initcall.h` 的第 17 到 20 行，位置在 `common/board_r.c` 的第 630 行，打出来的是 `initcall initr_dm() failed`，然后调的是 `hang()`。启动停在重定位后的初始化序列，控制台上有失败的那一行。咱们把头一种对照着看，节点没人要是没事的，有人要而类不存在，就得停机了。RT-Thread 一侧也有走不通的形状，触发的是重名。两个驱动用同一个名字调 `rt_device_register`（比如手工又注册了一个 `uart1`），`rt_device_register` 在第 74 到 75 行查到了同名设备，返回的是 `-RT_ERROR`，回到 `rt_hw_usart_init` 第 1222 行的 `RT_ASSERT(result == RT_EOK)`，`RT_DEBUGING_ASSERT` 是开着的（`rtconfig.h` 第 83 行），断言是生效的。初始化就停在断言处了，断言失败以后走的是停机还是重启，笔者没逐行核，初始化的序列不再往下走是确定的。

咱们走到终点，把交接的东西各数了一遍，RT-Thread 一侧进到本篇的时候，调度器的启动还没轮到，向量表与数据段都就了位，BSS 清过了，C 环境也可用了，这些都是前几篇的成果。开头许下的对照到这里也兑现了，RT-Thread 的登记靠的是编译期定下的板级代码，U-Boot 的登记靠的是固件带着的设备树，路线的差别不影响，答的是同一个问题。笔者数了一遍改了什么，`uart1` 与 `pin` 两个名字进了对象表（`device.c` 第 77 行的 `rt_object_init`），操作函数的指针挂好了（`dev_serial.c` 第 1539 到 1544 行），控制台定向到了 `uart1`（`drv_common.c` 第 241 行），GPIOA 到 GPIOC 的时钟开了（`drv_gpio.c` 第 761 到 771 行），USART1 自己的寄存器还没碰。U-Boot 一侧的改动咱们也数了，`initr_dm` 接到的是一份可写的内存与重定位完成的代码，计时器与串口的早期状态，讲早期串口的篇目与上一篇交代过了。每个使能且认领成功的节点都多了一个 `struct udevice`（`device_bind_common` 第 65 到 80 行），挂在父设备的 `child_head` 链上，uclass 的表里也挂了一份，根设备的探测跑过了（`root.c` 第 121 行），simple-bus 的 `ranges` 翻译表存了下来（`simple-bus.c` 第 47 到 53 行），设备树本身则是一字节没改的。

留下的东西咱们也分两边看。RT-Thread 一侧留下的，是 main 线程起来以后补跑的 `rt_components_init`（`src/components.c` 第 115 行起的组件级初始化），应用 `rt_device_open("uart1")` 的时候走的才是 configure 的链，`rt_kprintf` 从控制台定向那一刻起就有了着落。U-Boot 一侧留下的状态是全部设备已绑定未探测，咱们看到的触发有两个，一个是 `DM_FLAG_PROBE_AFTER_BIND` 标记（`root.c` 的第 311 行），另一个就是谁用到了谁触发，探测时做什么，读属性、开时钟、跑驱动的 probe 函数，是下一篇的主线。

本篇只看了源码，构建是没做的，QEMU 与真正的开发板也没有跑过，SPL 与 U-Boot proper 的 dtb 产物，还有驱动表的最终内容，都没有构建的证据。下面几件笔者没能核到，咱们可以自己顺着查：

- `CONFIG_OF_SEPARATE` 是否为这块板实际选中的 DTB 提供方式，defconfig 里没有这一行，正文只写了“dtb 跟在镜像末尾”。
- SPL 到 U-Boot proper 的树传递走 bloblist 还是镜像末尾，两个分支笔者都核到了，这块板选哪条没核到。
- HAL 库内部调 `HAL_UART_MspInit` 的行号，包的源码不在工作副本里，只核到 `rt_serial_init` 第 761 行调 configure 为止。
- `rt_assert_handler` 断言失败后的走向，停机还是重启没逐行核，正文以“初始化在断言处中止”为限。
- `CONFIG_OF_SPL_REMOVE_PROPS` 裁剪后 SPL dtb 的实际内容，规则核到了，产物没有构建的证据。

登记与就绪分开是两边的共同分法，RT-Thread 的分界在 `rt_device_open`，U-Boot 的分界在 `device_probe`，两边到本篇为止都只走了前一半。下一篇咱们读的是讲[U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备](20-u-boot-bind-and-probe.md)的那一篇，探测的路径怎么走完，就是它接手的问题。
