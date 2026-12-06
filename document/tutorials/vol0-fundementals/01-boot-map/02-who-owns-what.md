---
title: "02 · 芯片固件、启动程序和应用各管什么"
description: "读 MCUboot 的 Zephyr 移植层，从 boot_go() 到跳转到应用向量表的那一行，看清启动程序负责到哪儿、应用从哪儿接手。"
chapter: 1
order: 2
platform: mcuboot
difficulty: beginner
language: c
tags:
  - mcuboot
  - bootloader
  - cortex-m
  - handover
---

# 芯片固件、启动程序和应用各管什么

本篇假设咱们会 C 的基本语法，读过 [bootflint 旅程](../../../journey/index.md)里带咱们写最小固件、点亮串口的那一章也行（bootflint 是咱们自己在写的启动程序（bootloader）），手边有 MCUboot 和 RT-Thread 的源码工作副本，前者指的是一个开源的启动程序库，管的是固件镜像的校验、选择和换版，后者指的是一个开源的实时操作系统。本篇读的 MCUboot 建在 Zephyr 上，这个 Zephyr 也是一个开源的实时操作系统，MCUboot 专为 Zephyr 写的那一层叫移植层（源码所在的目录是 `boot/zephyr/`），最后跳转到应用的那一步由移植层来做。工作副本是浅克隆的，也就是只拉了最近的几个提交，子模块是一份也没拉的，它指的就是主仓库引用着的另一个仓库，所以笔者也没有构建过 MCUboot 和 RT-Thread 的源码。

上一篇咱们跟着[从复位到首个任务或内核入口：一条启动链怎么划段](01-splitting-the-boot-chain.md)把启动链（复位以后依次把处理器交下去的那一串程序）划成了几段，划段的依据是谁把处理器交给谁。上一篇讲了每一条链里启动那一段接到什么、改了什么、留下什么，也指了交接落在哪几行。本篇咱们就往里走一步，拿 MCUboot 的 Zephyr 移植层当样本，看启动程序和应用之间的分界能不能在源码里指到某一行上。

笔者读的是 MCUboot 的提交 `e78d55046bc3`，走的是 Zephyr 移植层 `boot/zephyr/`，应用这一边笔者读的是 RT-Thread 提交 `b3e0697cd21d` 的 `src/components.c`。起点是 `boot/bootutil/src/loader.c` 第 2757 行的 `boot_go()`，终点分成了两处，启动程序（MCUboot）这边停在 `boot/zephyr/arch/arm.c` 的第 227 行，应用（RT-Thread）走到 `src/components.c` 第 283 行的 `rt_system_scheduler_start()`。本篇里所有的行号都对着上面说的提交。

芯片固件（片内启动 ROM、传统 BIOS、UEFI 固件都算）把处理器交给 MCUboot 的那一步，笔者在本篇不展开，因为工作副本里没有那一段的源码。芯片固件自己是怎样选下一段的，咱们留到[片内启动 ROM、传统 BIOS 与 UEFI 固件怎样选下一段](../02-reset-and-early-memory/07-how-firmware-picks-the-next-stage.md)的那一篇里，芯片固件的事都在那里。

## 进入 `boot_go()` 的时候，Zephyr 内核已经在跑

本篇的样本是 MCUboot 的 Zephyr 移植层，源码就是上面说的 `boot/zephyr/` 目录。本篇读的 MCUboot 是跑在 Zephyr 内核上的，和上一篇里在裸机上跑的 bootflint 是不一样的，所以进入启动程序的核心逻辑时，处理器跑的已经是 Zephyr 内核了。咱们看 `boot/zephyr/main.c` 的开头，第 363 行以前有按引脚和配置进救援（所有镜像都不能用时还能进的那一段）、开 USB DFU（通过 USB 线接收新镜像）的条件分支，过了那些分支才进 `main()` 的正文，`main()` 自己是 Zephyr 内核里的一个线程。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，文件是 `boot/zephyr/main.c` 的整个文件，生效的配置是 `boot/zephyr/prj.conf`，再加上 Zephyr 板级的 defconfig。

