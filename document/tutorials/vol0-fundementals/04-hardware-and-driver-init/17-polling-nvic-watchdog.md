---
title: "17 · 轮询、中断控制器和看门狗分别什么时候启用"
description: "从 bootflint 的空转主循环出发，读 FreeRTOS 端口层打开 SysTick 与中断的急缓等级的那几行，再走到 U-Boot 的看门狗启用链，看清轮询、中断和看门狗各自由谁打开。"
chapter: 4
order: 17
platform: u-boot
difficulty: intermediate
language: c
tags:
  - interrupt
  - polling
  - watchdog
  - freertos
---

# 轮询、中断控制器和看门狗分别什么时候启用

本篇接着同一编的上一篇读，上一篇收在一条能出字的串口和一个只涨不回的计数上，读的是[早期串口和计时器：第一行日志、延时与超时靠什么](16-early-uart-and-timer.md)，忙等的读法在那边已经过了一遍。本篇假设咱们会 C 的基本语法，读过启动代码把处理器交进 `main` 的那一段，手边有 FreeRTOS（一个开源的实时操作系统内核）提交 `54c60e7cbab7` 与 U-Boot 提交 `40bafcab3bea` 的工作副本，bootflint（咱们自己在写的启动程序）的源码就在本仓的 `src/`，咱们要是已经在 QEMU 的 `mps2-an385` 上让它出过字就更顺了，可是这一步不是必需的。

本篇读的是三段路，bootflint 的一段看主循环和发字节时的轮询，FreeRTOS 的一段看端口层把 SysTick 和中断的急缓等级打开的那几十行，U-Boot 的一段看看门狗的启用链。行号的归属咱们在这里说定，FreeRTOS 与 U-Boot 的行号分别对着提交 `54c60e7cbab7` 与 `40bafcab3bea`，bootflint 的行号对着工作区里这一版源码。咱们跟的板子是 `configs/rock_defconfig`，Rockchip RK3188 上的 Radxa Rock 板，上一篇跟的也是它。

三样东西的答案咱们提前摆出来，轮询的答案是 bootflint 从头到尾只用它，中断的答案是 FreeRTOS 的调度器启动了才打开，看门狗的答案是配置说了算，rock 板上的答案是没人开。启用链本身的样子，咱们到源码里一段一段对。

## 起点：bootflint 的主循环在空转，中断控制器还没人碰过

bootflint 的 `main` 不是在复位那一瞬间进来的，[`src/startup.S`](../../../../src/startup.S) 第 19 到 37 行把栈指针、`.data` 和 `.bss` 都备好了，第 37 行的 `bl main` 才把处理器交进 C 函数。咱们对着向量表（复位以后硬件从这里取栈指针和第一条指令地址的表）再核一遍，咱们看到第 12 到 14 行只填了两项数据，填的是栈顶初值和复位向量，中断服务程序的入口一个都没有。

笔者在 `src/`、`include/` 和 `CMakeLists.txt` 里搜过 `NVIC`、`interrupt`、`WDT`、`watchdog`，搜出来的匹配数是零，所以中断控制器和看门狗在这一段从头到尾没人碰。NVIC 就是 Cortex-M 的中断控制器，外设的中断请求都归它管。中断全局放行只是复位默认的状态，笔者要照实交代，它的出处是 ARM 的 Cortex-M3 技术参考手册一类的通用资料，不是咱们从源码里核出来的。

FreeRTOS 的端口接到的就是这样的起点，急缓等级和 SysTick（Cortex-M 内核自带的倒计数定时器）都还没人摆过，咱们到后面的代码里看它怎么接管。U-Boot 那一侧咱们跟的配置是 `configs/rock_defconfig`，defconfig 里搜不到任何看门狗相关的项，`grep -in "wdt\|watchdog"` 的退出码是 1，咱们把这个没有看门狗配置的事实带进后面的小节。

## bootflint 的轮询只剩发字节一处，主循环是空转

