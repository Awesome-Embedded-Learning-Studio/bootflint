---
title: "40 · Flash 擦写的最小单位怎样影响布局和更新顺序"
description: "跟着 MCUboot 读 flash 的擦除单位与写入对齐怎么反过来管住布局和换版顺序，从扇区表与写入单位读到槽尾保留区的面积公式，读完就能说出换版进度为什么按最大扇区数预留、掉电以后为什么读得回来。"
chapter: 8
order: 40
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - flash
  - swap
  - trailer
---

# Flash 擦写的最小单位怎样影响布局和更新顺序

本篇从上一篇收住的地方接起，[收到镜像、写完镜像和同意启动新版为什么要分开](39-receive-write-confirm.md)把请求、写完与确认三张票的落笔人交代完了，而掉电随时会把换版打断，复位以后能找回断点靠的是槽尾里的进度格，它的位置怎么算、换版为什么一块一块地换，咱们就往 flash 的两种最小单位里找答案。

本篇假设咱们会 C 的基本语法，读得懂 `#if` 与 `#ifdef` 围出来的分支，MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，底下要配一个移植层）咱们用没用过都不要紧。咱们读它提交 `e78d55046bc3` 的工作副本，正文里的行号全都对着这个提交，路径写的都是它在 MCUboot 仓里的位置。

本篇的路径落在 scratch 换版算法上（源码里的 swap 指的就是这套对调，字面的意思是交换，本册统一的叫法是换版），scratch 是源码里的现成叫法，指的是换版时拿来当中转的一块扇区，入口是重启以后挑进度区的 `swap_read_status()`（`swap_misc.c` 第 171 到 182 行），全新的换版从 `swap_scratch.c` 第 993 行的 `swap_run()` 起步，终点是推进循环退出的那一刻，镜像内容涉及的每个扇区分块都换了位置，`bs->idx` 数到了分块的总数。此后的镜像确认与回退判断归[试启动之后谁确认成功，新版卡住时怎么回到旧版](43-confirm-or-roll-back.md)的那一篇里管，本篇要做的只到换版走完为止，擦除的单位是扇区，写入的单位是对齐，两个说法的白话对应是通用知识，源码里找得到的只有 `flash_sector` 与 `flash_area_align` 两个词，咱们就拿它们当主线，把两种单位怎么管住布局与顺序讲完。

## 起点：进度记在哪个区，换版从哪里起步

咱们进 `swap_read_status()`（`swap_misc.c` 第 171 到 182 行）看它的挑法，进度记在哪个区的答案是 `BOOT_STATUS_SOURCE_*` 这组常量给的，NONE 的分支落在第 181 到 182 行，咱们把它读成换版做完、没有留下要续的进度。全新的换版没有旧的进度可读，推进从 `swap_scratch.c` 第 993 行的 `swap_run()` 起步，它的活是把镜像内容涉及的扇区按块轮转一圈，循环的出口摆在第 1008 到 1019 行的 `while` 上，循环的条件是 `last_sector_idx` 不小于 0，走的方向是从最后一个扇区往回，`last_sector_idx` 减成了负数的那一刻循环退出，每个分块都换了位置，`bs->idx` 也数到了分块的总数。

## 槽里的扇区表启动时向移植层要

槽里有多少个扇区的问题，MCUboot 的本体不背，答案是启动时向移植层要来的，要表的函数是 `boot_initialize_area`（`bootutil_misc.c` 第 455 到 493 行），咱们引的是未定义 `MCUBOOT_LOGICAL_SECTOR_SIZE`（把不同大小的物理扇区折算成统一逻辑扇区的开关）时的默认支，取表的原文贴在下面（第 482 到 493 行）。

```c
#ifdef MCUBOOT_USE_FLASH_AREA_GET_SECTORS
    rc = flash_area_get_sectors(flash_area, &num_sectors, out_sectors);
#else
    _Static_assert(sizeof(int) <= sizeof(uint32_t), "Fix needed");
    rc = flash_area_to_sectors(flash_area, (int *)&num_sectors, out_sectors);
#endif /* defined(MCUBOOT_USE_FLASH_AREA_GET_SECTORS) */
    if (rc != 0) {
        return rc;
    }
    *out_num_sectors = num_sectors;
    return 0;
}
```