Flash 驱动在这时也可用了，因为 `boot/zephyr/prj.conf` 的第 14 行写着 `CONFIG_FLASH=y`。本篇用到的几个开关里，`CONFIG_ARM` 为真的时候，`boot/zephyr/CMakeLists.txt` 第 76 到 77 行把 `arch/arm.c` 编进了启动程序，而 `CONFIG_CPU_CORTEX_M` 让 `arm.c` 第 22 行包含了 `cmsis_core.h`。板级的 defconfig 在工作副本里是没有的，所以笔者按 Kconfig 的默认值来讲，Kconfig 是 Zephyr 用来描述每个配置选项和默认值的文件，而 defconfig 是一块板子已经选好的一组配置，具体板子覆盖了没有，列在结尾的待验证项里。

MCUboot 在 `boot_go()` 里是不假设中断开还是关的，到了 `do_boot()` 才关，这件事笔者留到跳转那一段再讲。

## 设计说明把启动程序分成“库”和“启动程序”两个包

咱们看 MCUboot 自己的文档，它对分界的说法很直白。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，`docs/design.md` 的第 32 到 42 行，文档是不需要配置的。

```text
MCUboot comprises two packages:

* The bootutil library (boot/bootutil)
* The boot application (each port has its own at boot/<port>)

The bootutil library performs most of the functions of a bootloader.  In
particular, the piece that is missing is the final step of actually jumping to
the main image.  This last step is instead implemented by the boot application.
Bootloader functionality is separated in this manner to enable unit testing of
the bootloader.  A library can be unit tested, but an application can't.
Therefore, functionality is delegated to the bootutil library when possible.
```

咱们读到的意思是，其中 `boot/bootutil` 是库的部分，启动程序的大部分工作都在库里做，而只有“真的跳到主镜像”的最后一步不在。每个移植目录 `boot/<port>/` 里的启动程序只做最后这一步。文档给的理由是单元测试，库是能测的，启动程序这一包是没法测的。

于是咱们手上有了两边的名字：库负责的是决定“启动哪一份”，启动程序负责的是“把处理器交出去”。下面咱们就从库这一头读起。

## `boot_go()` 调进 `context_boot_go()`，按换版类型决定要不要换版

库这一侧的入口是 `boot_go()`，咱们从它开始。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，`boot/bootutil/src/loader.c` 的第 2756 到 2768 行，生效的配置是 `MCUBOOT_IMAGE_NUMBER`，它在 `boot/bootutil/include/bootutil/bootutil.h` 第 40 到 43 行里没定义的时候取 1。

```c
fih_ret
boot_go(struct boot_rsp *rsp)
{
    FIH_DECLARE(fih_rc, FIH_FAILURE);

    boot_state_init(&boot_data);

    FIH_CALL(context_boot_go, fih_rc, &boot_data, rsp);

    boot_state_clear(&boot_data);

    FIH_RET(fih_rc);
}
```

函数体咱们数下来只有四步。`boot_state_init()` 把全局状态 `boot_data` 初始化了，`FIH_CALL()` 调了 `context_boot_go()`，`boot_state_clear()` 把状态清掉了，`FIH_RET()` 返回了结果。`rsp` 这个参数是输出用的，它的类型是 `struct boot_rsp`，而 `context_boot_go()` 会把它填上。

`fih_ret` 是 MCUboot 为了抵抗故障注入（故意扰乱处理器让它算错的手法）而用的返回值类型，`FIH_CALL` 和 `FIH_RET` 是配套的宏，咱们在这里把它当普通的“调用并取返回值”读就行了。咱们再往下看的 `struct boot_rsp` 里只有三样东西，出处是 `bootutil.h` 的第 53 到 63 行，里面装的是镜像头的指针（镜像头是镜像开头描述它自己的那一段）、Flash 的设备号，以及镜像在 Flash 里的偏移。库只告诉了调用方“启动哪里”，自己是不跳的。