bootflint 这一段的代码很少，[`src/main.c`](../../../../src/main.c) 第 4 到 10 行是 `main` 的全体，发字节的 `uart_putc` 在 `src/uart.c` 第 27 到 33 行，两个文件都由 `CMakeLists.txt` 第 13 与 14 行列进了 `bootflint.elf`，配置的开关一个都没有。`main` 的原文咱们贴出来看。

```c
int main(void) {
    uart_init();
    uart_puts("bootflint v0 · hello from QEMU mps2-an385\n");
    while (1) {
    }
    return 0;
}
```

`main` 把初始化和一行横幅做完就进了 `while (1)`，循环体是空的，空的循环体让 CPU 在里面原地取指执行，任何寄存器都不再读了，咱们从第 9 行的 `return 0` 还能看出它其实是死代码，因为前面的循环没有出口。所以 bootflint 的主循环并不是在轮询串口，这一点咱们要辨清楚。`uart_putc` 的循环上一篇贴过原文，它反复读的是 `UART_STATE` 的第 0 位，发送缓冲空了才写 `UART_DATA`，超时的出口也没有留。

轮询与中断是等一件事的两种办法，咱们说的轮询是软件自己反复去问好了没有，而中断是硬件好了以后主动来叫的，本篇把反复读状态位的叫法统一成轮询，忙等留给等的同时什么也不做的窄义，上一篇就是这么用的。bootflint 只用了问的办法，而且只问了发送这一件事，接收方向的使能位倒是置上了，位置是 `src/uart.c` 的第 24 行，可是全仓库没有一个地方去读接收的数据，所以“bootflint 只用轮询”成立的范围是发字节靠轮询（反复读 UART_STATE 直到能发），接收方向就连问都没人问了。

## FreeRTOS 端口把寄存器地址写成宏，PendSV 和 SysTick 挂在 255

调度器要开中断的话，端口就得直接跟 Cortex-M3 的系统寄存器打交道。咱们读的位置在 FreeRTOS-Kernel 的 `portable/GCC/ARM_CM3/port.c`，对应的提交是 `54c60e7cbab7`，取的行号是第 40 到 57 行，这些宏是端口的固有常量，管它们的配置开关并不存在。

```c
/* Constants required to manipulate the core.  Registers first... */
#define portNVIC_SYSTICK_CTRL_REG             ( *( ( volatile uint32_t * ) 0xe000e010 ) )
#define portNVIC_SYSTICK_LOAD_REG             ( *( ( volatile uint32_t * ) 0xe000e014 ) )
#define portNVIC_SYSTICK_CURRENT_VALUE_REG    ( *( ( volatile uint32_t * ) 0xe000e018 ) )
#define portNVIC_SHPR2_REG                    ( *( ( volatile uint32_t * ) 0xe000ed1c ) )
#define portNVIC_SHPR3_REG                    ( *( ( volatile uint32_t * ) 0xe000ed20 ) )
/* ...then bits in the registers. */
#define portNVIC_SYSTICK_CLK_BIT              ( 1UL << 2UL )
#define portNVIC_SYSTICK_INT_BIT              ( 1UL << 1UL )
#define portNVIC_SYSTICK_ENABLE_BIT           ( 1UL << 0UL )
#define portNVIC_SYSTICK_COUNT_FLAG_BIT       ( 1UL << 16UL )
#define portNVIC_PENDSVCLEAR_BIT              ( 1UL << 27UL )
#define portNVIC_PEND_SYSTICK_SET_BIT         ( 1UL << 26UL )
#define portNVIC_PEND_SYSTICK_CLEAR_BIT       ( 1UL << 25UL )

#define portMIN_INTERRUPT_PRIORITY            ( 255UL )
#define portNVIC_PENDSV_PRI                   ( ( ( uint32_t ) portMIN_INTERRUPT_PRIORITY ) << 16UL )
#define portNVIC_SYSTICK_PRI                  ( ( ( uint32_t ) portMIN_INTERRUPT_PRIORITY ) << 24UL )
```