函数开头的活咱们按行念，第 458 行把 `num_sectors` 预置成 `BOOT_MAX_IMG_SECTORS` 容量的上限，第 465 到 480 行按传入的 flash area 挑输出缓冲，flash area 说的，就是移植层抽象里一个镜像槽对应的那块 flash 区。表本身的活在第 483 行，调的是移植层的 `flash_area_get_sectors`，主槽、副槽或 scratch 的扇区表由它填进来，实际的扇区数在第 491 行写回去。

分支咱们也念了，主槽、副槽、scratch 三个分支的挑选排在第 465 到 477 行，对不上的 id 返回 `BOOT_EFLASH`，取表失败的时候返回的是 `BOOT_EBADARGS`。答案是移植层给的，bootutil 的活只是把表接住，后面按扇区数做的预留、按扇区推进的循环全立在表上。

## 每笔进度写多大，对齐接口说了算

进度是写进 flash 里的，一笔最少写多少字节是硬件给的，咱们说了不算，`boot_write_sz` 把主槽与 scratch 的写入对齐拿来比，取大的那个当写入单位（`bootutil_misc.c` 第 629 到 650 行），结果存在 `state->write_sz` 里（第 698 行），读它的宏 `BOOT_WRITE_SZ` 摆在 `bootutil_priv.h` 第 578 行。函数体的主体咱们贴出来（第 641 到 650 行）。

```c
    elem_sz = flash_area_align(BOOT_IMG_AREA(state, BOOT_SLOT_PRIMARY));
#ifdef MCUBOOT_SWAP_USING_SCRATCH
    align = flash_area_align(BOOT_SCRATCH_AREA(state));
    if (align > elem_sz) {
        elem_sz = align;
    }
#endif

    return elem_sz;
}
```

主体上面的四行注释（第 637 到 640 行）交代的动机很直白，写入步长是 scratch 与主槽两边最小写入量里更大的那个。代码的走法咱们跟着念，第 641 行问主槽的写入对齐，开了 `MCUBOOT_SWAP_USING_SCRATCH` 以后再问 scratch 的（第 643 行），两家里更大的那个当返回值。没开 scratch 换版的时候，写入单位就用主槽一家的，编译门围出来的另一条支里没有 scratch 的事。往后全文的进度读写都按这个步长走，`BOOT_WRITE_SZ` 就是它的名字。

对齐本身谁来答的问题，答案是移植层给的。接口的声明摆在 NuttX（一个开源的实时操作系统，MCUboot 在 `boot/nuttx/` 给它写了移植层）的头文件里，约定的只有一句话，问它一个 flash area 的写入对齐，它就把这个区的答案还回来，注释写明了读可以不对齐而写不行。同名的声明咱们在本仓核到了三份头文件，espressif、mbed 与 cypress 各留了一份，签名咱们贴出来（`boot/nuttx/include/flash_map_backend/flash_map_backend.h` 第 316 到 332 行）。

```c
uint32_t flash_area_align(const struct flash_area *fa);
```

实现采了 cypress 一份（`boot/cypress/cy_flash_pal/cy_flash_map.c` 第 357 到 364 行），咱们用话念一遍，片内 flash 给回来的值是 `CY_FLASH_ALIGN` 这个编译期常量，外挂的 flash 走 `qspi_get_prog_size()` 的路子（第 365 到 370 行），认不出的设备返回 -1。`CY_FLASH_ALIGN` 的具体字节数咱们没核到，它住在 `boot/cypress/` 的 HAL 头里，正文里咱们就不写数了。bootutil 本体只是这个接口的消费方，声明与实现的归属都是移植层。它的用处后面有三处，定进度条目的步长（本小节开头已经用过），定槽尾保留区（源码里管它叫 trailer）的大小，定每笔写入的填充字节数，咱们会在后面的小节里一个个碰到。

## 槽尾保留区的大小是三层面积乘出来的

镜像槽的尾巴要留出一块房间，房间怎么算咱们把公式拆成三层。最小的那层叫条目，一层条目的大小是状态种数乘写入单位（`bootutil_area.c` 第 80 行），开 scratch 换版的时候状态种数是 3（`bootutil_area.h` 第 46 行）。三层的原文咱们一起贴出来（第 71 到 94 行）。