`boot_go()` 调的 `context_boot_go()` 才是库做决定的地方，咱们接着看它。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，`boot/bootutil/src/loader.c` 的第 2068 到 2079 行，生效的配置是 `BOOT_IMAGE_UPGRADE_MODE`，`boot/zephyr/Kconfig` 第 617 到 621 行给的默认值是 `BOOT_SWAP_USING_SCRATCH`。

```c
        switch (BOOT_SWAP_TYPE(state)) {
        case BOOT_SWAP_TYPE_NONE:
            break;

        case BOOT_SWAP_TYPE_TEST:
            /* fallthrough */
        case BOOT_SWAP_TYPE_PERM:
            if (check_downgrade_prevention(state) != 0) {
                /* Downgrade prevented */
                BOOT_SWAP_TYPE(state) = BOOT_SWAP_TYPE_NONE;
                break;
            }
```

咱们走进这段代码的时候，换版类型已经由前面的代码定好了，笔者看到它放在 `BOOT_SWAP_TYPE(state)` 里。换版类型是 MCUboot 给这次启动贴的标签，它的六个取值笔者列成一张表，中文名和宏名咱们对着看。表里提到的槽位，说的是 MCUboot 里存放一份镜像的位置，主槽是平时启动的一份，而副槽是另外一份，副槽里的镜像无效时会被擦掉。本篇讲的默认换版模式下，换版说的就是主槽和副槽里的镜像对调。

| 中文名 | 宏名 |
|------|------|
| 不换版 | `BOOT_SWAP_TYPE_NONE` |
| 试新版 | `BOOT_SWAP_TYPE_TEST` |
| 换到新版 | `BOOT_SWAP_TYPE_PERM` |
| 回退旧版 | `BOOT_SWAP_TYPE_REVERT` |
| 副槽镜像坏了 | `BOOT_SWAP_TYPE_PANIC` |
| 失败 | `BOOT_SWAP_TYPE_FAIL` |

上面贴的代码咱们只看到了头两段，第二段贴了一半，而完整的 `switch` 里有五个 `case` 标签、四段代码和一个 `default`。不换版（`BOOT_SWAP_TYPE_NONE`）的分支里什么都没有，代码就直接往下走了。试新版和换到新版则在两者共用的那一段里查降级防护（拦住换回旧版本的那项检查），拦下来了就改回不换版，查过了以后才落到回退旧版的代码。试新版的时候，MCUboot 照样做的还是换版，本篇不展开它和换到新版的区别。

回退旧版（`BOOT_SWAP_TYPE_REVERT`）的代码咱们接着看，它占的是第 2080 到 2087 行，开头调的是钩子 `boot_perform_update_hook`，而钩子是 MCUboot 留给移植层插手的回调函数，它的默认实现只返回 `BOOT_HOOK_REGULAR`，返回了这个值才真的调 `boot_perform_update()`。第 2089 到 2098 行是回退旧版分支的收尾：

```c
            if (rc != 0 && BOOT_SWAP_TYPE(state) != BOOT_SWAP_TYPE_PANIC) {
                /* The swap or copy did not complete. Don't boot; the
                 * upgrade is resumed or retried on the next boot.
                 */
                BOOT_LOG_ERR("Image upgrade failed; Image=%u",
                             BOOT_CURR_IMG(state));
                FIH_SET(fih_rc, FIH_FAILURE);
                goto out;
            }
            break;
```

如果 `boot_perform_update()` 返回了非零，代码这时打的是一行错误日志，把返回值设成了 `FIH_FAILURE`，然后就 `goto out` 了。注释说明了不启动的理由，而下次启动会接着做或者重做换版。失败（`BOOT_SWAP_TYPE_FAIL`）的分支是从第 2100 行起的，笔者在本篇不展开。