端口没有走 CMSIS 的那层封装，SysTick 的控制、装载、当前值三个寄存器和系统控制块里两个急缓等级寄存器的物理地址，全都直接写在了宏里，咱们往宏里写值就是往寄存器写值。`SHPR2` 管的是 SVCall（系统服务调用异常）的等级，`SHPR3` 的低半段归 PendSV，高半段则给了 SysTick，PendSV 是专门用来做任务切换的可挂起中断。

两个移位宏把 255 摆进了 `SHPR3` 的 PendSV 槽和 SysTick 槽，`portMIN_INTERRUPT_PRIORITY` 的值就是那个 255，咱们在 `port.c` 的第 55 行找到它的定义。Cortex-M3 给每个中断配一个 0 到 255 的等级数，数小的是急的，数大的是缓的，255 是最缓的档位，调度器把自己的中断摆在最缓的位置，为的是任何外设中断都能随时打断它内部的数据更新，不出现中断来了调度器却不让路的倒挂。咱们还要分清一个本副本特有的细节，本副本的 `port.c` 不再读应用的 `configKERNEL_INTERRUPT_PRIORITY` 来摆 PendSV 和 SysTick，255 是直接写下的常量，屏蔽线是本篇给 BASEPRI 起的叫法，说的是按等级屏蔽中断的那层开关，应用配置里管它的是 `configMAX_SYSCALL_INTERRUPT_PRIORITY`，两个变量咱们别混，后面讲断言的时候还要用到它。

时钟源的配置还有一个分支，`configSYSTICK_CLOCK_HZ` 没有定义的时候，SysTick 挂的是处理器时钟，定义了就挂外部的时钟，分支写在 `port.c` 的第 95 到 102 行里。它决定后面写进控制寄存器的时钟位是置 1 还是清 0，咱们到开 SysTick 的地方再接上它。

## xPortStartScheduler 校验向量表，摆好急缓等级，把 SysTick 开起来

这一切的入口在应用调用的 `vTaskStartScheduler()`，咱们跟着它走到 `tasks.c` 的第 3787 行，中断在那里被关掉了，第 3818 行再转调端口层的 `xPortStartScheduler()`，函数本体落在 `port.c` 的第 268 到 415 行里，第 402 行跳进第一个任务以后正常就回不来了，405 行往后的收尾代码调的是 `vTaskSwitchContext()` 与 `prvTaskExitError()`，防的是编译器告警和链接期优化把符号删掉。函数的开头有两块由配置宏把守的断言，咱们看到它们从 `VTOR`（向量表的偏移寄存器，向量表的基址存在那里）指向的表里取第 11 项和第 14 项，检查 SVCall 和 PendSV 的处理函数装没装对位置，装错了当场报出来，两块断言的守卫分别是 `configCHECK_HANDLER_INSTALLATION` 与 `configASSERT_DEFINED`，配置关掉整块就不编译了。再往后还有一整块探测硬件等级位数的断言，位置在 `port.c` 的第 304 到 386 行里，咱们看到端口往一个等级寄存器写 0xff 再读回来，数出硬件真的实现了几位，然后检查应用的 `configMAX_SYSCALL_INTERRUPT_PRIORITY` 没有踩到硬件没实现的位。

主体三步咱们贴出来看，位置在 `port.c` 的第 388 到 402 行。

```c
    /* Make PendSV and SysTick the lowest priority interrupts, and make SVCall
     * the highest priority. */
    portNVIC_SHPR3_REG |= portNVIC_PENDSV_PRI;
    portNVIC_SHPR3_REG |= portNVIC_SYSTICK_PRI;
    portNVIC_SHPR2_REG = 0;

    /* Start the timer that generates the tick ISR.  Interrupts are disabled
     * here already. */
    vPortSetupTimerInterrupt();

    /* Initialise the critical nesting count ready for the first task. */
    uxCriticalNesting = 0;

    /* Start the first task. */
    prvPortStartFirstTask();
```