```c
static inline uint32_t
boot_status_entry_sz(uint32_t min_write_sz)
{
#if defined(MCUBOOT_SINGLE_APPLICATION_SLOT) ||      \
    defined(MCUBOOT_FIRMWARE_LOADER) ||              \
    defined(MCUBOOT_SINGLE_APPLICATION_SLOT_RAM_LOAD)
    /* Single image MCUboot modes do not have a swap status fields */
    return 0;
#else
    return BOOT_STATUS_STATE_COUNT * min_write_sz;
#endif
}

uint32_t
boot_status_sz(uint32_t min_write_sz)
{
    return BOOT_STATUS_MAX_ENTRIES * boot_status_entry_sz(min_write_sz);
}

uint32_t
boot_trailer_sz(uint32_t min_write_sz)
{
    return boot_status_sz(min_write_sz) + boot_trailer_info_sz();
}
```

公式往上叠的两层咱们接着念，整个的状态区是条目上限乘一层条目（第 87 行），条目上限就是扇区数的上限，宏 `BOOT_STATUS_MAX_ENTRIES` 就是 `BOOT_MAX_IMG_SECTORS` 的别名（`bootutil_area.h` 第 51 行），槽尾保留区是状态区再加固定的尾部（第 93 行）。尾部装的东西咱们按 `boot_trailer_info_sz()`（第 45 到 65 行）的口径报出来，装的是加密键、换版类型、`copy_done`、`image_ok`、换版大小与 `magic` 六样东西，逐字的行复核没做，行号的范围是按推定写的。

扇区数的上限叫 `BOOT_MAX_IMG_SECTORS`，咱们核到它是 `MCUBOOT_MAX_IMG_SECTORS` 的别名（`bootutil_area.h` 第 50 行），取值是移植层给的，Zephyr（一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面）的移植头里分了三个分支，没配的时候默认 128（`boot/zephyr/include/` 之下的 `mcuboot_config/mcuboot_config.h` 第 459 到 469 行），NuttX 那边的值是 512（`boot/nuttx/include/` 之下的 `mcuboot_config/mcuboot_config.h` 第 144 行）。

保留区在源码里有一张自画的排布图，咱们核到它画在 `bootutil_priv.h` 第 170 到 210 行，第 177 行的注记与公式对得上，状态区占的宽度是最大扇区数乘最小写入尺寸乘 3。

运行时的口径由 `boot_status_entries()` 给出（`bootutil_misc.c` 第 120 到 133 行），主槽或副槽能挂的条数是 3 乘扇区数，scratch 只挂 3 条是写死的（第 125、130 行），正好对应 scratch 只装一个分块的进度。保留区的起点由 `boot_status_off()` 算（第 135 到 155 行），算法是区的大小减去保留区的大小，面积与起点用的是同一套公式，咱们把口径对齐了往后走。

## 一笔进度写成一个字节的状态值加填充

一笔进度在 flash 里的样子，咱们把它说成一条记录，其实只有一个字节装着状态值，其余的字节都是填充用的。干活的是 `boot_write_status()`（`boot/bootutil/src/loader.c` 第 445 到 489 行），开头的一段注释交代了特例，注释与分支咱们用转述来交底（第 454 到 464 行）。

注释交代的事咱们翻成自己的话，第一块换的正是装着槽尾保留区的扇区，而保留区本身要被擦掉，所以头两笔进度记在 scratch，搬主槽这一块的时候把它们带了过去。落笔的位置是 `bs->use_scratch` 定的，值为真的时候写 scratch，为假的时候写主槽，编译门围出来的正是写 scratch 的支。

```c
    off = boot_status_off(fap) +
          boot_status_internal_off(bs, BOOT_WRITE_SZ(state));
    align = flash_area_align(fap);
    erased_val = flash_area_erased_val(fap);
    memset(buf, erased_val, BOOT_MAX_ALIGN);
    buf[0] = bs->state;
```

写的动作咱们按行念，落笔的偏移由两段相加（第 472 到 473 行），对齐的大小由 `flash_area_align()` 问出来，擦除态的值由 `flash_area_erased_val()` 问出来（第 475 到 476 行）。咱们把缓冲整片填满擦除值，再把状态值放进了第一字节（第 477 行），写 flash 的调用在引文外（第 483 行），一次写满一个对齐单位的长度。