库在这一段里改的是 Flash 和结构体，是没有碰处理器的。到 `context_boot_go()` 返回的时候，“决定启动哪一份”的工作就结束了，接下来的代码咱们就要到启动程序那一包里去找了。

## Zephyr 移植层的 `main()` 拿到返回值以后做什么

咱们从 `boot/zephyr/main.c` 开始读，从这里起代码就属于启动程序那一包了。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，`boot/zephyr/main.c` 的第 363 到 367 行，生效的配置是 `CONFIG_ARM` 和 `CONFIG_MCUBOOT_LOG_LEVEL_INF`（`boot/zephyr/prj.conf` 第 25 行）。

```c
    BOOT_HOOK_GO_CALL_FIH(boot_go_hook, FIH_BOOT_HOOK_REGULAR, fih_rc, &rsp);
    if (FIH_EQ(fih_rc, FIH_BOOT_HOOK_REGULAR)) {
        FIH_CALL(boot_go, fih_rc, &rsp);
    }
    BOOT_LOG_DBG("Left boot_go with success == %d", FIH_EQ(fih_rc, FIH_SUCCESS) ? 1 : 0);
```

`BOOT_HOOK_GO_CALL_FIH` 给了钩子 `boot_go_hook` 一次接管的机会，钩子返回 `FIH_BOOT_HOOK_REGULAR` 的时候表示不接管，于是咱们看到 `main()` 里的代码正常地调了 `boot_go()`。再往下的第 430 到 431 行是失败的出口，那里判的是 `FIH_NOT_EQ(fih_rc, FIH_SUCCESS)`，成立了就打 `Unable to find bootable image`。所以 `boot_go()` 返回了失败的时候，启动程序按配置进串口救援或者 USB DFU 的救援，两样都没配的话就走到 `FIH_PANIC`（第 450 行）。`FIH_PANIC` 的定义在 `boot/bootutil/include/bootutil/fault_injection_hardening.h` 第 142 到 144 行，开了 `FIH_ENABLE_GLOBAL_FAIL` 的时候是 `fih_panic_loop()`，否则的话是 `while (1) {}`。笔者在本篇里把后一种情况叫“原地停住”，它是不复位的。

成功的时候，库交给启动程序这一包的是填好的 `struct boot_rsp`，它的三个字段到了 `do_boot()` 里会被加成一个地址，下面咱们就去读 `do_boot()`。

## `do_boot()` 把 `struct boot_rsp` 的字段加成应用向量表的地址

`do_boot()` 是 Zephyr 移植层里真的跳转的函数，咱们来看它。它归的是启动程序这一包，而不归库。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，`boot/zephyr/arch/arm.c` 的第 68 到 73 行，生效的配置是 `CONFIG_ARM`（`boot/zephyr/CMakeLists.txt` 第 76 到 77 行）和 `CONFIG_CPU_CORTEX_M`（`arm.c` 第 22 行）。

笔者注意到函数开头的第 68 到 73 行只声明了一个 `static` 的 `vt`，注释说了原因：下面的代码要改栈指针，`vt` 是不能待在栈上的。咱们再读第 78 到 81 行的注释，它说的是镜像开头就是 ARM 向量表，开头的两个字是初始栈指针和复位向量。`struct arm_vector_table` 在 Cortex-M 上就只有开头的两个字，出处是 `arm.c` 的第 52 到 55 行。

默认没开 `MCUBOOT_RAM_LOAD` 的时候，咱们走的是第 87 到 100 行，因为 `boot/zephyr/prj.conf` 是没有把它打开的：

```c
	uintptr_t flash_base;
	int rc;

	/* Jump to flash image */
	rc = flash_device_base(rsp->br_flash_dev_id, &flash_base);
	if (rc != 0) {
		BOOT_LOG_DBG("Error getting flash device base. rc = %d", rc);
		FIH_PANIC;
	}

	vt = (struct arm_vector_table *)(flash_base +
					 rsp->br_image_off +
					 rsp->br_hdr->ih_hdr_size);
#endif
```