第一步干的活是摆急缓等级，SHPR3 的两次 `|=` 把 255 补进了 PendSV 和 SysTick 的槽位，用 `|=` 是不清别的位的写法，咱们要注意它有个隐含条件，寄存器的复位值是 0 的时候两次都生效，要是引导代码写过别的值，这里就不覆盖只叠加了，原来的值会留下来，SHPR2 清零把 SVCall 抬到了最高的等级 0，摆急缓等级这一步就算做完了。第二步干的活是开 tick 的源头，`vPortSetupTimerInterrupt()` 把它开了起来。第三步的跳转交给最后一行的 `prvPortStartFirstTask()` 去做。tick 是操作系统的心跳节拍，产生的方式是 SysTick 倒计数到 0，频率是应用配置的 `configTICK_RATE_HZ`。

SysTick 的开启函数在 `port.c` 的第 739 到 761 行，函数标了 weak，应用是可以换掉它的，比如 tick 不由 SysTick 生成的时候，咱们贴的是第 754 到 760 行的主干。

```c
    /* Stop and clear the SysTick. */
    portNVIC_SYSTICK_CTRL_REG = 0UL;
    portNVIC_SYSTICK_CURRENT_VALUE_REG = 0UL;

    /* Configure SysTick to interrupt at the requested rate. */
    portNVIC_SYSTICK_LOAD_REG = ( configSYSTICK_CLOCK_HZ / configTICK_RATE_HZ ) - 1UL;
    portNVIC_SYSTICK_CTRL_REG = ( portNVIC_SYSTICK_CLK_BIT_CONFIG | portNVIC_SYSTICK_INT_BIT | portNVIC_SYSTICK_ENABLE_BIT );
```

开头的两行把控制寄存器和当前计数值清零，SysTick 停下来回到了起点。装载值那一行算的是时钟频率除以 tick 频率再减一，比如 72MHz 的时钟配 1000Hz 的 tick，算出来的装载值就是 71999，计数器从它倒着数到 0 用的时间正好是一毫秒，这组数字是咱们举的例子，别当成哪块板子的真实配置。最后一行一次写了三个位，选的时钟源是处理器时钟，中断和计数器两个使能也都置上了，从第 760 行起 SysTick 就跑起来了，可是此刻的中断还是全局关着的，数到 0 发出的请求暂时进不来，咱们下一小节再看它怎么进来。

## cpsie i 抬起总闸，svc 0 跳进第一个任务

总闸指的是 ARM 的 PRIMASK，关上它以后就什么都进不来了，屏蔽线指的是 BASEPRI，按急缓的数值挡人，比它慢的进不来，比它急的挡不住，咱们在本篇里统一叫总闸和屏蔽线。总闸在复位时就是关着的，启动代码和调度器的启动函数一路都没有动过它，为的是初始化做完以前不被打断，所以这一路它一直是关的。抬总闸的动作在 `prvPortStartFirstTask()` 里，函数落在 `port.c` 的第 247 到 262 行，它是 `xPortStartScheduler` 的最后一步，函数标了 `naked`，所以编译器不为它生成序言尾声，函数体就是这一段的内联汇编。

```c
static void prvPortStartFirstTask( void )
{
    __asm volatile (
        " ldr r0, =0xE000ED08   \n" /* Use the NVIC offset register to locate the stack. */
        " ldr r0, [r0]          \n"
        " ldr r0, [r0]          \n"
        " msr msp, r0           \n" /* Set the msp back to the start of the stack. */
        " cpsie i               \n" /* Globally enable interrupts. */
        " cpsie f               \n"
        " dsb                   \n"
        " isb                   \n"
        " svc 0                 \n" /* System call to start first task. */
        " nop                   \n"
        " .ltorg                \n"
        );
}
```

