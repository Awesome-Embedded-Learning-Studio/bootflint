---
title: "14 · 外设从不可用到可访问：电源、时钟、复位与引脚复用"
description: "从 RT-Thread 的 Blue Pill 板级包读电源、时钟、复位与引脚复用，再对照 U-Boot 的设备树写法，看清一个外设的寄存器怎么从碰不得变成能读写。"
chapter: 4
order: 14
platform: rt-thread
difficulty: intermediate
language: c
tags:
  - rt-thread
  - u-boot
  - clock
  - pinctrl
---

# 外设从不可用到可访问：电源、时钟、复位与引脚复用

本篇假设咱们会 C 的基本语法，命令行的活也干熟了，总纲的第三编（编三）讲的是从汇编进第一个 C 函数到数据搬迁那五篇，咱们把它读过了，或者咱们写过一块 Cortex-M 板子上的最小固件，入门就够用了。行号咱们对着两个提交读，RT-Thread 的提交是 `b3e0697cd21d`，U-Boot 的提交是 `40bafcab3bea`，提交选好了，行号也就不动了。RT-Thread 是一个开源的实时操作系统，本篇读它的 Blue Pill 板级包，Blue Pill 是一块用 STM32F103 芯片的小开发板，板级包（BSP）管的就是这块板子上的硬件怎么起来，它说的是一块板子在 RT-Thread 里对应的那个目录。

编三收在 U-Boot 完成重定位、`board_init_r` 就要接手的地方，咱们接的就是[外部内存就绪以后，栈、全局数据和程序本身什么时候要搬](../03-from-asm-to-c-and-cpp/13-relocation-after-ram-ready.md)的那一篇里。编四（咱们正在读的第四编）接手的问题咱们在本篇摆出来：外设（一块芯片上处理器之外的部分）在复位以后是碰不得的，咱们要把哪些事做完，它的寄存器才能读写。全册里这一步的名字是初始化，说的是让一个外设从不可访问变成可访问。

咱们拿同一个外设看两种写法，外设选的是 STM32 的串口 1（USART1）。RT-Thread 的路线从 `src/components.c` 的 `rtthread_startup()` 走到 `drv_usart.c` 的 `stm32_configure`，它拿回 `HAL_OK` 的地方在第 232 到 238 行之间，`HAL_OK` 是 ST 的 HAL 库里定下的成功返回值，这个库的来历咱们过两小节再交代，U-Boot 的路线从 `drivers/serial/serial_stm32.c` 第 271 行的驱动声明走起，到 `drivers/core/device.c` 的 `device_probe()` 收住，返回 0 的那一行是第 608 行。两条路的配置证据，咱们在各小节里就地交代。

## 起点：栈和全局数据能用，串口的寄存器还没人碰

进入本篇的时候，两边手里的东西是一样的。编三把栈和全局数据备齐了，程序站在自己能跑的地址上，C 函数已经能调了。USART1 的寄存器却一位都没人写过，引脚也还停在复位留给它的默认状态。复位以后外设的时钟默认是关着的，所以要用哪个外设，咱们就得把它的时钟开出来，依据是 STM32F103 参考手册 RM0008 里 RCC（芯片里管时钟的那组寄存器）的复位值，源码里咱们核不到，证据一节里记了这笔。

两边的代码谁在什么时候开时钟、配引脚，咱们一条路一条路跟着走。RT-Thread 把这些事写进了板级包的 C 代码，U-Boot 把它们写进了设备树（device tree，描述板上有什么硬件的那棵数据结构），同一个任务写在了两处不同的地方，这正是本篇要对照的差别。

## 内核进门就交给板级初始化，系统时钟在这里定下来

RT-Thread 内核的进门处在 `src/components.c` 的 `rtthread_startup()`，咱们看它第 244 到 252 行的原文，行号对着的是提交 `b3e0697cd21d`。

```c
    rt_hw_local_irq_disable();

    /* board level initialization
     * NOTE: please initialize heap inside board initialization.
     */
    rt_hw_board_init();

    /* show RT-Thread version */
    rt_show_version();
```