`flash_device_base()` 用 `rsp` 里的设备号查到了 Flash 的基地址，查不到就原地停住了，这一步笔者核过第 91 到 95 行。基地址加上镜像的偏移 `br_image_off`，再加上镜像头的大小 `ih_hdr_size`，得到的就是应用向量表的地址。第 83 到 86 行是 `MCUBOOT_RAM_LOAD` 的分支，它用镜像头里的 `ih_load_addr` 当地址，默认是不走的。库填的 `rsp` 到这里被加成了一个地址，它指向的是镜像头后面紧挨着的两个字。

## `do_boot()` 关中断、换栈指针、跳到复位向量

咱们在同一个函数里往下读，第 150 到 152 行做的是关中断。出处是 MCUboot 的仓库，它的提交是 `e78d55046bc3`，`boot/zephyr/arch/arm.c` 的第 150 到 152 行，这三行编进去的条件是没开 `CONFIG_MCUBOOT_CLEANUP_ARM_CORE`（`boot/zephyr/Kconfig` 第 528 到 531 行，默认的值是 `y`）。

笔者把这三行的 `irq_lock()` 和前面第 126 到 148 行对着看。开了 `CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 的时候，第 126 到 148 行已经做完了关中断、清 MPU（内存保护单元）、清栈限制寄存器，其中关中断是第 127 行的 `cleanup_arm_interrupts()`。接下来的是第 160 到 162 行，编进去的条件是开了 `CONFIG_BOOT_INTR_VEC_RELOC`（`boot/zephyr/Kconfig` 第 1183 到 1189 行），那里在 `CONFIG_CPU_CORTEX_M_HAS_VTOR` 下写的是 `SCB->VTOR = (uint32_t)vt;`。

`VTOR` 是向量表的偏移寄存器，写了它就是改了向量表所在的地址。第 160 到 162 行外面包着的是默认为 `n` 的 `#ifdef CONFIG_BOOT_INTR_VEC_RELOC`。同一处的第 163 到 167 行还有一支 `#else`，在 `CONFIG_CPU_CORTEX_M_HAS_VTOR` 和 `CONFIG_SW_VECTOR_RELAY` 都开了的时候会写 `SCB->VTOR = (uint32_t)__vector_relay_table;`，而 `CONFIG_SW_VECTOR_RELAY` 默认也是没开的，所以后者也是不走的。默认配置把两支都关上了，笔者看到 MCUboot 也就不写 `VTOR`，向量表地址是留给应用自己的启动代码去改的。

然后第 170 到 172 行换了栈指针，第 226 到 228 行做的是跳转，而两处在 `CONFIG_CPU_CORTEX_M` 下都是无条件的，笔者把两块贴在一起：

```c
#ifdef CONFIG_CPU_CORTEX_M
	__set_MSP(vt->msp);
#endif
```

```c
#ifdef CONFIG_CPU_CORTEX_M
	((void (*)(void))vt->reset)();
#else
```

`__set_MSP(vt->msp)` 把栈指针 `MSP` 换成了应用向量表第 0 字的值。第 227 行把向量表的第 1 字当函数指针调用，这个字放的就是复位向量。至于 Cortex-M 复位的时候硬件怎样从向量表里取开头的两个字，咱们手头的源码里只有 `arm.c` 第 78 到 81 行的注释是按这个理解写的。硬件本身是怎么做的，咱们留到[Cortex-M 的复位向量、入口地址和初始栈指针](../02-reset-and-early-memory/06-reset-vector-and-initial-sp.md)的那一篇里，硬件这边本篇就不碰了。

咱们要找的分界就是第 227 行。在第 171 行以前的那些行上，栈还是 MCUboot 的，第 171 行以后栈就换成应用的了，MCUboot 的局部变量全部作废。第 227 行执行完了以后，处理器跑的就是应用的复位向量。`do_boot()` 是没有返回路径的，第 227 行的调用不会再落回它自己的下一行。`boot/zephyr/main.c` 第 485 到 489 行的 `Never should get here` 是防呆用的，防的就是万一 `do_boot()` 返回了、回到了 `main()` 的情况。第 229 到 234 行是 Cortex-R 的分支，笔者在本篇不展开。