咱们读这段汇编，它从 `0xE000ED08` 读出向量表的基址，再从表里把启动时的栈顶值拿回来，重新写进的是 `MSP`（主栈指针）这个寄存器，等于把调度器启动过程占用的栈整个丢掉了。`cpsie i` 清的就是总闸 PRIMASK，`cpsie f` 清的是 FAULTMASK，那是和 PRIMASK 同类的另一根全局屏蔽，分工的细节本篇不展开，然后 `svc 0` 触发的就是 SVCall 异常，入口是前面断言过的向量表第 11 项，处理函数从第一个任务的栈里把寄存器弹出来，CPU 从此跑的就是任务代码了。

顺序是有讲究的，`cpsie i` 排在 `svc 0` 的前面，所以 SVCall 异常是在全局开中断之后进来的，从这一刻起中断真正可用了。中断通了咱们顺势看一眼 tick 进来以后发生什么，处理函数落在 `port.c` 的第 491 到 515 行里，它开头把 `configMAX_SYSCALL_INTERRUPT_PRIORITY` 写进了 BASEPRI，动的是屏蔽线，总闸是没动的。然后 `xTaskIncrementTick()` 干的活是数一格，返回说有更急的任务该醒，就往中断控制状态寄存器写 PendSV 的置位位，切换的动作转交给 PendSV 去做，返回了 `pdFALSE` 就直接退出了，调度器是不会被惊动的。

## 重定址以前，U-Boot 的看门狗只有两根桩子

咱们换到 U-Boot 这边，看门狗的启用分重定址以前和以后两段。重定址以前的代码还在 Flash 里原地跑，那时的设备模型还没有起来，管看门狗的只剩 `common/board_f.c` 第 69 到 91 行里的两个函数，配置上认的是 `CONFIG_WATCHDOG` 或者 `CONFIG_HW_WATCHDOG`。调用点在同文件的 `init_sequence_f` 里，是第 996 行的 `WATCHDOG_INIT()` 和其后多处的 `WATCHDOG_RESET()`，宏展开成什么，由 `include/initcall.h` 的第 33 到 39 行来决定。

```c
#if defined(CONFIG_WATCHDOG) || defined(CONFIG_HW_WATCHDOG)
static int init_func_watchdog_init(void)
{
# if defined(CONFIG_HW_WATCHDOG) && \
	(defined(CONFIG_M68K) || defined(CONFIG_MICROBLAZE) || \
	defined(CONFIG_SH) || \
	defined(CONFIG_DESIGNWARE_WATCHDOG) || \
	defined(CONFIG_IMX_WATCHDOG))
	hw_watchdog_init();
	puts("       Watchdog enabled\n");
# endif
	schedule();

	return 0;
}

int init_func_watchdog_reset(void)
{
	schedule();

	return 0;
}
#endif /* CONFIG_WATCHDOG */
```

咱们看下来，两个函数里能开硬件狗的只有 `init_func_watchdog_init`，而且条件的嵌套很深，要 M68K 或者 MicroBlaze 或者 SuperH 的架构，或者 DesignWare 和 i.MX 两种驱动的板子，同时定义了 `CONFIG_HW_WATCHDOG`，这些条件都满足了以后，`hw_watchdog_init()` 的调用才会发生，跟着打的是一行 `Watchdog enabled`。另一条路的写法更省，`CONFIG_WATCHDOG` 配上了以后，`WATCHDOG_RESET()` 展开成的就是 `init_func_watchdog_reset`，函数体里写的就是一个 `schedule()`，把积压的周期任务跑一遍。

两样都没配的时候，`WATCHDOG_INIT()` 和 `WATCHDOG_RESET()` 展开出来的就是空宏，初始化序列里的对应位置什么也不做，rock_defconfig 里恰恰是两样都没有的，所以这块板子的 board_f 阶段没有看门狗的份。还有一条编译期的守卫咱们要交代，`CONFIG_HW_WATCHDOG` 与 `CONFIG_WATCHDOG` 同时定义的话会直接编译报错，位置是 `include/watchdog.h` 的第 31 到 33 行，想两样都占的路是不存在的。