擦除态是个什么样的值，答案是移植层答的。flash 的物理特性咱们按通用知识交代一句，写入做得到的只是把 1 改成 0，擦除才把整片还原成擦除值的样子，所以没写过的地方读出来是满 1 的那类值，源码里只有间接的影子（`flash_area_erased_val()` 与 `bootutil_buffer_is_erased()` 的用法），这句咱们标成通用知识，不拿代码当它的证明。填充的宽度是对齐说了算，`BOOT_MAX_ALIGN` 是缓冲的容量上限，没给 `MCUBOOT_BOOT_MAX_ALIGN` 的时候是 8（`bootutil_public.h` 第 86 到 90 行）。

条目内的偏移咱们把公式念出来（`swap_scratch.c` 第 279 到 287 行），每个分块占写入单位乘 3 的宽度，块内的每一步占一个写入单位（第 283 到 286 行），第几块第几步就这么折成了字节。进度格的地址就这样定下来了，排法是一格装一条的进度，写到哪里就代表换到了哪一块的第几步。

## 换版按扇区推进，重启后按条目读回

推进的骨架咱们贴出来（`swap_scratch.c` 第 1007 到 1019 行），循环的走法是从内容的最后一个扇区往回，收尾处是 `find_last_sector_idx()` 定下的（第 1005 行），每一轮取的是对齐了两槽的扇区分块，块的大小是 `boot_copy_sz()` 给的（第 1009 行）。搬移的活交给 `boot_swap_sectors()`（第 711 到 991 行），一个分块的三步都归它。

```c
    swap_idx = 0;
    while (last_sector_idx >= 0) {
        sz = boot_copy_sz(state, last_sector_idx, &first_sector_idx);
        if (swap_idx >= (bs->idx - BOOT_STATUS_IDX_0)) {
            rc = boot_swap_sectors(first_sector_idx, sz, state, bs);
            if (rc != 0) {
                return rc;
            }
        }

        last_sector_idx = first_sector_idx - 1;
        swap_idx++;
    }
```

三步的分工咱们摆一下，状态 0 的活是把副槽的分块搬进 scratch 并记一笔（第 822 到 830 行），状态 1 把主槽的分块搬进副槽、记一笔（第 869 到 877 行）。状态 2 的活是把 scratch 里的搬回主槽（第 911 到 924 行），最后一笔的进度落在函数收尾的几行（第 972 到 975 行），`bs->idx` 加一与状态归零也在那几行里做完了。

循环开头的跳过判断咱们单独说，`bs->idx` 减去 `BOOT_STATUS_IDX_0`（首个分块的编号宏）以后的差跟 `swap_idx` 比（第 1010 行），已经做完的分块就在这里被跳过，这就是断点续做的机械原理，掉电把换版打断了多少次，续算的起点都摆在这里。

读回的代码在 `swap_read_status_bytes()` 里（`swap_scratch.c` 第 211 到 276 行），调用它的地方在 `swap_misc.c` 第 204 行，进度条数到第几条的计算就在这里，再加上 `boot_status_internal_off()` 的偏移公式（第 279 行起），条目数计算的两半咱们就补全了，面积公式的那一半在保留区小节念过。

```c
    for (i = 0; i < max_entries; i++) {
        rc = flash_area_read(fap, off + i * BOOT_WRITE_SZ(state),
                &status, 1);
        if (rc < 0) {
            return BOOT_EFLASH;
        }

        if (bootutil_buffer_is_erased(fap, &status, 1)) {
            if (found && !found_idx) {
                found_idx = i;
            }
        } else if (!found) {
            found = 1;
```

读回的循环咱们跟着走，从保留区的起点起按同样的步长逐条读，没写过的地方读出来是擦除态，已写与全擦的边界找出来了，`bs->idx` 与 `bs->state` 就算出来了（第 271 到 272 行）。

进度为什么要按扇区数留位置的问题，咱们在这里把答案收拢，换版的最小推进单位就是一个扇区分块，每块固定留下三个状态的记录位，最大扇区数乘 3 的格子不留够，最坏情况的进度就记不下，掉电恢复的推算就会出错。