## 失败以后走到哪

### 换版做到一半失败，不启动，等下次复位

这一回失败的起点在库的 `loader.c` 里，收场在移植层：`boot_perform_update()` 返回了非零，并且换版类型也不是副槽镜像坏了（`BOOT_SWAP_TYPE_PANIC`）。笔者看到代码走到 `boot/bootutil/src/loader.c` 的第 2089 到 2098 行，打出了 `Image upgrade failed; Image=%u`，返回值被设成了 `FIH_FAILURE`。到了 `boot/zephyr/main.c` 的第 430 行，启动程序打出的是 `Unable to find bootable image`，配了救援的话就进救援，没配的话就走到 `FIH_PANIC`，默认没开 `FIH_ENABLE_GLOBAL_FAIL` 的时候它就是 `while (1) {}`，也就停在了里面。注释说了下次启动会接着做或者重做。

### 主槽镜像的魔数不对

魔数是镜像头里一个固定的标识值。这一回是主槽镜像头的 `ih_magic` 不等于 `IMAGE_MAGIC` 的时候触发的，而且前提是没开 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 这个选项。笔者核对的是 `boot/bootutil/src/loader.c` 的第 2188 到 2195 行，那里的 `if` 成立了，打出了 `Bad image magic`，返回了失败，然后和上一种没配救援时的走向相同，也走到了 `FIH_PANIC`。注释说这是为了防止跳进空 Flash 的。

### 查不到 Flash 基地址

`flash_device_base()` 返回了非零的话，这一回笔者看到停住的地方在 `boot/zephyr/arch/arm.c` 的第 91 到 95 行，那里打出的是一行 `DBG` 级的日志，默认的 `INF` 级是看不到的，然后就直接 `FIH_PANIC` 了。这里已经在库的外面了，所以 MCUboot 走到这里只剩 `FIH_PANIC` 一条路。

## 跳转那一刻的状态，和 `rtthread_startup()` 开头的第一件事

进入 `boot_go()` 的时候接到的东西，咱们在开头的小节已经说过了，下面笔者只记改了什么、留下了什么。

`context_boot_go()` 走完了以后，笔者记下的改动有这些：

- Flash 可能被改过，因为换版类型是试新版（`BOOT_SWAP_TYPE_TEST`）、换到新版（`BOOT_SWAP_TYPE_PERM`）、回退旧版（`BOOT_SWAP_TYPE_REVERT`）之一时，`boot_perform_update()` 会动主槽和副槽。
- 栈上的 `boot_status`，也就是换版过程中记录进度的结构体，被清零了（`boot/bootutil/src/loader.c` 第 2233 到 2237 行，`MCUBOOT_ENC_IMAGES` 和 `MCUBOOT_SWAP_SAVE_ENCTLV` 任一开了就用 `bootutil_wipe_memory`，否则用 `memset`），然后调了 `boot_close_all_flash_areas()`（第 2239 行）。注释给的理由是这个结构可能存过明文密钥。

第 227 行跳转的那一刻，笔者整理出来留给下一段的状态是这些，后面读 RT-Thread 接手时咱们要对着它们看：