## 重定址以后，initr_watchdog 挨个把狗找出来

重定址以后设备模型起来了，咱们要找的真正的启用点到了。`common/board_r.c` 的第 662 到 664 行把 `initr_watchdog` 排进了初始化序列，去留是 `CONFIG_WDT` 在编译期决定的事，函数本体在 `drivers/watchdog/wdt-uclass.c` 的第 95 到 124 行里。SPL（U-Boot 分两级的板子上被启动 ROM 带起来的一小份，它再去带完整的 U-Boot）那边的调用点还有第二个，写在 `common/spl/spl.c` 的第 730 到 731 行，走的条件是 `CONFIG_SPL_WATCHDOG` 与 `CONFIG_WDT` 都打开，编进构建的证据是 `drivers/watchdog/Makefile` 第 17 行的 `obj-$(CONFIG_$(PHASE_)WDT) += wdt-uclass.o`，`$(PHASE_)` 是按构建阶段展开的占位段，普通构建与 SPL 的构建各按自己的配置来判。

```c
int initr_watchdog(void)
{
	struct udevice *dev;
	struct uclass *uc;
	int ret;

	ret = uclass_get(UCLASS_WDT, &uc);
	if (ret) {
		log_debug("Error getting UCLASS_WDT: %d\n", ret);
		return 0;
	}

	uclass_foreach_dev(dev, uc) {
		/*
		 * initr_watchdog might be called multiple times to resolve
		 * for probe ordering issues. Skip already activated devices.
		 */
		if (device_active(dev))
			continue;

		ret = device_probe(dev);
		if (ret) {
			log_debug("Error probing %s: %d\n", dev->name, ret);
			continue;
		}
		init_watchdog_dev(dev);
	}

	return 0;
}
```

设备被认出来了还不算完事，`initr_watchdog` 拿到的是 WDT 这个设备类（uclass，同一类设备共用的接口），把类里的每个设备挨个交给 `device_probe`，探测成功了就调 `init_watchdog_dev(dev)`。它的两个退路咱们要看清，`uclass_get` 失败了就返回 0，报错是没有的，启动也是不被挡的，单个设备探测失败了就记一条 debug 日志跳过去，别的设备是不受影响的。调用点的位置排在 `dm_announce`（`board_r.c` 的第 661 行）之后，所以它是设备模型起来以后第一批被初始化的东西之一。

`CONFIG_WDT` 一开的话，重定址后的第一拨初始化就会去找设备树（描述板上有什么硬件的那棵数据结构）里的看门狗节点，一关的话启用路径整个不存在，所以 U-Boot 的看门狗启用是配置说了算的。rock_defconfig 是没开的，这块板上的这段代码一个字节都没有编进去，咱们在 rock 板上能确认的答案是没人开狗，启用机制本身是从源码里读出来的，没有哪块板的镜像印证过它跑通，这一点咱们照实交代。

## autostart 点了头狗才开，喂狗靠周期任务框架

咱们来看参数的来历，狗还没被放出来的时候，它们就已经在探测的时候备好了。备参数的是 `wdt_pre_probe`，它落在 `drivers/watchdog/wdt-uclass.c` 的第 275 到 300 行里，超时的秒数取编译默认再让设备树的 `timeout-sec` 覆盖，喂狗周期的毫秒数取设备树的 `hw_margin_ms` 除以四，autostart 取的是 `CONFIG_WATCHDOG_AUTOSTART` 的默认值，设备树里的 `u-boot,noautostart` 或者 `u-boot,autostart` 还能再覆盖一次。默认值本身是写在 `drivers/watchdog/Kconfig` 里的，autostart 的默认是开，写的行号是第 14 到 28 行，超时的默认是 60000 毫秒，写的行号是第 30 到 41 行。

