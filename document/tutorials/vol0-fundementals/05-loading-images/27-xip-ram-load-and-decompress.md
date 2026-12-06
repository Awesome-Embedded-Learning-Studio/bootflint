---
title: "27 · 原地执行、搬入内存或解压：怎样安排地址并避免覆盖"
description: "跟着 MCUboot 的换版类型分发与 RAM 装载检查走，再看 U-Boot bootm 的解压、自查与 lmb 登记，镜像的执行地址怎么安排、覆盖怎么拦，读完能把装载阶段的地址安排对上号。"
chapter: 5
order: 27
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - u-boot
  - bootm
  - lmb
---

# 原地执行、搬入内存或解压：怎样安排地址并避免覆盖

本篇来答上篇留下的问题：镜像的自述咱们已经在[MCUboot 镜像头与 U-Boot FIT：怎么描述固件和附带的启动数据](26-mcuboot-header-and-fit.md)的那一篇里读过了，它此刻已经躺在槽里或者内存里了，接下来咱们该定它最终在哪个地址执行，还有装载时怎么不把内存里已有的内容盖掉。

本篇读的项目跟上一篇相同，还是 MCUboot 与 U-Boot 的组合。MCUboot 咱们在前面几篇里一直在用，它是一个开源的启动程序库，管固件镜像的校验、选择与换版，底下要配的移植层是平台相关的适配代码，咱们取的提交是 `e78d55046bc3`。U-Boot 的提交是 `40bafcab3bea`，它这边的解压与地址安排集中在 `bootm` 命令的一条链上，咱们从命令的公共入口往里走。行号全部对着两份工作副本各自的提交，本篇只看了源码，也没有构建过任何一边的固件。

镜像的最终执行位置，咱们见到了三种安排：原地执行的办法是镜像留在 flash 里，取指发生的位置就是它躺着的那个地址，取指的意思是按地址拿指令。搬入内存的办法是启动代码把镜像复制到 RAM 里，然后在新地址上执行。解压就不一样了，镜像以压缩的形态存放，装载的时候展开到执行地址。MCUboot 的原地执行与搬入内存不是同一个开关的两档，它们是编译期就定下来的两种形态，咱们读的 `loader.c` 用一对条件编译把文件分成两半，第 59 行的条件把换版策略半区划了出来，第 2319 行的 `#else` 起是原地选槽与搬入内存区，所以两边不会同时编进一份固件。U-Boot 那边的解压不分编译期形态，运行时的分发按压缩类型走，所以同一条链上原地、搬运与解压都可能出现。

## 换版类型分发与原地执行的终点

换版类型回答的问题只有一个，这次启动要不要把副槽的镜像换到主槽。六个常量集中在 `boot/bootutil/include/bootutil/bootutil_public.h` 第 53 到 75 行的区间里，固定的叫法咱们照本册的统一叫法走，不换版的叫 `BOOT_SWAP_TYPE_NONE`，试新版的叫 `BOOT_SWAP_TYPE_TEST`，换到新版的叫 `BOOT_SWAP_TYPE_PERM`，回退旧版的叫 `BOOT_SWAP_TYPE_REVERT`。剩两个的注释咱们对着源码核过，失败的叫 `BOOT_SWAP_TYPE_FAIL`，注释给的原因是要运行的镜像无效，出了不可恢复错误的叫 `BOOT_SWAP_TYPE_PANIC`，两个的分别咱们照实写。入口在 `boot/bootutil/src/loader.c` 的 `boot_validated_swap_type`（第 761 到 784 行），它拿 `boot_swap_type_multi` 读出的类型，读槽尾的标志再查表的细节归讲候选怎么来的那一篇，本篇就不展开了。凡是升级方向的类型，TEST、PERM 与 REVERT 都算（`BOOT_IS_UPGRADE` 的定义位置咱们没核到，正文按升级的方向来表述），它都送去验证一遍副槽的镜像，副槽没有可启动镜像的话就压回 NONE，验证失败但不是无镜像的话就压成 FAIL。

分发的那段咱们贴出来（MCUboot 提交 `e78d55046bc3` 的 `boot/bootutil/src/loader.c` 第 2066 到 2098 行），让它生效的条件是第 59 行划出的换版策略半区。