## 扇区数与 scratch 大小的三道兼容检查

开工以前的布局要过三道兼容检查，干这活的函数是 `boot_slots_compatible()`（`swap_scratch.c` 第 295 到 395 行），返回 0 的时候不换版，走覆盖或拒绝的路子，检查全过了才返回 1（第 394 行），头一道咱们贴出来（第 310 到 314 行）。

```c
    if ((num_sectors_primary > BOOT_MAX_IMG_SECTORS) ||
        (num_sectors_secondary > BOOT_MAX_IMG_SECTORS)) {
        BOOT_LOG_WRN("Cannot upgrade: more sectors than allowed");
        return 0;
    }
```

头一道把数量查了，咱们看到主槽或副槽的扇区数超过 `BOOT_MAX_IMG_SECTORS` 就打日志放弃，打出的日志是 `Cannot upgrade: more sectors than allowed`，放弃的动作就是返回 0，换版类型就此降了级。这一道不算运行中的报错，启动判定阶段就决定了不提供换版式更新。

边界的事归第二道，两槽的扇区边界要能互相对齐，凭据在第 330 到 368 行的线性扫描里，两槽的扇区大小互不成整数倍就判不兼容，这一段的代码咱们没贴，位置交底就够了。

scratch 的容量是第三道，对齐出来的分块要装得进 scratch 才算数，注释自述它得装下两槽里更大的那块扇区，引文咱们贴出来（第 369 到 382 行）。

```c
#ifndef MCUBOOT_OVERWRITE_ONLY
        if (sz0 == sz1) {
            primary_slot_sz += sz0;
            secondary_slot_sz += sz1;
            /* Scratch has to fit each swap operation to the size of the larger
             * sector among the primary slot and the secondary slot.
             */
            if (sz0 > scratch_sz || sz1 > scratch_sz) {
                BOOT_LOG_WRN("Cannot upgrade: not all sectors fit inside scratch");
                return 0;
            }
            smaller = sz0 = sz1 = 0;
        }
#endif
```

三道检查的意思咱们收一句，扇区不是随便划的，太多、太碎或一块放不进 scratch 的布局，换版式的更新就干脆不提供了，布局要迁就擦除单位的道理，代码把它写成了三道检查。收尾还有一处兜底的拒绝咱们补在这里，扫描走完一遍以后两槽的边界没有正好对齐，或者折算出来的槽大小不相等，打出的就是 `Cannot upgrade: slots are not compatible`（第 385 到 391 行），这道在未开 `MCUBOOT_DECOMPRESS_IMAGES`（解压支持的编译开关）的时候才把守，过了它才轮到第 394 行的返回 1。

## 走不通的四种情况

头一种走不通的情形是扇区数超了上限，主槽或副槽的扇区数超过 `MCUBOOT_MAX_IMG_SECTORS`（默认 128 的取值在保留区小节念过），代码走到 `boot_slots_compatible()` 的数量检查（第 310 到 314 行），打出的就是上一小节见过的日志，咱们看到返回 0 以后换版就被拒了。这一手不是运行中报的错，启动判定阶段就把换版放弃了。

第二种情形出在一块扇区装不进 scratch 的时候，咱们量出来的触发条件是两槽按扇区对齐出的某个分块大于 scratch 区的大小，量尺寸的地方在 `boot_scratch_area_size`（第 317 行），量出来的活由 `swap_priv.h` 第 125 到 128 行的 `flash_area_get_size` 干，代码走到容量检查（第 376 到 379 行）就打出 `Cannot upgrade: not all sectors fit inside scratch` 的日志，返回的还是 0，换版也就不提供了。scratch 的大小没有编译期的检查，把关的只有运行时的这一道。

轮到重启恢复也有走不通的时候，读到不一致的进度就是第三种，上一次换版的时候进度写入被打断，保留区里出现了写过、又写过、中间夹着擦除态的排布，判 `invalid` 的位置在 `swap_read_status_bytes` 第 245 到 248 行，处理的一段咱们贴出来（第 251 到 265 行）。