参数备好了以后，`init_watchdog_dev`（`wdt-uclass.c` 的第 69 到 93 行）接着干两件事，`CONFIG_SYSRESET_WATCHDOG_AUTO` 开着就把看门狗登记成 sysreset 的执行者，`reset` 命令以后走的是狗复位，然后就是 autostart 说了算的环节，假的话打的是一行 `WDT:   Not starting` 就返回，设备被认出来了但是狗不动，真的话调 `wdt_start(dev, priv->timeout * 1000, 0)`，失败也只打的是一行 `Failed to start`，挂起是不会有的。所以咱们说认出一只狗和把狗放出来是两步的事，配置和设备树都点了头，狗才开始它的倒数。

咱们看狗开了以后靠什么活着，答案在 U-Boot 的周期任务框架（cyclic）里，`schedule()` 每轮顺路把登记的回调跑一遍。`wdt_start` 成功以后把喂狗回调按 `reset_period * 1000` 微秒登记了进去，此后每一轮的 `schedule()`，也就是上一篇讲过的 `udelay` 和 `wait_for_bit` 都会调到的那个，到点了就调驱动的 `wdt_reset` 喂一口。喂狗这个行话的意思是重置计数，狗要是数到了 0 就把整个芯片复位，把计数续上的动作软件要赶在到期以前做完。

停狗的入口咱们也数过了，整个公共代码里没有引导内核以前自动停狗的路径，能停狗的只有 `wdt stop` 命令，写在 `cmd/wdt.c` 的第 95 到 114 行里，再就是各板自己的板级代码。驱动没实现 stop 操作的时候 `wdt_stop` 返回的是 `-ENOSYS`，硬件是停不下来的，cyclic 那边倒是照样注销。

## 走不通的几种情形

如果板级引导代码在 `vTaskStartScheduler()` 以前自己把 SysTick 开了，又没有改它的等级，麻烦就来了。`tasks.c` 第 3787 行拉下的是屏蔽线，总闸是没动的，可是复位默认的等级 0 比任何屏蔽值都急，BASEPRI 是挡不住它的，所以 tick 在调度器走到设等级的那几行以前就进来了，向量表里没有 SysTick 的处理函数就跑飞，有也会打断还没摆好等级的现场。它是咱们推定的，工作副本里是没有板级引导代码的，实际的时序咱们核不到，BASEPRI 挡不住等级 0 的说法出自 ARM 的架构定义，`port.c` 第 331 到 333 行的注释把两句都写了，一句说的是 BASEPRI 写成 0 就不屏蔽任何中断，另一句说等级 0 的中断用 BASEPRI 是挡不住的。

外设中断比屏蔽线更急的时候，处理函数里还调了 `FromISR` 系列的 API（内核专门留给中断上下文用的那组函数），这样的组合会在 `port.c` 第 803 行的断言上炸出来，前提是 `configASSERT` 编进了镜像。干检查的活的是 `vPortValidateInterruptPriority`（`port.c` 的第 764 到 822 行），它从 IPSR（中断状态寄存器）读出的是正在响应第几号中断，16 号以外的是外设中断，就去 NVIC 的等级寄存器区查它的等级字节，断言查的是它有没有比屏蔽线更急，整个函数是包在 `configASSERT_DEFINED` 里的。配置关掉的话没有任何报错，内核的数据会被并发地踩坏，故障现场离案发地很远，查起来是很费劲的，所以咱们宁可把断言开着，它拦的正是这样的配置错误。