咱们把动作的次序念出来，它关了中断，然后调的是板级初始化，等它回来了才打印版本号。版本号走的是串口，所以串口得在这一步以前备好，`rt_show_version()` 的字才有地方送。`RT_USING_SMP`（多核用的开关）在 Blue Pill 的配置里没有它的行，所以相关的分支不编译。

> 咱们查过板级包里的 `rtconfig.h`，它的第 105 行有 `RT_USING_DEVICE`，本小节的代码都要它在场才编译。

`rt_hw_board_init` 是板级包交给内核的入口，内核自己是不碰硬件的，碰硬件的代码全在板级包里。Blue Pill 的实现在 `bsp/stm32/libraries/HAL_Drivers/` 目录的 `drv_common.c` 里，它的头两行是第 204 行的 `HAL_Init()` 与第 207 行的 `SystemClock_Config()`，两样都来自 ST 的 HAL 库（硬件抽象层，ST 给自家芯片写的驱动库），按库文档 UM1850 的说法，`HAL_Init()` 把库自己的部分摆好，`SystemClock_Config()` 的活是把系统时钟定下来。往下是第 231 到 242 行的三段条件编译，咱们贴出来。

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
```

次序咱们念一遍，`RT_USING_PIN`（引脚框架的开关）且没有 `RT_USING_DM`（设备模型的开关）的时候调引脚框架的初始化，`RT_USING_SERIAL` 开着的时候调 `rt_hw_usart_init()`，`RT_USING_CONSOLE` 加 `RT_USING_DEVICE` 都开着的时候，控制台就定在 `uart1` 上了。这些条件咱们在板级包的 `rtconfig.h` 里核过，第 154 行的 `RT_USING_PIN` 开着，`RT_USING_DM` 没有它的行，串口和控制台的两段就都编译。`drv_common.c` 的第 209 到 230 行里咱们看到的是堆和内置设备树两段，堆的分支开着（`rtconfig.h` 第 103 行的 `RT_USING_HEAP`），第 209 到 212 行在这块板子上是会执行的，把堆初始化了，内置设备树的分支要的是 `RT_USING_BUILTIN_FDT`（把设备树编进镜像的开关），配置里没有它的行，咱们路过不进去。串口的时钟和引脚不是在这里备的，登记是 `rt_hw_usart_init` 唯一的活，下一小节咱们看它登记了什么。

系统时钟的实现在板级包自己的 `board.c` 里，它的路径是 `bsp/stm32/stm32f103-blue-pill/board/`，`SystemClock_Config` 占的是第 14 到 54 行，把它编进构建的证据是 `board/SConscript` 第 8 行。手册里 USART1 的时钟来自 APB2，APB1 与 APB2 都是芯片上跑外设的总线，波特率是从 APB2 分出来的（每秒送多少个位），所以要算对波特率，系统时钟就得排在串口的前面，这个次序是手册给的理由，源码里咱们核不到，这样的说法咱们在证据一节里还会见到。

```c
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
```

咱们对着原文说，系统时钟的来源定成了锁相环，总线分频配的是 AHB（往内核与内存送时钟的主总线）不分频，APB1 的那一路是二分频，APB2 的那一路不分频，然后交给了 `HAL_RCC_ClockConfig`。它前面的第 23 到 33 行填好振荡器的参数调 `HAL_RCC_OscConfig`，后面的第 47 到 53 行配 ADC 与 USB 的专用时钟，写法是一样的。三个函数里任何一个返回了非 `HAL_OK` 的值，代码进的就是 `Error_Handler()`。

## 登记串口只挂名字，硬件留到第一次打开

串口的登记代码在 `bsp/stm32/libraries/HAL_Drivers/drivers/` 目录的 `drv_usart.c` 里的 `rt_hw_usart_init`，它占的是第 1205 到 1226 行，咱们看的是第 1212 到 1222 行的循环，生效的配置是 `BSP_USING_UART1`。循环的圈数等于配置里打开的 `BSP_USING_UARTx` 的个数，Blue Pill 只开了 UART1，所以循环跑一趟就完了。每一趟填好的东西有名字、默认配置和操作表，随后的登记活是 `rt_hw_serial_register` 干的，对象挂到了设备框架上，挂完还有一句 `RT_ASSERT(result == RT_EOK)` 在第 1222 行把登记的结果查了一遍。名字 `uart1` 和寄存器信息的出处是 `UART1_CONFIG` 宏，它的位置在 `bsp/stm32/libraries/HAL_Drivers/drivers/config/f1/` 目录，`uart_config.h` 的第 26 到 31 行给出了它。整个函数从头到尾写寄存器的行数是零，登记只是把名字挂上了名单。

> 配置的证据咱们放在这里，板级包 `rtconfig.h` 的第 430 行与第 432 行分别有 `BSP_USING_UART` 和 `BSP_USING_UART1`，`board/Kconfig` 的第 7 到 8 行把它们定成了这块板子的默认选项。

登记的时候框架还留了一手，`components/drivers/serial/` 目录的 `dev_serial.c` 在第 1539 行把 `init` 填成了 `rt_serial_init`，第 1549 行才是登记的调用，而 `rt_device_register`（`components/drivers/core/device.c` 第 67 到 92 行）本身是不调 `init` 的。真正调它的地方在打开设备的 `rt_device_open` 里，咱们把它的第 230 到 245 行贴出来。

```c
    /* if device is not initialized, initialize it. */
    if (!(dev->flag & RT_DEVICE_FLAG_ACTIVATED))
    {
        if (device_init != RT_NULL)
        {
            result = device_init(dev);
            if (result != RT_EOK)
            {
                LOG_E("To initialize device:%.*s failed. The error code is %d",
                      RT_NAME_MAX, dev->parent.name, result);

                return result;
            }
        }

        dev->flag |= RT_DEVICE_FLAG_ACTIVATED;
```

咱们读出它的安排，头一层的 `if` 在第 231 行拦住了激活过的设备，头一步调的是 `device_init`，也就是驱动填进来的那个 `init`，失败的路是打一条 `LOG_E` 日志再返回错误码，成功的路是第 245 行把 `RT_DEVICE_FLAG_ACTIVATED` 置上，设备从此算激活过的。`RT_USING_DEVICE_OPS` 的分支在 Blue Pill 的配置里没有，走的是填函数指针的分支。

控制台是打开串口的人。`src/kservice.c` 的第 207 行调了 `rt_device_open()`，第 208 行把打开的设备记进了 `_console_device`。有一处咱们要留意，它对返回值是不接的，打开失败了也照样把指针指过去，后果咱们放在走不通的小节里看。

## 打开的那一刻，时钟和引脚在 MSP 代码里补齐

打开的动作一路走到 `rt_serial_init`（`dev_serial.c` 第 745 到 764 行），第 760 到 761 行是它调 `serial->ops->configure` 的地方，落到的就是 Blue Pill 的 `stm32_configure`。咱们看 `drv_usart.c` 的第 232 到 238 行，头四行的判断围着 `HAL_UART_Init(&uart->handle)` 转，失败时返回的是 `-RT_ERROR`，生效的配置是 `RT_USING_SERIAL_V1`，证据在板级包 `rtconfig.h` 的第 151 行。

咱们往回翻一点，`stm32_configure` 从第 147 行起做的就是把波特率这类参数填进 `uart->handle.Init`，模式的挑选由四个 `switch` 挨个定下来，最后调用的就是 `HAL_UART_Init`，第 236 到 237 行算的是掩码和超时，第 238 行的返回值是 `RT_EOK`。跟板子有关的时钟和引脚不是 `HAL_UART_Init` 的活，它交给的是 HAL 库留给用户填的那一半，那一半的名字是 MSP。这里的 MSP 说的是 ST 库里的叫法，跟[Cortex-M 的复位向量、入口地址和初始栈指针](../02-reset-and-early-memory/06-reset-vector-and-initial-sp.md)讲过的栈指针寄存器 MSP 没有关系，咱们别把它们混起来。按 ST 库文档 UM1850 的说法，`HAL_UART_Init` 调用的下一个就是 `HAL_UART_MspInit`，咱们在这个提交里只看到调用的地方，实现在咱们的工作副本里找不到，这笔咱们放在证据一节里。

Blue Pill 的 `HAL_UART_MspInit` 在 CubeMX 配置目录里，这批配置的生成者是 ST 的图形化配置工具 CubeMX，它的路径是 `bsp/stm32/stm32f103-blue-pill/board/CubeMX_Config/Src/`，文件的名字是 `stm32f1xx_hal_msp.c`，正文是从第 401 行起的，编译它的证据是 `board/SConscript` 第 9 行。原文咱们分成两块贴，行号各报各的。

```c
void HAL_UART_MspInit(UART_HandleTypeDef* huart)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  if(huart->Instance==USART1)
  {
  /* USER CODE BEGIN USART1_MspInit 0 */

  /* USER CODE END USART1_MspInit 0 */
    /* Peripheral clock enable */
    __HAL_RCC_USART1_CLK_ENABLE();

    __HAL_RCC_GPIOA_CLK_ENABLE();
    /**USART1 GPIO Configuration
    PA9     ------> USART1_TX
    PA10     ------> USART1_RX
    */
```

```c
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* USER CODE BEGIN USART1_MspInit 1 */

  /* USER CODE END USART1_MspInit 1 */
  }
```

咱们把次序念出来，USART1 的外设时钟开在第 410 行，GPIOA 的时钟开在第 412 行，函数按 `huart->Instance` 的值分支，USART1 的分支继续往下走，USART2 和 USART3 是另外的两支，CubeMX 生成的文件三支都在，Blue Pill 用到的是 USART1。引脚的配法咱们也念出来，PA9 配成了复用推挽，PA10 配成了上拉输入，配的动作是填好 `GPIO_InitStruct` 再调 `HAL_GPIO_Init`。引脚复用（同一根引脚接给哪个外设用的安排）在这颗芯片上不写复用编号，F4 那边才有 `AF7` 这样的编号，这个差别咱们后面对照设备树的时候再碰它。

同一份文件的第 66 到 79 行还有一个 `HAL_MspInit`，它是全局的初始化，串口之外的东西也归它管，咱们指出其中的三行，第 72 行开了 AFIO（管引脚复用的那组电路）的时钟，第 73 行开了 PWR（管供电控制的模块）的时钟，第 79 行把 JTAG 的复用关掉了。PWR 的时钟开了，可是这一路往后写 PWR 寄存器的代码没有，咱们拿 `HAL_PWR_` 和 `PWR_CR` 两个词搜过，`board/`、`drv_usart.c`、`drv_common.c` 里的命中是 `stm32f1xx_hal_msp.c` 第 169 行的 `HAL_PWR_EnableBkUpAccess()`，加上配置目录 `Inc/` 一侧的 `stm32f1xx_hal_conf.h` 有四处，后者是开关模块用的宏（第 58 行注释掉的与第 77 行打开的 `HAL_PWR_MODULE_ENABLED`、第 309 与 311 行的 `#ifdef` 和 `#endif`），不是写寄存器的活。`HAL_PWR_EnableBkUpAccess()` 属于 RTC（管日历时钟的模块）的初始化，跟串口无关这一点咱们核过。电源的位置咱们放在这里交代，代码里出现的是开 PWR 的时钟和开外设的时钟，电源域（芯片里可以整体断电的一块区域）是另一类芯片才有的东西，划界的依据在手册里，咱们没读到就不替它们划了。

## U-Boot 把同样的信息写进设备树

轮到 U-Boot 的路线了，板子换成了 STM32F429 Discovery，配置文件的名字是 `configs/stm32f429-discovery_defconfig`，咱们核过的几行有第 2 行与第 12 行的芯片选择、第 13 行的板子选择，第 10 行的 `CONFIG_DEFAULT_DEVICE_TREE="st/stm32f429-disco"` 指定了设备树，第 29 行的 `CONFIG_OF_CONTROL=y` 打开了设备树控制。

串口驱动自己的开关没有在 defconfig 里出现（defconfig 是把一块板子的默认配置逐行写下来的文件），咱们拿 `grep` 搜过 `configs/` 目录，`STM32_SERIAL` 的命中数是零。选它的是 `arch/arm/mach-stm32/Kconfig`（U-Boot 写配置项与依赖关系的描述文件）第 3 到 17 行的 `STM32F4`，它在第 14 行替咱们选了 `STM32_SERIAL`，同一处还替咱们选好了别的帮手，它们的行号是第 5、7、9、10、12 行，`CLK` 管的是时钟框架，`DM_RESET` 管的是复位线框架（复位线是让一个外设回到初始状态的信号），`PINCTRL` 管的是引脚框架，`PINCTRL_STM32` 与 `STM32_RCC` 是这颗芯片自己的驱动，管引脚控制器与时钟控制器的读写。`drivers/serial/Makefile` 第 41 行的 `obj-$(CONFIG_STM32_SERIAL) += serial_stm32.o` 把驱动编进了构建。

设备树这边咱们分两层看，芯片级的节点在 `dts/upstream/src/arm/st/stm32f429.dtsi` 第 480 到 485 行，咱们贴出来。

```dts
		usart1: serial@40011000 {
			compatible = "st,stm32-uart";
			reg = <0x40011000 0x400>;
			interrupts = <37>;
			clocks = <&rcc 0 STM32F4_APB2_CLOCK(USART1)>;
			status = "disabled";
```

咱们念这个节点，`reg` 说的是串口 1 的寄存器从 `0x40011000` 开始、长 `0x400`，驱动靠的是 `st,stm32-uart` 这个字符串跟它对上号，时钟的出处写在 `rcc`（这颗芯片的时钟控制器）名下，`status` 的默认值是关着的。板级的文件把它打开，同目录的 `stm32f429-disco.dts` 第 231 到 235 行里，`pinctrl-0 = <&usart1_pins_a>;` 与 `pinctrl-names = "default";` 指了引脚组和状态名，管引脚复用的框架在 U-Boot 里叫 pinctrl，`status = "okay";` 把节点打开了。

引脚组 `usart1_pins_a` 定义在同目录的 `stm32f4-pinctrl.dtsi` 第 165 到 176 行，咱们把内容念出来，`pins1` 写的是 PA9 用 `STM32_PINMUX('A', 9, AF7)` 推挽输出，`pins2` 写的是 PA10 用 `('A', 10, AF7)`，注释标着 USART1 的发送和接收。复用编号 `AF7` 在 F4 这边是写在设备树里的，F1 那边的代码不写编号，RT-Thread 的 `GPIO_MODE_AF_PP` 对应哪一个编号，两边的手册（RM0008 与 RM0090 的 GPIO 章节）才说了算，咱们核不到对应的关系，就照实记下了。节点里有两个属性咱们找不到，它们的名字是 `resets` 与 `power-domains`，所以复位线和电源域在这块板子上没有实际的动作，相关的代码咱们读到的时候会看到它们落空。`arch/arm/dts/stm32f429-disco-u-boot.dtsi` 第 121 到 132 行给 `pinctrl` 节点和 `usart1_pins_a` 加了 `bootph-all`，意思是 U-Boot 自己运行的时候也要用这段。

## 探测的时候，框架和驱动各做各的一段

驱动的声明在 `drivers/serial/serial_stm32.c` 第 271 行的 `U_BOOT_DRIVER(serial_stm32)` 里，它挂了两个入口，`.of_to_plat` 管的活是从设备树取数据，`.probe` 管的活是真正碰硬件。绑定（把驱动和设备对上号）是扫描设备树时做的，细节归[板级代码和设备树：启动程序怎么知道板上有什么](19-board-code-and-device-tree.md)的那一篇里，咱们本篇从数据到手的地方讲起。

取数据的函数是第 249 到 261 行的 `stm32_serial_of_to_plat`，咱们把它的动作念出来，`dev_read_addr` 从设备树节点的 `reg` 属性把基地址读了出来，存进了 `plat->base`，读不到的分支返回 `-EINVAL`，末尾的返回值是 0。这一步的活不碰任何寄存器，它做的是把设备树里写的数搬进了驱动自己的结构体。

真正调 `probe` 的是 `drivers/core/device.c` 的 `device_probe()`，咱们跟着它的次序走。它开头调的是第 503 行的 `device_of_to_plat`，接着第 509 行把父设备探测了，第 523 行把激活标志置上了，第 525 到 531 行是电源域的关口，条件齐了才调 `dev_power_domain_on`。

电源域在这个提交里是空转的，这块板的 defconfig 没开 `POWER_DOMAIN`（管电源域框架的开关），所以那一段是不会执行的。走到第 548 到 553 行的时候，框架给设备选 `default` 的引脚状态，然后第 587 到 591 行才轮到驱动的 `probe`，第 604 到 608 行是通知事件加返回 0 的地方，引脚与探测的细节后面几段咱们都会展开。中间第 555 到 585 行还有 IOMMU（把设备地址翻译给总线的一层）、DMA 约束（限定设备能直接访问哪段内存的检查）、uclass（U-Boot 把同类设备归成一类的框架层，后面第 232 行细讲）的 pre_probe 和 `clk_set_defaults`（给设备接上时钟默认配置）四样，这一批的细节本篇不展开，咱们留给[U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备](20-u-boot-bind-and-probe.md)的那一篇里。

驱动的 `probe` 是 `stm32_serial_probe`，原文咱们分成两块贴，第 219 到 222 行等发送完成的代码跳过不贴，头一块的行号是第 205 到 218 行，第二块的行号从第 224 到 239 行接着，各报各的。

```c
	ret = clk_get_by_index(dev, 0, &clk);
	if (ret < 0)
		return ret;

	ret = clk_enable(&clk);
	if (ret) {
		dev_err(dev, "failed to enable clock\n");
		return ret;
	}

	/*
	 * before uart initialization, wait for TC bit (Transmission Complete)
	 * in case there is still chars from previous bootstage to transmit
	 */
```

前一块咱们念完了，`clk_get_by_index` 取的是设备树 `clocks` 属性里的时钟，取不到的分支就返回负值，时钟的开关是 `clk_enable`，失败的路是打一条 `dev_err` 再返回。接着的注释说的是等 TC 位（发送完成标志），为的是把启动链的上一段没发完的字发完，等待的代码在第 219 到 222 行，咱们没有贴。

```c
	ret = reset_get_by_index(dev, 0, &reset);
	if (!ret) {
		reset_assert(&reset);
		udelay(2);
		reset_deassert(&reset);
	}

	plat->clock_rate = clk_get_rate(&clk);
	if (!plat->clock_rate) {
		clk_disable(&clk);
		return -EINVAL;
	};

	_stm32_serial_init(plat->base, plat->uart_info);

	return 0;
```

后一块的活咱们一笔一笔念，复位线是 `reset_get_by_index` 取的，取到了就 `reset_assert` 按住它，隔 2 微秒的 `reset_deassert` 把它松开，外设就能从已知的状态开始了。频率是 `clk_get_rate` 读回来存进 `plat->clock_rate` 的，读到 0 的分支关掉时钟返回 `-EINVAL`，最后的 `_stm32_serial_init` 才是写串口寄存器的地方。这块板子的设备树没有写 `resets`，所以复位的那一段在这里是空转的，取不到的分支就整段跳过，这跟代码的写法对得上。引脚的事框架已经做完了，驱动的 `probe` 里没有调 `pinctrl_select_state` 的行，咱们查过。

公共代码的层在 U-Boot 里叫 uclass（驱动模型里同一类设备的公共层），咱们数过，时钟、复位、引脚、电源域各有一个自己的 uclass。时钟的例子咱们拿来看它怎么落到寄存器，`clk_enable` 的分支在 `drivers/clk/clk-uclass.c` 第 709 到 712 行，这块板子的配置没开 `CLK_CCF`（把时钟交给公共时钟框架管的开关），走的是调时钟驱动 `ops->enable` 的分支。最终写寄存器的是 `drivers/clk/stm32/clk-stm32f.c` 第 604 到 616 行的 `stm32_clk_enable`，它在第 613 行执行的是 `setbits_le32(&regs->ahb1enr + offset, BIT(bit_index))`，偏移和位号是把 `clk->id` 除以 32 得出来的，注册驱动的那一行是第 727 行的 `U_BOOT_DRIVER(stm32fx_clk)`。

复位的那一侧咱们也核过，`drivers/reset/stm32/` 目录的 `stm32-reset-core.c` 第 59 到 67 行的两个函数都转到 `stm32_reset_update`，它写完寄存器之后的等待用的是 `readl_poll_timeout`，等的目标是对应的位真的清掉（第 47 到 54 行），不过这块板子的设备树没有 `resets`，这一侧在运行里就没有动作了。pinctrl 驱动 `drivers/pinctrl/pinctrl_stm32.c` 的操作表在第 537 到 541 行按 `PINCTRL_FULL`（把引脚框架的完整版打开的开关）二选一，开着填的是 `set_state`，没开填的是 `set_state_simple`，注册的行是第 571 行的 `U_BOOT_DRIVER(pinctrl_stm32)`，框架选到 `default` 状态时调的就是表里填下的项。这块板子按默认值推断没开 `PINCTRL_FULL` 的话，走的就是 `set_state_simple` 的分支，这个推断咱们没有构建验证，跟证据一节里记的是同一笔。电源域那边的公共层在 `drivers/power/domain/` 一层里，`dev_power_domain_on` 的本体是 `dev_power_domain_ctrl(dev, true)`，数一数节点里的 `power-domains` 属性有几个，有的那几个就逐个去开，找不到电源域驱动的时候打 `dev_warn` 返回 0。这块板子的配置没开、节点也没写属性，所以这一段两头都落空了，咱们把它交代清楚就算看完。

## 几种走不通的情形

头一种卡住的方式出在系统时钟上，`HAL_RCC_OscConfig`、`HAL_RCC_ClockConfig`、`HAL_RCCEx_PeriphCLKConfig` 里有任何一个返回了非 `HAL_OK` 的值，代码进的就是 `Error_Handler()`。它其实是个宏，展开的写法在 `bsp/stm32/libraries/HAL_Drivers/` 目录的 `drv_common.h` 第 28 行，真正干活的 `_Error_Handler` 在 `drv_common.c` 第 144 行打一条 `LOG_E` 日志，第 145 到 147 行是 `while (1) {}` 的死循环。日志的出口在更早的控制台那里，那一步咱们没有走到，断言就不下了。

接着咱们数第二种，失败的源头是串口自己，它走的是一条安静的路，`HAL_UART_Init` 返回的不是 `HAL_OK`，返回 `-RT_ERROR` 的就是 `stm32_configure`（第 232 到 235 行），`rt_serial_init` 第 761 到 763 行做的是把它原样往上传，`rt_device_open` 第 235 到 242 行的动作是打一条 `LOG_E` 再把错误码返回去。到了 `rt_console_set_device` 这里断了线，它对返回值是不接的，第 208 行照样把 `_console_device` 指了过去，控制台的指针指向了一个没初始化成的设备，后果咱们在上面留过话，这里兑现了。

第三种咱们数到 U-Boot 一侧，时钟拿不到的后果要重一些，情形在咱们手里再分两种，一种出在 `clk_get_by_index` 的负值上，另一种出在 `clk_enable` 的非零返回上，错误是原样往上传的，`device_probe` 第 615 到 620 行的收尾把 `DM_FLAG_ACTIVATED` 清掉、设备释放、错误码往上返，串口在这一轮启动里就没了。

最后一种咱们留给引脚，它的失败跟前面的性质不一样，`pinctrl_select_state` 返回的值不是 0 也不是 `-ENOSYS`，框架的动作是打一条 `log_debug`，不做 `goto fail` 的动作，接着走到的就是驱动的 `probe`。引脚的失败不拦路，拦路的是时钟的失败，谁拦谁不拦的不对称咱们对过代码，是源码里写着的。

## 终点与交接

RT-Thread 的路线走到头了，咱们清点一遍。接过来的有能用的栈与全局数据（编三备齐的），中断的关闭不算交接来的，它是 `rtthread_startup()` 进门以后自己动手关的，动手的那一行是第 244 行。

改掉的东西咱们按次序报，系统时钟与总线分频是 `board.c` 第 14 到 54 行改的，AFIO 与 PWR 的时钟是 `stm32f1xx_hal_msp.c` 第 72 到 73 行开的，JTAG 的复用是它第 79 行关的，USART1 与 GPIOA 的时钟和 PA9、PA10 的模式是第 410 到 425 行配的，USART1 自己的寄存器是 `HAL_UART_Init` 写的，它的实现没在仓库里。留给下一段的东西咱们算在 `uart1` 身上，登记与打开的活都完成了，控制台指向了它（`drv_common.c` 第 241 行与 `kservice.c` 第 208 行），`rt_hw_board_init` 返回以后 `rt_show_version()` 的字就有地方送了（`components.c` 第 252 行）。

U-Boot 一侧的清点咱们也做一遍。接过来的有绑定好的驱动与设备，有填好的 `plat->base`（`serial_stm32.c` 第 258 行），有探测过的父设备（`device.c` 第 509 行）。改动的清单咱们按次序报，PA9、PA10 的复用是 `device.c` 第 549 行选 `default` 状态配的，USART1 的外设时钟是 `serial_stm32.c` 第 209 行开的，频率是 `clk_get_rate` 读出来存进 `plat->clock_rate` 的（第 231 行），串口寄存器是第 237 行的 `_stm32_serial_init` 写的。

留给下一段的是激活标志和能用的串口，设备身上标的是 `DM_FLAG_ACTIVATED`（`device.c` 第 523 行），第 608 行返回的 0 说明 `probe` 走完了，`putc` 与 `getc` 从此可以用了。复位与电源域在这块板子上的动作是零，原因咱们在设备树小节里写过，就不重复了。

同一个 USART1 在两边的写法咱们摆在一起看过了，RT-Thread 把时钟和引脚写进了 C 代码，U-Boot 把它们写进了设备树，公共的次序是一样的，时钟的开启要排在读寄存器以前，引脚的配置要排在用引脚以前。复用编号的对应关系（F1 的 `GPIO_MODE_AF_PP` 与 F4 的 `AF7`）手册才说了算，咱们核不到，本篇就不越界了。

## 证据与没核到的事

证据的话咱们照实交代，本篇只看了源码，RT-Thread 与 U-Boot 咱们都没有构建过，QEMU 与真正的开发板上没有留下运行的痕迹，这一点咱们照实说。

- `HAL_UART_Init` 会调 `HAL_UART_MspInit` 的说法、`HAL_Init` 做了什么、`HAL_MspInit` 由谁调，三件事的出处是 ST 的库文档 UM1850，咱们的工作副本里没有 HAL 库的源码，只看到了调用的地方，没有看到实现。
- USART1 的时钟来自 APB2、波特率从 PCLK2（APB2 总线的时钟信号）分出来的依据是参考手册 RM0008 的时钟树与 USART 章节，源码里咱们核不到。
- `__HAL_RCC_USART1_CLK_ENABLE()` 写的是哪个寄存器的哪一位，它的头文件不在工作副本里，咱们只说它开了外设时钟，不写位的定义。
- 复位以后外设的时钟默认是关着的，依据是 RM0008 里 RCC 寄存器的复位值，这一条咱们在起点一节用过。
- `CLK_CCF`、`PINCTRL_FULL`、`POWER_DOMAIN` 的默认值在 defconfig 里没有显式的 `=n` 行，没开的判断是按 Kconfig 的默认值推断的，构建的验证咱们没有做。
- `pinctrl_select_state` 的完整实现与 `stm32_pinctrl_set_state` 写 GPIO 寄存器的那一步，本篇只走到框架调用了它，里面的代码咱们没有展开。

编四的头一篇咱们走到了头，外设从不可访问变成了可访问，时钟、复位、引脚、电源的次序也见了实物。下一篇咱们读的是[外部 DRAM 怎么带起来：内存控制器配置与读写训练](15-bring-up-dram.md)，芯片外面的那块大内存叫外部 DRAM（内存颗粒），带它的是内存控制器，读写训练怎么做、失败了怎么办，那一篇里有咱们要看的东西。