```c
    if (invalid) {
        /* This means there was an error writing status on the last
         * swap. Tell user and move on to validation!
         */
#if !defined(__BOOTSIM__)
        BOOT_LOG_ERR("Detected inconsistent status!");
#endif

#if !defined(MCUBOOT_VALIDATE_PRIMARY_SLOT)
        /* With validation of the primary slot disabled, there is no way
         * to be sure the swapped primary slot is OK, so abort!
         */
        return BOOT_EBADSTATUS;
#endif
    }
```

结果是打出 `Detected inconsistent status!` 的错误，咱们对着编译门分开念，没开 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 的时候返回 `BOOT_EBADSTATUS`，换版也就作废了，开了的构建就带着疑点继续去验镜像。

第四种的情形出在写入本身，进度写入失败了，`boot_write_status()` 里的 `flash_area_write` 返回了非 0，原因可能是坏块引起的，也可能出在对齐没满足的时候，接口层把错误码带了回来。断言宏 `BOOT_STATUS_ASSERT` 的两种定义摆在 `swap_scratch.c` 第 35 到 48 行，咱们用话把它们分开说。

开了主槽校验的构建，失败只往 `boot_status_fails` 加了一笔，咱们核到这个只计数不停止的口径是给验证与模拟器准备的，没开的构建里宏展开成断言本身（`ASSERT(x)`），带断言的构建里就直接停机，三处调用咱们对过行号（第 828、875、972 行附近），都排在写完进度以后的那一步上。

## 终点、交接与证据

开头答应的终点咱们现在收回来，`while` 循环退出的时候 `last_sector_idx` 减成了负数，每个扇区分块都换了位置，`bs->idx` 也数到了分块的总数，`swap_run` 返回 0 的时候主槽已经换成了新镜像，保留区成了完整的尾部，进度格也全满了。

交接的三样咱们按清单报。接到的是已经选定的换版类型与目标镜像，判定链归讲单槽重刷与双槽换版各能提供什么保障的那一篇，结尾链的就是它，三张扇区表也备好了，备表的函数是 `boot_read_sectors`（`bootutil_misc.c` 第 652 到 728 行），它把 `boot_initialize_area` 对主槽、副槽与 scratch 各跑了一遍，两个函数是总调与分工的关系，写入单位在第 698 行顺带定好了。

改掉的咱们分内容与进度两头说，内容上每个扇区分块在主槽、副槽、scratch 之间轮转了一圈，进度上保留区按块乘三种状态逐格写满了记录，最后一块换完的时候保留区被重写成新主槽的固定尾部（位置核到 `swap_scratch.c` 第 926 到 961 行的收尾段），scratch 用完按从后往前的次序抹掉（第 977 到 987 行），注释自述这样防止抹一半掉电时把半擦的 scratch 抄回主槽。

留给下一段的状态咱们报过了，重启以后读回逻辑判出换版已完成（起点小节念过的 NONE 分支），镜像确认与回退的判断归开头链过的确认与回退那一篇。

本篇只看了源码，构建咱们没有做过，QEMU 与真正的开发板上也没有跑过，引文全部是现取的，行号用 `grep -n` 与带行号的 `nl -ba` 核对，写完以后又抽查了三处。

没核到位的事咱们照实列几条，flash 物理特性的展开只到上面那一句，scratch 换版是默认算法的判定依据在 `bootutil_priv.h` 第 107 到 130 行，前面是至多定义一个的编译检查（第 107 到 115 行），后面是全没定义时 `MCUBOOT_SWAP_USING_SCRATCH` 自动置 1 的兜底（第 122 到 130 行），选择项的本体在 Zephyr 的配置树里，本仓里咱们核不到它，咱们按兜底定义写默认。同构的算法还有 `swap_move.c` 与 `swap_offset.c` 两套，咱们没有采，加密支（`MCUBOOT_ENC_IMAGES` 一组宏管的加密路）与 `MCUBOOT_LOGICAL_SECTOR_SIZE` 的分支只报了位置，本篇的主路是 scratch。

本篇把擦除与写入的两种最小单位讲完了，布局与顺序为什么是这样的，篇名里的问题就有了答案。编八的第三篇是[单槽重刷与双槽换版各能提供什么保障](41-single-slot-vs-dual-slot.md)，换版类型的分岔归它接手，咱们到那里接着看。