看门狗这边的情形是狗开了没人喂。咱们看只配 `CONFIG_WDT` 不配 `CONFIG_WATCHDOG` 的时候，autostart 的默认是开，`wdt_start` 把硬件狗放了出来，可是 `wdt-uclass.c` 第 158 行的 `IS_ENABLED(CONFIG_WATCHDOG)` 是不成立的，喂狗回调是没有登记的，往后哪段代码进了不调 `schedule()` 的死循环，硬件倒数就无人喂了，超时一到 SoC 是要整体复位的。有意思的地方在配置的说明上，`drivers/watchdog/Kconfig` 第 8 到 12 行把这个组合写成了正式用法，想让 U-Boot 启动又不喂狗的话就关 `CONFIG_WATCHDOG`，所以它不算配置错误，是设计好的行为，后果是要使用的人自己担的。

设备树里没有看门狗节点的时候，或者驱动没有编进镜像的时候，`uclass_get(UCLASS_WDT)` 返回的就是非零，`initr_watchdog` 在第 101 到 105 行记的是一条 debug 日志，然后返回的是 0，启动照常继续它的流程。报错的级别是 `log_debug`，默认的配置里看不见它，现场的表现是狗静悄悄地没开，而不是停机，咱们排查的时候要记得往 debug 日志上看一眼。

## 终点：三段路合起来，谁开了什么有了答案

咱们走到终点，把动过的硬件状态清点一遍。bootflint 的一段什么都没改，中断控制器和看门狗是从头到尾没人碰的，轮询只存在于发字节的循环里。FreeRTOS 的端口改了五处硬件状态，SHPR3 里 PendSV 和 SysTick 的等级字节写成了 255，SHPR2 清零把 SVCall 抬到了 0，SysTick 的控制、装载、当前值三个寄存器被写过，计数器开始倒着跑了，PRIMASK 在 `cpsie i` 之后是保持清零的，BASEPRI 从此成了临界区的开关变量。

在 rock_defconfig 这套配置下的 U-Boot 那一侧，看门狗相关的硬件状态一个位都没有改，启用代码也是没有编进镜像的，喂狗和停狗都无从发生了。轮询与中断的分界线到这里也划完了，bootflint 式的裸机循环不依赖任何中断，随时是可以整体搬走的，FreeRTOS 式的系统依赖 SysTick 持续出 tick，也依赖外设中断的等级不越过屏蔽线，摆系统中断的是端口的责任，摆外设中断的是应用的责任，咱们把责任定位到了行。

还有一处没核到的咱们得照实交代，rock 板在 U-Boot 之前的前级固件（启动 ROM 或者 SPL）开没开过看门狗、开了多长，答案是不在工作副本里的，咱们核不到，能确认的只是 U-Boot 自己的镜像里没人开狗。

本篇只看了源码，笔者没有构建，也没有在 QEMU 或者真正的开发板上运行过。下面几件是咱们没能核到的，笔者把它们照实列出来，

- 应用的 `FreeRTOSConfig.h` 不在 Kernel 的工作副本里，`configTICK_RATE_HZ` 只有模板里的 100，`configMAX_SYSCALL_INTERRUPT_PRIORITY` 是占位的 0，真值都要看具体的应用。
- 这套 `portable/GCC/ARM_CM3/` 端口没有对应的示例工程能证明它和 Kernel 其余的文件编成过一个镜像，副本是浅克隆（只拉了当前提交、没有完整历史的克隆），笔者没有构建过。
- rk3188 的设备树不在 U-Boot 的工作副本里，这个提交用的是 `OF_UPSTREAM`（设备树改从上游内核树取的一个配置选择），dts（设备树源文件）是从上游内核树取来的，就算 `CONFIG_WDT` 开了，设备树里有没有看门狗节点也核不到。
- `drivers/watchdog/designware_wdt.c` 的寄存器操作一行没读，Rockchip 系的驱动咱们只走到了设备类这一层。

总线那一侧的下一步在[从总线到启动介质：跟一次 SD/eMMC 或 SPI Flash 初始化](18-sd-emmc-spi-flash-init.md)的那一篇里，咱们跟着 U-Boot 的 MMC 栈（管 SD 卡和 eMMC 那类存储的总线层）把一次初始化从头走到尾，看块设备是怎么被带到可用的。