- 栈指针是应用向量表第 0 字的值（第 171 行）。
- 中断关着（第 127 行 `cleanup_arm_interrupts()` 或第 151 行 `irq_lock()`）。
- `VTOR` 默认没改（`CONFIG_BOOT_INTR_VEC_RELOC` 默认 `n`），指向的还是 MCUboot 的向量表。
- `CONTROL` 寄存器（决定栈和特权模式的寄存器）清零（第 176 行，`CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 下）。
- 处理器在应用向量表第 1 字指向的地址上执行（第 227 行），MCUboot 的代码不会再回来。

应用接手的时候向量表地址还是指着 MCUboot 的，所以咱们看到它得在开中断以前自己把 `VTOR` 改掉，不然的话中断一开就会进 MCUboot 的处理函数。

应用这一边笔者拿 RT-Thread 做样本。出处是 RT-Thread 的仓库，它的提交是 `b3e0697cd21d`，`src/components.c` 的第 239 到 249 行，生效的配置是 `RT_USING_USER_MAIN`（`bsp/stm32/stm32f103-blue-pill/rtconfig.h` 第 124 行）。

```c
int rtthread_startup(void)
{
#ifdef RT_USING_SMP
    rt_hw_spin_lock_init(&_cpus_lock);
#endif
    rt_hw_local_irq_disable();

    /* board level initialization
     * NOTE: please initialize heap inside board initialization.
     */
    rt_hw_board_init();
```

函数开头笔者看到的是关中断 `rt_hw_local_irq_disable()`，然后调的是板级初始化 `rt_hw_board_init()`，`rt_hw_board_init()` 本身标成了 `rt_weak`。弱符号的意思是板级代码可以替换它。STM32 上的实现在 `bsp/stm32/libraries/HAL_Drivers/drv_common.c` 的第 191 到 212 行，调了 `HAL_Init()`、`SystemClock_Config()`，并在 `RT_USING_HEAP` 下初始化了堆。第 255 到 277 行依次初始化了定时器、调度器、`main` 线程、定时器线程和空闲线程，而第 280 行还有一句 `rt_thread_defunct_init()`，它初始化的是回收已结束线程的那一部分。函数最后走到的是第 282 到 287 行，笔者把这几行也贴了出来：

```c
    /* start scheduler */
    rt_system_scheduler_start();

    /* never reach here */
    return 0;
}
```

注释说的是正常情况下不会返回。调度器把处理器切给线程的那一步，咱们留到[RTOS 接手后还要准备什么，怎样确认第一个任务真的执行了](../07-handing-over/35-rtos-first-task.md)的那一篇里，这里只说它接手的是哪一步。

`rtthread_startup()` 开头做的又是关一次中断，说明它是不假设跳进来以前中断是什么状态的。从复位向量到 `rtthread_startup()` 之间还有一小段没讲的：`src/components.c` 第 165 到 169 行的 `entry()` 调了它，同一文件第 164 行还有一句写着 `Add -eentry to arm-none-eabi-gcc argument` 的注释。再往前的启动代码不在工作副本里，所以按默认配置留下的 `VTOR` 在哪一行被改掉，笔者核不出。至于上面清单里的栈指针和 `CONTROL` 两条后来有没有被 RT-Thread 再动过，笔者也核不出。栈指针是 MCUboot 按应用向量表第 0 字换好的，`CONTROL` 清零是 MCUboot 在第 176 行做的。

## 证据等级与待验证项

本篇的证据等级是只看了源码，笔者没有构建，也没有在 QEMU 或者真正的开发板上运行过。待验证的笔者列了三处：

- Zephyr 板级 defconfig 没有核到，`CONFIG_BOOT_INTR_VEC_RELOC` 和 `CONFIG_MCUBOOT_CLEANUP_ARM_CORE` 在具体板子上是不是默认值，没有配置证据，正文按默认值讲。
- Blue Pill（一块用 STM32F103 芯片的小开发板）的启动代码不在工作副本里，子模块没拉，从复位向量到 `entry()` 的路径没有原文。
- MCUboot 的 Zephyr 移植层在真正的开发板上是不是被芯片固件直接启动，前面还有没有别的段，没核。

启动程序和应用之间的分界，咱们在 MCUboot 的链上已经指到了具体的那一行。下一篇咱们读[对照 Cortex-M、U-Boot 直启 Linux 与 UEFI 启动 GRUB](03-three-boot-chains.md)，看的就是三条链并排放到一起。