```c
        bs.swap_type = BOOT_SWAP_TYPE(state);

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
            /* fallthrough */
        case BOOT_SWAP_TYPE_REVERT:
            rc = BOOT_HOOK_CALL(boot_perform_update_hook, BOOT_HOOK_REGULAR,
                                BOOT_CURR_IMG(state), &(BOOT_IMG(state, 1).hdr),
                                BOOT_IMG_AREA(state, BOOT_SLOT_SECONDARY));
            if (rc == BOOT_HOOK_REGULAR)
            {
                rc = boot_perform_update(state, &bs);
            }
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

类型停在 NONE 的时候，代码在 switch 的 NONE 支直接 break（第 2069 到 2070 行），主槽的字节一个都不动，咱们要的原地执行就落在这里。TEST 与 PERM 在降级被配置禁止的时候也压回 NONE，TEST、PERM 与 REVERT 三个升级方向的类型都落到 `boot_perform_update`，换版本体咱们没有采。更新没有完成的时候，代码报出的错误是 “Image upgrade failed”，随后整条链就退出了（第 2089 到 2096 行），升级留给下次开机去试就是了。

switch 的末尾还有两支在贴出的范围外面，咱们也念一念。FAIL 的处理把 `image_ok` 显式置好（`MCUBOOT_OVERWRITE_ONLY` 未定义时的第 2100 到 2112 行），为的是免得下次开机又触发一回回退。default 的去处是压成 PANIC，随后是 `FIH_PANIC` 的停机（第 2114 到 2116 行）。

NONE 的路走完换版检查以后，还有一道主槽的复验排在回包填好以前，回包说的是验完以后回给调用方的结果 `boot_rsp`，复验的代码在 `boot/bootutil/src/loader.c` 第 2165 到 2197 行。开着 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 的时候走 `boot_validate_slot` 验槽，三种失败的结果都按失败处理（第 2178 到 2183 行），验证的细节归讲校验的那几篇。没开这个配置的时候至少查一次魔数，魔数不对的话照样退出，这个配置的 Kconfig 行号咱们没核到，正文里按开着的时候来表述。

填回包的代码在第 2221 行调 `fill_and_check_rsp`，干活的 `fill_rsp` 从第 113 行起往里填，换版策略下咱们看到 `active_slot` 恒为主槽（第 134 行），`DIRECT_XIP` 与 `RAM_LOAD` 两种策略改取 `slot_usage` 里选出的活跃槽（第 132 行），两个宏名对着开头说的两形态，`DIRECT_XIP` 是原地执行那一形的名字，`RAM_LOAD` 是搬入内存那一形的名字，配置开关上的全名带 `MCUBOOT_` 的前缀。回包的字段咱们数了三样，`br_flash_dev_id` 记下了 flash 设备号，`br_image_off` 记下了镜像在 flash 里的偏移，镜像头的指针进了 `br_hdr`。`br_image_off` 在两种形态下的含义咱们分开说，换版策略下它是主槽槽首的偏移，应用入口的换算从它来，换算的细节归讲交接约定与跳转的那两篇。`RAM_LOAD` 的策略下镜像已经进了 SRAM，`br_image_off` 仍记着槽首的偏移，跳转侧怎么用咱们也留到那两篇。到这里 flash 的内容一个字节没动过，回包把镜像在哪、头在哪都说清了。

## 搬入内存策略：把镜像按头里的地址搬进 RAM

换版策略半区以外的那一半里没有换版这样的动作，选槽的活儿两形都做，`DIRECT_XIP` 选完就留在槽里原地跑，搬进内存再验证的是 `RAM_LOAD`，下面跟着它的搬运走。调用点咱们找到 `boot/bootutil/src/loader.c` 第 2576 到 2601 行，装载的活交给 `boot_load_image_to_sram`（第 2582 行），装载成功了才接着验证（第 2592 行）。次序的理由注释讲了，镜像进了 RAM 再验证，为的是不让验证与执行之间留出被调包的空当，这类攻击的缩写叫 TOCTOU（`time-of-check to time-of-use`）。

退路咱们也看到了。装载返回非 0 的时候，代码擦掉槽里的原件（第 2585 行 `boot_remove_image_from_flash`），把槽标成不可用的状态，然后就换下一槽再试了（第 2586 到 2588 行）。

验证失败的话则清掉 SRAM 里的副本（第 2596 行 `boot_remove_image_from_sram`），然后咱们看到的还是换一槽的路子。所有槽都不行的时候，代码在第 2540 到 2542 行报出的日志是 “No slot to load”，然后就退出了。

检查的段落咱们原样引一段，出处是 MCUboot 的提交 `e78d55046bc3`，文件在 `boot/bootutil/src/ram_load.c` 的第 325 到 350 行，配置开着的是 `MCUBOOT_RAM_LOAD`，函数本体是从第 313 行起的 `boot_load_image_to_sram`。

```c
    if (hdr->ih_flags & IMAGE_F_RAM_LOAD) {

        img_dst = hdr->ih_load_addr;

        rc = boot_read_image_size(state, active_slot, &img_sz);
        if (rc != 0) {
            return rc;
        }

        state->slot_usage[BOOT_CURR_IMG(state)].img_dst = img_dst;
        state->slot_usage[BOOT_CURR_IMG(state)].img_sz = img_sz;

        rc = boot_verify_ram_load_address(state);
        if (rc != 0) {
            BOOT_LOG_INF("Image %d RAM load address 0x%x is invalid.", BOOT_CURR_IMG(state), img_dst);
            return rc;
        }

#if (BOOT_IMAGE_NUMBER > 1)
        rc = boot_check_ram_load_overlapping(state);
        if (rc != 0) {
            BOOT_LOG_INF("Image %d RAM loading to address 0x%x would overlap with\
                         another image.", BOOT_CURR_IMG(state), img_dst);
            return rc;
        }
#endif
```

头里没设 `IMAGE_F_RAM_LOAD` 位的话，咱们见到的回应就是一个 `BOOT_EBADIMAGE`（第 369 到 374 行），RAM_LOAD 的策略下只收带位的镜像。设了位，装载目标 `img_dst` 就取头里的 `ih_load_addr`（第 327 行）。

长度的事交给 `boot_read_image_size`（第 329 行），它按头自述的值算出大小，咱们数过，两个值都写进了 `slot_usage`（第 334 到 335 行），活跃槽、目标与长度的落点都在这个结构里。

接着咱们数到两道检查，头一道查的是落点在不在窗口里，窗口说的是准许镜像落进去的那段可执行 RAM，这道在 `boot_verify_ram_load_address` 里（第 337 到 341 行的调用），多镜像重叠的一道在 `boot_check_ram_load_overlapping` 里（第 344 到 349 行的调用），两道都过了才轮到动内存。

搬运本身排在第 362 行的位置，`boot_copy_image_to_sram` 用 `flash_area_read` 把整份镜像读到基址加目标的地方（本体咱们没有展开），加密镜像则走边解密边复制的路径（第 353 到 354 行）。成功与失败各有各的日志，失败的时候 `slot_usage` 里记的目标与长度都会清零。搬运的内容咱们也说清了，头加体加属性尾巴的整份镜像都在内，不是解压后的形态，终点地址要加上 `IMAGE_RAM_BASE` 的基址，没有配置的时候它是 0（`boot/bootutil/src/bootutil_priv.h` 第 720 行），配置下的取值来源咱们没核到，篇末的清单里列着。

## 装载以前的两道检查：窗口与重叠

窗口的检查在 `boot_verify_ram_load_address`（`boot/bootutil/src/ram_load.c`）里，默认的情况下，窗口起点取的是 `IMAGE_EXECUTABLE_RAM_START`，大小取的是 `IMAGE_EXECUTABLE_RAM_SIZE`（第 86 到 87 行）。平台把 RAM 拆成多个可执行区的时候，窗口改由运行时查询给出（`MULTIPLE_EXECUTABLE_RAM_REGIONS` 的分支在第 80 到 84 行），查询的实现咱们没有核到，篇末的清单里列着。

接着的三条比较排在第 93 到 103 行，咱们挨条看：落点不能低于窗口的起点，目标加长度的加法不能溢出，终点不能越过窗口的顶，任何一条不过的话就返回 `BOOT_EBADIMAGE`。

> 配置链咱们也跟了一段，Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面，移植层把 `CONFIG_BOOT_RAM_LOAD` 翻成了 `MCUBOOT_RAM_LOAD`，同时给出窗口的两个宏（`boot/zephyr/include/mcuboot_config/mcuboot_config.h` 第 113 到 115 行）。
>
> 数值默认取的是设备树 `mcuboot,image-ram` chosen 节点，没有该节点的时候取 `zephyr,sram`（`boot/zephyr/Kconfig` 第 754 行的条件，第 769 到 779 行的两个配置项），设备树是描述板上硬件与启动参数的那棵数据结构，这里的取值咱们对着 Kconfig 的条件核过。

函数管的只有落点在不在窗口里，挤不挤的事归下一道检查。头里的装载地址不是随便填的，地址越出窗口的话就不搬，SRAM 里的字节一个都没动过，因为复制是排在检查以后的。重叠的检查只在固件编了多个镜像的时候才存在（`BOOT_IMAGE_NUMBER > 1` 的条件在第 235 行），`boot_load_image_to_sram` 里的调用咱们已经见过了（第 344 到 349 行）。

相交的判法落在 `do_regions_overlap` 的十四行里（`boot/bootutil/src/ram_load.c` 第 246 到 259 行），三个分支咱们挨着念，B 的起点在 A 的终点之后就不相交，B 的起点落进 A 算相交，B 的终点越过 A 的起点也算相交。到了外层，`boot_check_ram_load_overlapping` 拿当前镜像的区间跟其余的镜像逐个比（第 285 到 299 行），没有活跃槽的镜像跟它自己都跳了过去，注释也交代了端点加法安全的原因，因为窗口检查早就把加法的溢出验过一遍。

如果比出了相交，返回的值就是 -1，调用侧打出 would overlap with another image 的日志然后中止装载（第 345 到 348 行），后装的镜像装载失败，槽会按前面的退路被擦掉，已经装好的镜像不受影响。只编一个镜像的话，咱们就见不到这道检查（第 235 与 343 行的条件）。

## U-Boot 侧的开头：状态序列与地址簿

下面换到 U-Boot 的这一侧，提交还是前面用过的 `40bafcab3bea`。把启动拆成一串状态位的做法咱们在 `bootm_run` 里见到了（`boot/bootm.c` 第 1377 到 1382 行），公共的驱动在 `boot_run` 里，装载阶段的五个状态（`START`、`FINDOS`、`PRE_LOAD`、`FINDOTHER`、`LOADOS`）由 `bootm_run` 补上。

顺序咱们跟着状态位念，START 的一格清状态结构（第 278 到 295 行），FINDOS 是认出 OS 的 `bootm_find_os`，FINDOTHER 的一格走 `bootm_find_other`，它再调 `bootm_find_images` 找随行的镜像，LOADOS 是放 OS 的 `bootm_load_os`，PRE_LOAD 的一格咱们没有采，这里就不念了。`RAMDISK`、`FDT`、`OS_PREP` 与 `OS_GO` 的状态由公共集合和调用方补上，咱们在第 1363 到 1375 行见到这次补齐。

LOADOS 的一格咱们多看一眼，关中断的活交给 `bootm_disable_interrupts`（第 1251 行，本体咱们没有展开），然后调了 `bootm_load_os`。重叠的错误在这一层是被容忍的，第 1255 到 1256 行把 `BOOTM_ERR_OVERLAP` 改成了 0 接着往下走，其他错误的话就走到 `goto err` 停下。

认 OS 的活交给 `bootm_find_os`（`boot/bootm.c` 第 340 到 490 行），它干的只是填表，字节是一个都不动的，咱们跟着它走一遍，`boot_get_kernel` 的按格式分流读法（第 351 行）把镜像现在的位置与长度写进 `images.os.image_start` 与 `image_len`，分流的读法在[裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口](25-binary-elf-and-pe-images.md)的那一篇里采过，取不到镜像的话就报 “can't get kernel image”，退出的调用在第 357 行。

地址的来源咱们按格式分，legacy 的头给出数据的终点与装载地址，FIT 从属性取装载地址（第 412 到 418 行），取不到而且类型不是 KERNEL_NOLOAD 的话就报 “Can't get image load address”，KERNEL_NOLOAD 带了 load 反而清零并警告。入口 `images.ep` 的来源咱们数了三处，x86 的 `setup`、legacy 的头、FIT 的 `entry` 属性。收尾的几行在第 482 到 489 行，NOLOAD 类型的装载地址改成镜像现在的位置，入口加上的是同一个偏移，`images.os.start` 记下了头的地址（源码里写作 `os.start`），它跟前一句的 `image_start` 是两个字段，一个装镜像现在的位置，一个装头的地址。到这里镜像现在在哪、要搬到哪、从哪个地址进入，三样都齐了，镜像的内容还没有动过，搬运留给 LOADOS 的一格。

## 随行镜像：不许压住 OS，落位要登记

U-Boot 对随行镜像与 OS 的重叠有一道专用的检查，函数的名字叫 `check_overlap`，整段的原文咱们接在下面，出处是 U-Boot 的提交 `40bafcab3bea`，文件在 `boot/bootm.c` 的第 502 到 521 行。

```c
static int check_overlap(const char *name, ulong base, ulong end,
			 ulong os_start, ulong os_size)
{
	ulong os_end;

	if (!base)
		return 0;
	os_end = os_start + os_size;

	if ((base >= os_start && base < os_end) ||
	    (end > os_start && end <= os_end) ||
	    (base < os_start && end >= os_end)) {
		printf("ERROR: %s image overlaps OS image (OS=%lx..%lx)\n",
		       name, os_start, os_end);

		return -EXDEV;
	}

	return 0;
}
```

判定咱们对着三个条件念，起点落进 OS 的区间算一种，终点落进 OS 的区间算一种，整段把 OS 罩住的也算一种（第 511 到 513 行），比出了相交就打印 “ERROR: ... image overlaps OS image”，然后返回的便是 -EXDEV（第 514 到 517 行）。`base` 为 0 的话直接放行，这个细节咱们留个心，后面的推论会用到。

调用它的地方在 `bootm_find_images` 里，查 ramdisk 的一道（第 552 行），查 FDT 的一道（第 567 行），ramdisk 是随 OS 装载的内存盘镜像，在 U-Boot 的说法里它就是 initrd。FDT 的那次调用把 `images.ft_len` 这个长度传进了 `end` 参数的位置，按函数注释 `end` 该是加了 1 的端地址，咱们照代码原样描述，上游是不是已知问题咱们没有查，正文也不把它讲成正确的端点检查。两个要点咱们分开写，`bootm_find_other` 代表 `bootm` 命令调 `bootm_find_images` 时传的 start 与 size 是 0、0（第 605 到 606 行），三个条件对 0 的取值全不成立，所以咱们推定这道检查在 bootm 命令链上拦不下东西，真正的兜底是后面 lmb 的登记，lmb 是 U-Boot 管内存留痕的登记簿，占了哪段内存它都记下来，这是咱们的推论，咱们没有运行观察，篇末的清单里列着。

真区间是 `bootz` 与 `booti` 两条命令带来的（`cmd/bootz.c` 第 73 到 75 行、`cmd/booti.c` 第 105 到 106 行），两处调用以前还把内核区间登记进了 lmb，后面的 lmb 段落咱们还会碰见这手登记，bootz、booti 的完整命令链，咱们挪到[U-Boot 启动 ARM64 Linux：设备树、内核参数和早期文件系统怎么传](../07-handing-over/36-u-boot-boots-arm64-linux.md)的那一篇里，本篇就不展开了。

落位的办法咱们也看了一眼，OS 之外的随行镜像也走了同一套办法。ramdisk 在 `initrd_high` 设成全 1 的时候原地不动，只把区间登记进了 lmb（`boot/image-board.c` 第 563 到 575 行），不然的话按 MAX 或者 ANY 分新地址搬过去，两个都是 lmb 自选位置找内存的模式，细讲在后面 lmb 的段落里。FDT 的两条路在 `boot/image-fdt.c` 第 246 到 264 行，`fdt_high` 设成 ~0 的话原地保留但照旧登记，警告文本讲明的风险是非 8 字节的对齐，不然的话按 `fdt_high` 或者各 DRAM bank 的上限分配。登记的次序就是 OS、ramdisk 与 FDT 互不错开的办法。

## 解压走到哪里：MCUboot 的门槛与 bootm 的解压

解压这件事 MCUboot 这边的边界咱们来划一划。候选头校验里的压缩分支在 `boot/bootutil/src/bootutil_loader.c` 第 99 到 109 行（函数 `boot_check_header_valid` 的读法，讲镜像自述的那一篇采过了），没编 `MCUBOOT_DECOMPRESS_IMAGES` 的时候头里带压缩位的候选直接落选，编了的话只拒绝同时标了 LZMA1 与 LZMA2 两种压缩的候选。尺寸校验也跟着放宽了（`boot/bootutil/src/bootutil_priv.h` 第 484 到 492 行），`MCUBOOT_DECOMPRESS_IMAGES` 开着而且该镜像确实要解压的时候，体加受保护区不超过槽的校验改按解压后的占位来算。

解压的动作本身不在这个库的源码里，全树咱们搜到的只有门槛一处、`swap_scratch.c` 第 350 到 352 行的扇区兼容检查，与移植层的配置项（`boot/zephyr/Kconfig` 里的 `BOOT_DECOMPRESSION_SUPPORT`，它后面的帮助文本说压缩镜像装进副槽、解压写进主槽，这是配置的说明，不是代码里来的事实）。解压器本体咱们没有核到，正文的边界到门槛为止，解压的主线在 U-Boot 那边。

解压缓冲的顶格值写在 `boot/Kconfig` 里，咱们把 `SYS_BOOTM_LEN` 叫作解压缓冲的上限，默认值的分档按架构走，PPC、ARM64 与 RISCV 的档是 `0x8000000`，X86、MX6 与 MX7 的档是 `0x1000000`，其余的档是 `0x800000`。默认的解压缓冲就是 `CONFIG_SYS_BOOTM_LEN`（第 781 行），全局的限额标记是 `BOOTM_DECOMP_LIMIT_GLOBAL`（第 782 行），KERNEL_NOLOAD 加压缩流的组合另有一路，缓冲改成了现场分配，按压缩流头里自带的原长来估（gzip 的 ISIZE、lzma 的头字段、lz4 的 Content_Size、zstd 的帧头，四个读取函数的出处是 `boot/bootm.c` 第 684 到 769 行）。

估值不超上限的话按它对齐 1MB 取，超了就按压缩长度的 8 倍来估，然后咱们跟着走到 `lmb_alloc_mem`，它以 `LMB_MEM_ALLOC_ANY` 的模式找一块没被占的内存（`boot/bootm.c` 第 837 到 840 行），装载地址与入口都改成分到的地址（同文件第 842 到 844 行）。

搬运与解压本身的活交给 `image_decomp`，`boot/image.c` 里的这个函数从第 446 行起，提示语分了两种，原地的时候打 XIP，压缩的时候打 Uncompressing，都带目标地址。不压缩的分支咱们跟着走，目标等于当前位置的话就什么都不做，字面意义的原地执行，要搬的话就 `memmove_wd`，目标缓冲装不下的话，返回的便是 -ENOSPC（第 461 到 469 行）。

压缩的分支按 `IH_COMP_*` 分给 gunzip、bzip2、lzma、lzo、lz4 与 zstd（第 470 到 526 行，bzip2 与 lzo 的两支咱们没有逐个核），没实现的类型报的是 “Unimplemented compression type”，行号落在第 527 到 530 行的区间里，编 U-Boot 自带主机工具的构建里，压缩分支就全部跳过了。

自查的段落咱们也摘出来，出处是 U-Boot 的提交 `40bafcab3bea`，文件在 `boot/bootm.c` 的第 868 到 887 行。

```c
	no_overlap = (os.comp == IH_COMP_NONE && load == image_start);

	if (!no_overlap && load < blob_end && load_end > blob_start) {
		debug("images.os.start = 0x%lX, images.os.end = 0x%lx\n",
		      blob_start, blob_end);
		debug("images.os.load = 0x%lx, load_end = 0x%lx\n", load,
		      load_end);

		/* Check what type of image this is. */
		if (images->legacy_hdr_valid) {
			if (image_get_type(&images->legacy_hdr_os_copy)
					== IH_TYPE_MULTI)
				puts("WARNING: legacy format multi component image overwritten\n");
			return BOOTM_ERR_OVERLAP;
		} else {
			puts("ERROR: new format image overwritten - must RESET the board to recover\n");
			bootstage_error(BOOTSTAGE_ID_OVERWRITTEN);
			return BOOTM_ERR_RESET;
		}
	}
```

自查的条件咱们念一遍，不是不压缩且原地的时候才查，输出区间与原镜像占位相交的话，legacy 的 multi 打警告返回 `BOOTM_ERR_OVERLAP`（第 877 到 881 行），其余格式直接报出必须复位的情形，然后返回的是 `BOOTM_ERR_RESET`（第 882 到 886 行）。

占位用的区间取自 `os.start` 与 `os.end`（第 777 到 778 行），含头的整段都在内。arm64 与 riscv 的内核还要走 `booti_setup` 自重定位（第 895 行，本体咱们没有核，一句就带过了），地址变了就 memmove 并更新入口与区间的几个值。解压成功后 `os.image_len` 在第 860 行换成了解压之后的长度，cache 的冲刷按 `ARCH_DMA_MINALIGN` 来。

登记的段落咱们跟着念，位置在 `boot/bootm.c` 的第 914 到 925 行。

```c
	if (CONFIG_IS_ENABLED(LMB)) {
		phys_addr_t load;

		load = (phys_addr_t)images->os.load;
		err = lmb_alloc_mem(LMB_MEM_ALLOC_ADDR, 0, &load,
				    (load_end - images->os.load), LMB_NONE);
		if (err) {
			log_err("Unable to allocate memory %#lx for loading OS\n",
				images->os.load);
			return 1;
		}
	}
```

登记走 `LMB_MEM_ALLOC_ADDR` 的模式，失败的话打印 “Unable to allocate memory ... for loading OS”，然后返回的是 1（第 918 到 924 行），启动链停在 LOADOS 的一格，此时解压或者搬运都已经发生了，没有再往下走了。lmb 的三种模式咱们顺带认全，ANY 与 MAX 是自选位置的找法，ADDR 验指定的区间，整个区间落在某个可用的区里才占下（`lib/lmb.c` 第 745 到 754 行），随后 `lmb_reserve` 把它登记了下来，开关是多数架构默认打开的 `CONFIG_LMB`。

## 几处会停下来的地方

咱们头一种要说的是位没设上的情形，`MCUBOOT_RAM_LOAD` 编进了固件，槽里镜像的 `ih_flags` 却没设 `IMAGE_F_RAM_LOAD`。位检查在 `ram_load.c` 的第 325 行落空进 else，函数回给调用方的便是 `BOOT_EBADIMAGE`，调用侧接着把槽擦掉（擦槽的调用从 `boot_remove_image_from_flash` 走到 `boot_scramble_slot`，落点是 `boot/bootutil/src/ram_load.c` 第 427 行）、把槽标记成不可用的状态、换下一槽再试，全部槽都这样的话，第 2541 行报出的是 “No slot to load”，然后就退出了，SRAM 的内容从头到尾没动过。

咱们另一种要说的是地址越过窗口的情形，头的 `ih_load_addr` 低于窗口起点，或者目标加长度越过了窗口的终点，或者加法溢出了。三条比较里的任何一条命中，返回的便是 `BOOT_EBADIMAGE`（`ram_load.c` 第 93 到 103 行），调用侧的日志打出 “RAM load address ... is invalid”，行号落在第 338 到 341 行的区间里，结果与上一种的情形相同，槽就被擦掉了，然后就换下一槽或者整体失败了，SRAM 里的字节还是没动过，因为检查是排在复制以前的。

U-Boot 侧最常见的停法，咱们见到的是缓冲不够的时候。解压写出的量达到缓冲大小，或者 gzip 报了 `Z_BUF_ERROR`（`boot/bootm.c` 第 651 到 652 行），`handle_decomp_error` 按限额的来源分两种提示，全局限额打的日志是 “Image too large: increase CONFIG_SYS_BOOTM_LEN”，行号落在第 657 行的区间，然后补的句子是 “Must RESET board to recover”，出处在第 667 行的区间，返回的是 `BOOTM_ERR_RESET`，链路就停住了。算法没编进固件的时候返回 `BOOTM_ERR_UNIMPLEMENTED`，复位倒是不要求的。

## 终点与交接

走到终点咱们分开数。接进来的镜像已经在执行位置上了，MCUboot 侧头里的 `RAM_LOAD` 位（`boot/bootutil/include/bootutil/image.h` 第 70 行）与 `ih_load_addr`（同文件第 169 行）定了原地还是搬入，U-Boot 侧 FIT 的内核只取元数据（`FIT_LOAD_IGNORED` 的分支），压缩属性对 kernel 不做当场的解压，`boot/image-fit.c` 第 2567 行的注释把它指给了 `bootm_load_os`。

MCUboot 侧改过的状态咱们分开报，TEST、PERM 与 REVERT 三个类型改 flash 的动作出自 `boot_perform_update`（第 2087 行的那次调用，本体咱们没有采过），RAM_LOAD 策略下 SRAM 里多了一份镜像（`flash_area_read` 读到基址加目标处，`ram_load.c` 第 226 行的那一次读取），装载或验证失败的槽被擦（`boot_scramble_slot` 的调用在第 427 行）。NONE 且非 RAM_LOAD 的时候 flash 与 RAM 都没动，只填了 `boot_rsp`（loader.c 第 2221 行）。

U-Boot 侧动的地方更多，咱们把动过的地方数一遍：OS 的内容落到了装载地址（memmove 或者解压），`os.image_len` 在第 860 行换成了解压之后的长度，cache 也冲刷了，arm64 与 riscv 上入口与区间按重定位的结果更新。lmb 的已占用表多了记录（第 918 到 924 行），中断的状态也存下了待恢复（第 1251 行）。

留给下一段的咱们点两处，MCUboot 侧是填好的 `boot_rsp` 或者已经在 SRAM 的镜像，U-Boot 侧是 `images` 里的地址簿（`os.load`、`ep`、`ft_addr`、`initrd_start`）与 lmb 的登记。跳转本体与交接约定归讲交接的那两篇，跳转以前的清理归讲清理的那一篇，验证的细节归讲校验的那几篇。

证据咱们照实报，本篇只看了源码，构建是没有做过的，QEMU 与真正的开发板上，咱们也没有观察过任何一次地址安排、解压或者登记。真实的解压输出地址、lmb 清单的实际内容、覆盖检查在真正的开发板上的行为，都没有运行证据的支撑。有几件事咱们核不到，列成了下面的清单。

- `check_overlap` 在 bootm 命令链上的放行是咱们的推论，依据是传了 0、0（第 605 到 606 行）加无符号比较对 0 全不成立（第 511 到 513 行），没有运行观察，FDT 的那次调用把长度传进了 `end` 参数的位置（第 567 到 568 行），上游是不是已知问题咱们没有查。
- MCUboot 的解压器本体不在 bootutil 的源码里，解压写进主槽的说法来自 Kconfig 的帮助文本，属配置说明，不是代码事实，窗口的 `IMAGE_RAM_BASE` 配置下取值来源与多区的查询实现咱们也没核到。
- `booti_setup` 的内部逻辑没核到，lmb 的可用内存清单从哪来（板级怎么登记）咱们也没核到，`boot_swap_type_multi` 读槽尾的标志与查表的部分没展开。
- `MCUBOOT_VALIDATE_PRIMARY_SLOT` 与 `MCUBOOT_DIRECT_XIP` 的 Kconfig 行号没核到，正文按开着的时候表述，`BOOT_IS_UPGRADE` 的定义位置没核到，正文按升级的方向表述，U-Boot 的 bootm 命令入口与命令层配置没核到，链路从 `bootm_run` 讲起。

编五到这里就算收束了，编六接手的是启动哪一份镜像这个问题，候选从哪来是它的头一问，咱们到那边会看见，MCUboot 读槽尾的标志，GRUB 读配置文件里的菜单，U-Boot 的来源是环境变量与设备扫描。
