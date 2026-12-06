---
title: "42 · 更新到一半掉电，从哪里读出进度并判断下一步"
description: "跟着 MCUboot 读掉电重启后的续做路径，查表定出进度区，逐字节扫描读回断点，从断点把剩余分块换完，收尾标志补写齐。"
chapter: 8
order: 42
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - swap
  - resume
  - trailer
---

# 更新到一半掉电，从哪里读出进度并判断下一步

咱们读完了上一篇，上一篇把换版类型怎么判讲完了，判完的换版交给 `boot_perform_update()` 去搬，搬动途中掉电的时刻正是本篇接手的地方。换版做到一半就重启的话，MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，底下要配一个移植层）在下一轮启动里不做新的判定，它把上次的进度从保留区（槽尾记换版状态与进度的一小段区域）里读回来接着干，这个动作咱们跟着源码叫它续做。判定链的收尾在[单槽重刷与双槽换版各能提供什么保障](41-single-slot-vs-dual-slot.md)里，咱们从那里接着往掉电的方向走。

本篇假设咱们会 C 的基本语法，读得懂 `switch` 与 `goto` 摆出来的分支，编八的前三篇读过最好，槽尾字段、换版类型与擦写单位的叫法都从那里来，没读过的话也不要紧，用到的地方咱们会指回去。MCUboot 咱们读它提交 `e78d55046bc3` 的工作副本，正文里的行号全部对着这个提交，由笔者用 `grep -n` 与带行号的 `nl -ba` 现取，路径写的都是它在 MCUboot 仓里的位置。

主配置还是默认的 scratch 换版算法，七个策略宏一个都不定义的时候它自动启用，单选逻辑的交底在 `boot/bootutil/src/bootutil_priv.h` 第 122 到 130 行，第 40 篇与第 41 篇用的都是同一处。本篇引用的函数不全住在同一个守卫里，换版链的几处（`swap_read_status()` 的调用点、`boot_swap_sectors()`、`swap_run()` 与 `boot_complete_partial_swap()`）包在 `#ifndef MCUBOOT_OVERWRITE_ONLY` 的守卫里，读进度的基础函数倒是另一组守卫，`boot_status_reset()`、`boot_status_is_reset()` 与 `boot_write_status()` 挂的是排除 direct-xip 与 ram-load 的条件（`loader.c` 第 396 到 398 行），覆盖式的构建里它们照样编译，覆盖式的构建没有换版状态可续，direct-xip 与 ram-load 的两类构建不走咱们读的换版链，咱们只在边界上提一句。路线是这样排的，入口在 `boot/bootutil/src/loader.c` 第 1570 行的 `swap_read_status()`，它让 `swap_status_source()` 查表定出进度区（保留区里装进度记录的那一段）的位置，再由 `swap_read_status_bytes()` 逐字节地扫描进度格（一格一条的进度记录），读回断点（上次的换版停在第几个分块、做到哪一步，两个数都记在 `bs` 的字段里），`boot_status_is_reset()` 判的是要不要续做，续做的收尾归 `boot_complete_partial_swap()`，由 `swap_run()` 在第 1010 行跳过已经换完了的分块接着换，走完主路咱们就能说清，掉电之后 MCUboot 靠什么把没干完的活接上。

## 文档口径：续做排在整个流程的第一步

要把续做的位置定准，设计文档是最好用的参照，因为它把流程的顺序写得明白，相关的两段咱们贴出来，出处是 MCUboot 提交 `e78d55046bc3` 里 `docs/design.md` 的第 825 到 843 行。

```text
### [Resumed swaps](#resumed-swaps)

If MCUboot determines that it is resuming an interrupted swap (i.e., a reset
occurred mid-swap), it fully determines the operation to resume by reading the
`swap info` field from the active trailer and extracting the swap type from bits
0-3. The set of tables in the previous section are not necessary in the resume
case.

## [High-level operation](#high-level-operation)

With the terms defined, we can now explore the bootloader's operation.  First,
a high-level overview of the boot process is presented.  Then, the following
sections describe each step of the process in more detail.

Procedure:

1. Inspect swap status region; is an interrupted swap being resumed?
    + Yes: Complete the partial swap operation; skip to step 3.
    + No: Proceed to step 2.
```

Resumed swaps 一节的话说得很直白，MCUboot 判定自己在续做一次被打断的换版的时候，操作类型直接从活动保留区的 `swap info` 字段第 0 到 3 位剥出来，第 41 篇讲的那几张状态表在续做的场景里一张都不用查。高层流程的第 1 步（第 841 到 842 行）也是同一个意思，检查的是进度区，发现中断的换版就把剩余部分做完然后直接跳到第 3 步，有没有要换的镜像那个判定整个被绕开了。咱们用大白话把口径收拢，掉电重启以后的 MCUboot 不重新问要不要升级，它只问上次的活干到了哪里，然后把活干完就是了。

## 进度躺在哪个区，查表说了算

续做要读的进度格（源码里的 swap status entries，逐字节的状态记录）不在一个固定的位置，因为换版的过程中保留区会被搬来搬去，头一个分块的进度写在 scratch 区，之后的写在主槽，写入的节奏咱们放到写入侧的小节里再对照。所以重启后得判断上次干到了哪一步，才知道进度格现在躺着的区是哪个，这个活是由 `swap_status_source()` 干的，它对着一张来源表逐行地比对。进度格的扫描函数按编译策略有三份实现（`swap_move.c` 与 `swap_offset.c` 里各有一份），主路的实现连同来源表都在 `boot/bootutil/src/swap_scratch.c`，表的声明加头一行表项咱们贴出来（`boot/bootutil/src/swap_scratch.c` 第 419 到 433 行）。

```c
static const struct boot_status_table boot_status_tables[] = {
    {
        /*           | primary slot | scratch      |
         * ----------+--------------+--------------|
         *     magic | Good         | Any          |
         * copy-done | Set          | N/A          |
         * ----------+--------------+--------------'
         * source: none                            |
         * ----------------------------------------'
         */
        .bst_magic_primary_slot =     BOOT_MAGIC_GOOD,
        .bst_magic_scratch =          BOOT_MAGIC_NOTGOOD,
        .bst_copy_done_primary_slot = BOOT_FLAG_SET,
        .bst_status_source =          BOOT_STATUS_SOURCE_NONE,
    },
```

咱们数下来表的行数是四行，行号都是笔者现核过的。头一行要求的是主槽 magic GOOD、scratch 区 magic NOTGOOD、主槽 copy_done 已写，判出来的是 NONE，表示的是没有进行中的换版（第 420 到 433 行）。第二行是同前两个条件、copy_done 没写的组合，判的是 PRIMARY_SLOT（第 435 到 448 行）。第三行让主槽的 magic 任意、scratch 区的 magic GOOD，判的是 SCRATCH（第 450 到 463 行）。第四行收的是主槽 magic UNSET 加 copy_done 没写，判的也是 PRIMARY_SLOT，注释自述它代表的是两种情况之一，一种是从没换过版的机器，另一种是回退做到一半、进度留在了主槽（第 464 到 481 行）。命中的行给出的就是 `BOOT_STATUS_SOURCE_*` 值，它说的是进度格该从哪个区读，四个常量摆在 `boot/bootutil/src/bootutil_area.h` 的第 53 到 57 行，咱们读出 NONE、SCRATCH、PRIMARY_SLOT、ERROR，它们的值依次是 0 到 3。

匹配循环咱们贴出来（同文件第 535 到 547 行）。

```c
    for (i = 0; i < BOOT_STATUS_TABLES_COUNT; i++) {
        table = &boot_status_tables[i];

        if (boot_magic_compatible_check(table->bst_magic_primary_slot,
                          state_primary_slot.magic) &&
#ifdef MCUBOOT_SWAP_USING_SCRATCH
            boot_magic_compatible_check(table->bst_magic_scratch,
                          state_scratch.magic) &&
#endif
            (table->bst_copy_done_primary_slot == BOOT_FLAG_ANY ||
             table->bst_copy_done_primary_slot == state_primary_slot.copy_done))
        {
            source = table->bst_status_source;
```

循环的比对方式咱们跟着读，magic 的通配交给兼容检查，copy_done 的通配直接写在条件里，全部条件对上的行命中，命中后打一条 `Boot source` 开头的日志并返回该行的 source（第 560 到 565 行），一行都不中的话返回 NONE（第 569 到 570 行）。进循环以前还有函数的准备动作，它把主槽与 scratch 区的 swap state 各读一遍（第 517 到 529 行），读失败了就返回 `BOOT_STATUS_SOURCE_ERROR`，咱们核到的出口在第 520 到 522 行与第 526 到 528 行。多镜像的构建里还有一道降格，scratch 区记录的镜像号不是当前镜像的话 source 落成 NONE（第 549 到 558 行），单镜像的主路不经过这道降格。design.md 第 648 到 650 行讲 scratch 区为所有镜像的换版共用、掉电时要区分保留区属于谁，那是设计文档的叙述，咱们照引观点而不逐句对代码。

## 读回的总入口：swap_read_status 分派与剥类型

查表只是定了位置，真正把进度读回内存的是 `swap_read_status()`，调用点在 `boot_prepare_image_for_update()` 里（`boot/bootutil/src/loader.c` 的第 1570 行），每次启动的时候都执行，函数本体住在 `boot/bootutil/src/swap_misc.c` 的第 171 到 224 行，整个文件只在三种换版策略宏任一定义的时候才编译（第 34 行），文件尾收在第 271 行的位置（第 41 篇交过底的就是同一处守卫）。要补一句路线上的口径，判断下一步的入口判断与续做分岔都在 `loader.c`，`swap_misc.c` 承担的是分派与读回。函数的头一段咱们贴出来（`boot/bootutil/src/swap_misc.c` 第 171 到 188 行）。

```c
int
swap_read_status(struct boot_loader_state *state, struct boot_status *bs)
{
    const struct flash_area *fap;
    uint32_t off;
    uint8_t swap_info;
    int rc;

    bs->source = swap_status_source(state);
    switch (bs->source) {
    case BOOT_STATUS_SOURCE_NONE:
        return 0;

#ifdef MCUBOOT_SWAP_USING_SCRATCH
    case BOOT_STATUS_SOURCE_SCRATCH:
        fap = state->scratch.area;
        break;
#endif
```

头一段的分派咱们跟着读，`bs->source` 记下查表的结果（第 179 行），source 是 NONE 的时候直接返回零，表示的是没有进行中的换版，`bs` 保持的是复位初值，后面走第 41 篇的正常判定。SCRATCH 分支选的进度区是 scratch 区（第 184 到 188 行），咱们没贴出来的后半还有三个分支，PRIMARY_SLOT 选的是主槽（第 190 到 192 行），ERROR 返回的是 `BOOT_EFLASH`（第 194 到 195 行），其余值断言失败时返回的是 `BOOT_EBADARGS`（第 197 到 199 行）。选好区以后的事咱们贴出来（同文件第 204 到 224 行）。

```c
    rc = swap_read_status_bytes(fap, state, bs);
    if (rc == 0) {
        off = boot_swap_info_off(fap);
        rc = flash_area_read(fap, off, &swap_info, sizeof swap_info);
        if (rc != 0) {
            rc = BOOT_EFLASH;
            goto done;
        }

        if (bootutil_buffer_is_erased(fap, &swap_info, sizeof swap_info)) {
            BOOT_SET_SWAP_INFO(swap_info, 0, BOOT_SWAP_TYPE_NONE);
            rc = 0;
        }

        /* Extract the swap type info */
        bs->swap_type = BOOT_GET_SWAP_TYPE(swap_info);
    }

done:
    return rc;
}
```

后半段做的是两样活。扫描进度格的调用在第 204 行，细节咱们放到下一节。扫成功的话再补读 `swap_info` 字段。整个字节还是擦除态的话，咱们就把类型当 NONE 处理。否则的话，咱们把低 4 位剥出来填进 `bs->swap_type`（第 206 到 219 行，这一段的错误码由咱们看着上抛）。错了的话都经 done 标签（第 222 到 223 行）返回。这一段第 41 篇引过了，末行收在 224 行的位置。分支上咱们补两句，`swap_read_status_bytes()` 返回非零的时候剥类型整个跳过，错误码原样上抛（第 205 行的条件不成立就直接到 done），`swap_info` 读失败的话走 `goto done` 带出 `BOOT_EFLASH`（第 208 到 211 行）。读到这里重启后的 MCUboot 知道了两件事，上次的活记录在哪（source），当时干的是哪种活（swap_type），断点本身（干到第几块）是由扫描填进 `bs` 的，咱们下一节就去看扫描。

## 逐字节扫描进度格

扫描的舞台咱们交代清楚，进度格从进度区的固定起点摆起，起点是由 `boot_status_off()` 算出来的（`boot/bootutil/src/bootutil_misc.c` 第 135 到 155 行），算法是从区尾往前数出保留区的大小，容量的算法在 `boot_status_entries()` 里（同文件第 120 到 133 行），scratch 区的容量只容得下 `BOOT_STATUS_STATE_COUNT` 个进度格，主槽或副槽容的是它的 `BOOT_STATUS_MAX_ENTRIES` 倍。`BOOT_STATUS_STATE_COUNT` 在默认的 scratch 算法下是 3（`boot/bootutil/src/bootutil_area.h` 第 45 到 46 行的 `#else` 分支），三步一记的来历在写入侧的小节里能对上。

还要交代一句的是，`swap_read_status_bytes()` 的实现按策略共有三份，`swap_move.c` 的第 168 行与 `swap_offset.c` 的第 251 行各摆着一份，位置是笔者用 grep 核到的，咱们主路读的实现是 `swap_scratch.c` 第 205 到 276 行。函数的开头与容量检查咱们贴出来（`boot/bootutil/src/swap_scratch.c` 第 205 到 227 行）。

```c
/**
 * Reads the status of a partially-completed swap, if any.  This is necessary
 * to recover in case the boot lodaer was reset in the middle of a swap
 * operation.
 */
int
swap_read_status_bytes(const struct flash_area *fap,
        struct boot_loader_state *state, struct boot_status *bs)
{
    uint32_t off;
    uint8_t status;
    int max_entries;
    int found;
    int found_idx;
    int invalid;
    int rc;
    int i;

    off = boot_status_off(fap);
    max_entries = boot_status_entries(BOOT_CURR_IMG(state), fap);
    if (max_entries < 0) {
        return BOOT_EBADARGS;
    }
```

扫描循环是本节的重头，咱们贴出来（同文件第 229 到 249 行）。

```c
    found = 0;
    found_idx = 0;
    invalid = 0;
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
        } else if (found_idx) {
            invalid = 1;
            break;
        }
    }
```

循环后面的收尾处理咱们也贴出来（同文件第 251 到 276 行）。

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

    if (found) {
        if (!found_idx) {
            found_idx = i;
        }
        bs->idx = (found_idx / BOOT_STATUS_STATE_COUNT) + 1;
        bs->state = (found_idx % BOOT_STATUS_STATE_COUNT) + 1;
    }

    return 0;
}
```

扫描的依据咱们把它说清，扫描能成立靠的是进度格的写法，写入侧每做一步就往下一个字节位写一个非擦除的值（装的是 `bs->state`，取的是 1、2、3 之一），所以读到第几个字节为止，就等于上次的活干到了第几步。函数从进度区的起点起逐字节读（第 232 到 234 行），步长是写入的对齐单位 `BOOT_WRITE_SZ(state)`，见过非擦除字节（found 置位）以后遇到的头一个擦除字节就是断点，咱们把它记进 found_idx（第 239 到 242 行），擦除之后又冒出非擦除字节的话，进度区算交错损坏了，而后置 invalid 再跳出循环（第 243 到 248 行）。换算落在收尾的几行里（第 271 到 272 行），found_idx 除以 3 得到的是第几个分块，咱们把它填进 `bs->idx`（从 1 起），除 3 的余数得到该分块内的第几步，填的是 `bs->state`（从 1 起）。全程进度区都是擦除态（found 为零）的时候，`bs` 保持 `boot_status_reset()` 给的初值，也就是没有断点的情形。

invalid 的处置跟着配置走，咱们把它说清。开了 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 的构建打一条 `Detected inconsistent status` 的日志后继续往下走（第 252 到 253 行的注释自述交给后面的镜像验证兜底），没开的构建返回 `BOOT_EBADSTATUS` 中止续做（第 259 到 264 行）。进度格读失败的话返回 `BOOT_EFLASH`（第 235 到 237 行），容量算不出来的话返回 `BOOT_EBADARGS`（第 225 到 227 行）。引文函数头注释里的 lodaer 是源码原文的拼写，咱们逐字贴而不改。本节的白话咱们收一句，写过的字节保持写入后的值，没写过的保持擦除的值，从头数到断掉的位置，断点就出来了，空白后面又冒出写入值的话，进度区就算坏了，走进失败场景的小节。

## 写入侧对照：干活三步，一步一记

读回的规则得对着写入侧看才完整，咱们把写入的几处位置报一下。写一个进度字节的底层是 `boot_write_status()`（`boot/bootutil/src/loader.c` 第 445 到 489 行），外面套的守卫排除的是 direct-xip 与 ram-load，收束的位置在第 490 到 491 行。换版起步时把类型与规模写进保留区的活归 `swap_status_init()`（`boot/bootutil/src/swap_misc.c` 第 108 到 169 行），它在第 132 到 137 行写的是 `swap_info`（第 41 篇引过这段），第 146 到 149 行写的字段是 `swap_size`，第 167 到 168 行的注释自述 magic 必须最后写，因为它标记的是保留区有效。

单分块的搬运由 `boot_swap_sectors()` 干（`boot/bootutil/src/swap_scratch.c` 第 711 到 990 行），三个状态段咱们数出来在第 781 到 831、833 到 878 与第 880 到 988 行，整段连同后面的 `swap_run()` 都被覆盖守卫段包着，包的范围是第 573 行起到第 1023 行止。第一步的开头咱们贴出来（`boot/bootutil/src/swap_scratch.c` 第 781 到 796 行）。

```c
    if (bs->state == BOOT_STATUS_STATE_0) {
        BOOT_LOG_DBG("erasing scratch area");
        rc = boot_erase_region(fap_scratch, 0, flash_area_get_size(fap_scratch), false);
        if (rc != 0) {
            return rc;
        }

        if (bs->idx == BOOT_STATUS_IDX_0) {
            /* Write a trailer to the scratch area, even if we don't need the
             * scratch area for status.  We need a temporary place to store the
             * `swap-type` while we erase the primary trailer.
             */
            rc = swap_status_init(state, fap_scratch, bs);
            if (rc != 0) {
                return rc;
            }
```

三步的走法咱们按 `bs->state` 的值过一遍。第一步（第 781 到 831 行）擦的是整个 scratch 区，首个分块还要在 scratch 保留区跑一次 `swap_status_init()`（第 793 行的调用），引文里的注释自述擦主槽保留区的时候要有个临时的地方放 swap-type，接着把副槽的一块拷进 scratch（第 822 到 823 行），写完了一个进度字节、state 升到 1（第 828 到 829 行）。第二步（第 833 到 878 行）擦的是副槽对应范围，将主槽的对应块拷进副槽，再写完了一个进度字节，写进度的落点在第 875 到 876 行，state 就升到 2 了。第三步（第 880 到 988 行）擦的是主槽对应范围，把保存在 scratch 的块拷回主槽（第 911 到 912 行）。

咱们判断的是当前块动没动过保留区，看的是 `bs->use_scratch`，它只在首个分块的时候为真（判据在第 779 行），为真的话还要把 scratch 里的状态抄回主槽，抄回的时候补写 image_ok、swap_info、swap_size，补写的字段还有 magic（第 917 到 962 行）。收尾的推进与擦除咱们贴出来（同文件第 964 到 987 行）。

```c
        /* If we wrote a trailer to the scratch area, erase it after we persist
         * a trailer to the primary slot.  We do this to prevent mcuboot from
         * reading a stale status from the scratch area in case of immediate
         * reset.
         */
        erase_scratch = bs->use_scratch;
        bs->use_scratch = 0;

        rc = boot_write_status(state, bs);
        bs->idx++;
        bs->state = BOOT_STATUS_STATE_0;
        BOOT_STATUS_ASSERT(rc == 0);

        if (erase_scratch) {
           /* Scratch trailers MUST be erased backwards, this is to avoid an issue whereby a
            * device reboots in the process of erasing the scratch if it erased forwards, if that
            * happens then the scratch which is partially erased would be wrote back to the
            * primary slot, causing a corrupt unbootable image
            */
            rc = boot_scramble_region(fap_scratch, 0, flash_area_get_size(fap_scratch), true);
            if (rc != 0) {
                return rc;
            }
        }
```

收尾几行的意思咱们顺着读，进度字节写完了以后 `bs->idx` 加一、state 归零（第 972 到 974 行），这一轮的记录就算做完了。动过 scratch 的话把它整个擦掉，注释自述的是必须从尾往前擦，按顺序擦的时候掉电会留下半擦的 scratch，被抄回主槽的话就是坏镜像（第 978 到 982 行）。`BOOT_STATUS_ASSERT` 在开了 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 的构建里只把失败计数、不中止（`swap_scratch.c` 第 40 到 48 行），计数的变量 `boot_status_fails` 在第 39 行，没开的构建里它就是普通断言。

进度字节写到哪个区、写到哪个偏移的问题，咱们看 `boot_write_status()` 的本体（`boot/bootutil/src/loader.c` 第 472 到 489 行）。

```c
    off = boot_status_off(fap) +
          boot_status_internal_off(bs, BOOT_WRITE_SZ(state));
    align = flash_area_align(fap);
    erased_val = flash_area_erased_val(fap);
    memset(buf, erased_val, BOOT_MAX_ALIGN);
    buf[0] = bs->state;

    BOOT_LOG_DBG("writing swap status; fa_id=%d off=0x%lx (0x%lx)",
                 flash_area_get_id(fap), (unsigned long)off,
                 (unsigned long)flash_area_get_off(fap) + off);

    rc = flash_area_write(fap, off, buf, align);
    if (rc != 0) {
        rc = BOOT_EFLASH;
    }

    return rc;
}
```

落点的选法咱们报一下，写到哪个区是由 `bs->use_scratch` 决定的，为真的时候写 scratch 区，为假的时候写主槽保留区（`boot/bootutil/src/loader.c` 第 461 到 470 行），偏移是由 `boot_status_off()` 加 `boot_status_internal_off()` 算出来的（第 472 到 473 行），内容是 `buf[0] = bs->state` 的一个字节，擦除值填满对齐的单位（第 474 到 477 行）。本节的白话咱们这样收，每个分块动工的时候把步骤号写进保留区，而后才擦、才拷，咱们每换一小块就推进一个字节位。掉电打断的只会是某一步的中间，已经写下的字节都在原地，这正是前一小节的扫描能读回断点的原因。

## 续做分岔与收尾补写

分岔所在的函数咱们接上开头的话头，`boot_prepare_image_for_update()` 在槽兼容检查通过以后复位的是 `bs`、调的是 `swap_read_status()`（`boot/bootutil/src/loader.c` 第 1566 到 1570 行），读状态失败的话打一条失败的日志，直接返回的出口在第 1575 到 1577 行。读回的 `bs` 里有没有断点，咱们靠 `boot_status_is_reset()` 来判（第 1605 行），函数本体在后面讲内存样子的小节里，分岔本身咱们贴出来（`boot/bootutil/src/loader.c` 第 1602 到 1626 行）。

```c
        /* Determine if we rebooted in the middle of an image swap
         * operation. If a partial swap was detected, complete it.
         */
        if (!boot_status_is_reset(bs)) {

#if (BOOT_IMAGE_NUMBER > 1)
            boot_review_image_swap_types(state, true);
#endif

#ifdef MCUBOOT_OVERWRITE_ONLY
            /* Should never arrive here, overwrite-only mode has
             * no swap state.
             */
            ASSERT(0);
#else
            /* Determine the type of swap operation being resumed from the
             * `swap-type` trailer field.
             */
            rc = boot_complete_partial_swap(state, bs);
            if (rc != 0) {
                BOOT_LOG_ERR("Failed to complete interrupted swap; Image=%u",
                             BOOT_CURR_IMG(state));
                return rc;
            }
#endif
```

分岔的读法咱们过一遍，`boot_status_is_reset()` 为假的话就是有断点，这时候续做调的是 `boot_complete_partial_swap()`（第 1620 行），续做失败的话打日志返回（第 1621 到 1624 行），覆盖式的构建走到这里是逻辑错误，由断言挡了下来（第 1611 到 1615 行）。多镜像的构建在续做以前还复核一遍各镜像的类型（第 1607 到 1609 行），单镜像的主路不经过这一步的检查。续做收尾的函数咱们贴出前半（同文件第 1409 到 1424 行）。

```c
#if !defined(MCUBOOT_OVERWRITE_ONLY)
static int
boot_complete_partial_swap(struct boot_loader_state *state,
        struct boot_status *bs)
{
    int rc;

    /* Determine the type of swap operation being resumed from the
     * `swap-type` trailer field.
     */
    rc = boot_swap_image(state, bs);
    if (rc != 0) {
        return rc;
    }

    BOOT_SWAP_TYPE(state) = bs->swap_type;
```

前半段的意思咱们说清，剩余分块的搬运整个交给 `boot_swap_image()`（第 1419 行，分块怎么跳过归后面讲 `swap_run()` 的小节），成功以后 `BOOT_SWAP_TYPE(state)` 就从 `bs->swap_type` 落定了（第 1424 行）。函数后半咱们用文字交代（第 1426 到 1453 行），`BOOT_SWAP_TYPE_REVERT`（回退旧版）与 `BOOT_SWAP_TYPE_PERM`（换到新版）补写的是 image_ok（第 1429 到 1435 行），升级类的类型补写的是 copy_done（第 1437 到 1442 行），类型落成 `BOOT_SWAP_TYPE_PANIC`（副槽镜像坏了）就打一条 `panic` 的日志进死循环（第 1444 到 1450 行），与第 41 篇讲过的 `boot_perform_update()` 收尾是同一套补写逻辑。续做成功以后代码还会重读两个槽的镜像头，参数传的 bs 是 NULL（第 1627 到 1647 行），注释把原因写明了，换完以后镜像头已经对调了，不能再按断点时的位置读。本节的白话咱们对回文档那句承诺，续做不需要的是状态表，分岔只看 `boot_status_is_reset()` 的一个判断，类型照搬的是 `bs->swap_type`，第 41 篇判定用的状态表在续做路径上一行都不查。

## 从断点接着换，做完的分块跳过去

续做的规模不重算，咱们把这一点当成全节的线索。全新换版的时候 `boot_swap_image()` 读两个槽的镜像头算出 copy_size（`boot/bootutil/src/loader.c` 第 1206 到 1256 行），续做的时候跳过这段，直接用 `boot_find_status()` 定位还有效的那片保留区（第 1264 行，能找到靠的是 magic 最后写这一点，`boot/bootutil/src/bootutil_misc.c` 第 188 到 194 行的注释交代过），读回来的 `swap_size` 存进 `bs->swap_size`（第 1265 行）。读规模的落点咱们贴出来（`boot/bootutil/src/loader.c` 第 1257 到 1274 行）。

```c
    } else {
        /*
         * If a swap was under way, the swap_size should already be present
         * in the trailer...
         */
        uint32_t max_size = app_max_size(state);

        fap = boot_find_status(state, image_index);
        if (fap == NULL || boot_read_swap_size(fap, &bs->swap_size) != 0) {
            BOOT_LOG_ERR("Failed to read swap size; Image=%u", image_index);
            return BOOT_EFLASH;
        }

        if (!swap_size_valid(state, bs->swap_size)) {
            BOOT_LOG_ERR("Invalid swap size %" PRIu32 "; Image=%u",
                         bs->swap_size, image_index);
            return BOOT_EBADSTATUS;
        }
```

规模这一步的出口咱们数了数有三条，读不出来的话打日志返回 `BOOT_EFLASH`（第 1266 到 1267 行），数值过不了 `swap_size_valid()` 打日志返回 `BOOT_EBADSTATUS`（第 1270 到 1274 行），超过最大镜像大小的话同样返回 `BOOT_EFLASH`（第 1279 到 1283 行），都走通了才带着断点进 `swap_run()`（第 1303 行）。续做循环咱们贴出来（`boot/bootutil/src/swap_scratch.c` 第 993 到 1023 行）。

```c
int
swap_run(struct boot_loader_state *state, struct boot_status *bs,
         uint32_t copy_size)
{
    uint32_t sz;
    int first_sector_idx;
    int last_sector_idx;
    uint32_t swap_idx;
    int rc;

    BOOT_LOG_INF("Starting swap using scratch algorithm.");

    last_sector_idx = find_last_sector_idx(state, copy_size);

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

    return 0;
}
#endif /* !MCUBOOT_OVERWRITE_ONLY */
```

循环的走法咱们顺一遍，`swap_run()` 从 copy_size 覆盖的最后一个扇区起由后往前逐块换（第 1005 与第 1008 行推进），第 1010 行就是断点续做的落点，序号 `swap_idx` 比 `bs->idx - BOOT_STATUS_IDX_0` 小的分块说明已经换过，跳过的块咱们不去碰，其余的调 `boot_swap_sectors()`（第 1011 行，就是写入侧那一小节讲的三步），全部换完了就返回零（第 1021 行）。`bs->idx` 是初值 1 的时候差值是零，每块的条件都成立、整场照换，所以续做循环对全新换版同样适用。换失败的话错误码上抛，`boot_swap_image()` 打一条 `Swap failed` 的日志（第 1312 到 1314 行）。本节的白话咱们收在判据上，断点记的是已完成几个分块，循环里拿当前分块的序号跟它比一比，做过的直接略过，没做的从那里接着干，规模咱们也不重算，因为写入侧起步的时候已经把 swap_size 写进保留区，读回来就是当时定的数。

## 断点在内存里的样子

读回的终点是几个带名字的字段，咱们把载体亮出来，整条续做链传的都是 `struct boot_status`（`boot/bootutil/src/bootutil_priv.h` 第 145 到 168 行，跟它摆在一起的还有步骤常量）。

```c
/*
 * Maintain state of copy progress.
 */
struct boot_status {
    uint32_t idx;         /* Which area we're operating on */
    uint8_t state;        /* Which part of the swapping process are we at */
    uint8_t op;           /* What operation are we performing? */
    uint8_t use_scratch;  /* Are status bytes ever written to scratch? */
    uint8_t swap_type;    /* The type of swap in effect */
    uint32_t swap_size;   /* Total size of swapped image */
#ifdef MCUBOOT_ENC_IMAGES
    uint8_t enckey[BOOT_NUM_SLOTS][BOOT_ENC_KEY_ALIGN_SIZE];
#ifdef MCUBOOT_SWAP_SAVE_ENCTLV
    uint8_t enctlv[BOOT_NUM_SLOTS][BOOT_ENC_TLV_ALIGN_SIZE];
#endif
#endif
    int source;           /* Which slot contains swap status metadata */
};

#define BOOT_STATUS_IDX_0   1

#define BOOT_STATUS_STATE_0 1
#define BOOT_STATUS_STATE_1 2
#define BOOT_STATUS_STATE_2 3
```

字段跟前面各节的对应关系咱们逐个对上，`idx` 记分块序号（续做循环里的判据），`state` 记块内步骤（三步一记的那三步），`op` 记的是操作类型（默认 scratch 算法只有 MOVE，到了 offset 策略才有 SWAP，对应的常量在 `bootutil_priv.h` 第 132 到 137 行），`use_scratch` 标记的是这一块动没动 scratch 保留区，`swap_type` 是从 `swap_info` 剥出来的，`swap_size` 是从进度区读回来的，`source` 记的是进度区在哪一侧。开加密的构建多两块键缓冲（第 155 到 160 行），本篇没采它的读回路径。判有没有断点的函数咱们贴出来（`boot/bootutil/src/loader.c` 第 423 到 434 行）。

```c
bool
boot_status_is_reset(const struct boot_status *bs)
{
    return (
#if defined(MCUBOOT_SWAP_USING_OFFSET)
            bs->op == BOOT_STATUS_OP_SWAP &&
#else
            bs->op == BOOT_STATUS_OP_MOVE &&
#endif
            bs->idx == BOOT_STATUS_IDX_0 &&
            bs->state == BOOT_STATUS_STATE_0);
}
```

判断的逻辑咱们念一遍，`boot_status_is_reset()` 对初值用的字段是 op、idx、state 三个，全对上的话就是从没动过，续做分岔看的就是它。初值的设定归 `boot_status_reset()`（`boot/bootutil/src/loader.c` 第 399 到 421 行），第 411 行把 source 归了零，第 413 到 417 行按策略设的是 op，idx、state 回到 1 的是第 418 到 420 行，类型的落点是 NONE。本节的白话咱们这么收，flash 里留下的痕迹是逐字节的，内存里的样子是这几个带名字的字段，续做分岔与续做循环的判断全在它们身上做，两边的对应关系对上了，掉电的损失就只剩没写完的那一步。

## 走不通的几种情形

进度区交错损坏的场景咱们摆在前头，扫描发现擦除字节之后又出现非擦除字节的话就置 invalid（第 243 到 248 行），成因的来历代码里没有写，咱们不替它断言，只说的是判据。代码走到的是 `swap_read_status_bytes()` 的收尾（第 251 到 264 行），打一条 `Detected inconsistent status` 的日志（第 256 行），没开 `MCUBOOT_VALIDATE_PRIMARY_SLOT` 的构建返回 `BOOT_EBADSTATUS`（第 259 到 264 行），开了的继续往下走，交给后面的镜像验证兜底（第 252 到 253 行的注释自述）。写进度的一侧还有一道配合，开了验证的构建里 `BOOT_STATUS_ASSERT` 只计数不中止（`swap_scratch.c` 第 40 到 48 行），换完后把计数打出来的是 `boot_swap_image()`（`loader.c` 第 1305 到 1311 行）。结果咱们按配置分开说，没开验证的话错误码经 `swap_read_status()` 上抛，`boot_prepare_image_for_update()` 打了日志就返回（第 1575 到 1577 行），本次不启动的是镜像，进度留在了原处，下次重启在同一条路上再遇的也是它，开了验证则可能带病续做，坏镜像由 `boot_validate_slot` 挡住了，它的失败出口第 41 篇采过。

另一类的坏法出在进度来源上，主槽或 scratch 区的 swap state 读失败，`swap_status_source()` 返回的是 `BOOT_STATUS_SOURCE_ERROR`（出口在第 520 到 522 与第 526 到 528 行），`swap_read_status()` 的 switch 落到 ERROR 分支返回 `BOOT_EFLASH`（`swap_misc.c` 第 194 到 195 行），错误走的还是上一段同一条上抛路径，本次同样不启动的是镜像，咱们就不再重复结果了。

规模读不出来是续做独有的坏法，咱们把它可能的三种来路并排说。一种是保留区里找不到有效的 magic（`boot_find_status()` 返回 NULL）。再一种是 `swap_size` 字段出了毛病：它是擦除值或零（`boot_read_swap_size()` 的检查在 `bootutil_misc.c` 第 230 到 233 行，返回的是 `BOOT_EFLASH`）。第三种来路是规模本身越了界，读回的数过不了 `swap_size_valid()` 的关，或者超过了 `app_max_size()` 的上限。三种来路到这儿齐了。出口咱们对着行号报，`loader.c` 第 1264 到 1267 行打日志返回的是 `BOOT_EFLASH`，第 1270 到 1274 行打日志返回的是 `BOOT_EBADSTATUS`，第 1279 到 1283 行超限返回的也是 `BOOT_EFLASH`，错误经 `boot_complete_partial_swap()`（第 1420 到 1422 行）收的就是这里的上抛，落点是续做分岔的失败出口（第 1621 到 1624 行）。本次的结果是不启动，保留区里的断点还在，下次重启咱们跟着重走整条读进度的链。

掉电本身在续做途中再来一次的场景，咱们反而要说它能自愈，靠的是写入侧的安排，每一步动它的下一块目标区以前，上一步的进度字节已经写进保留区（三次写进度在第 828、875、972 行），scratch 区的收尾擦除走反向（第 983 行），第 978 到 982 行的注释自述，为的是防半擦的 scratch 被抄回主槽。重启以后回到本篇的起点（`loader.c` 第 1570 行）重读进度，`bs->idx` 与 `bs->state` 停在最后写完的那个字节上，`swap_run()` 跳过已完成的分块接着换，一遍遍地如此往复，直到换完或者走进上面三类出口中的一个。

## 终点、交接与证据

终点的样子咱们收拢一下。续做走完的标志咱们数出来是两条，一条是剩余分块换完了，另一条是收尾标志也补写齐了。改动咱们逐项报。剩余分块的搬运是在续做循环里完成的（第 1011 行）。image_ok 的补写咱们看着它落在 `BOOT_SWAP_TYPE_REVERT` 与 `BOOT_SWAP_TYPE_PERM` 两类，出处是第 1429 到 1435 行的代码。copy_done 的补写在升级类类型下也有，出处是第 1437 到 1442 行的代码。类型的落定咱们对到第 1424 行核过。有一条容易忽略的咱们补上。进度区本身倒不清零这件事咱们也交代了，换完以后靠 magic 与 copy_done 的组合让来源表判出 NONE（`swap_scratch.c` 第 420 到 433 行），留下的痕迹不再被当成断点。

接到的输入咱们也理一遍。换版类型来自前面讲的判定链。续做的场景下，它从 `swap_info` 读回（读回总入口的小节里讲过）。保留区布局的交底咱们写在讲 Flash 擦写单位的那一篇里，那一篇的名字咱们不再复述，咱们接着往下走。槽兼容检查在续做以前已经过了（`loader.c` 第 1566 行）。交给下一段的活咱们点个名，是逐镜像的重验与启动选择（`context_boot_go()`，`loader.c` 咱们从第 2127 行起数，第 41 篇的交接口径相同），应用侧给不给确认、新版卡住怎么回退，这一问的答案归下一篇文章，防降级与安全计数器归讲回退与降级差别的那一篇。

证据的话咱们按实报，本篇只看了源码，完整的构建没有做过，QEMU 与真正的开发板上也没有跑过，引文与行号咱们全部对着提交 `e78d55046bc3` 现取核对过。没核到的事咱们列在明处，条目交错损坏的真实成因源码里没有，咱们只写了判据与后果，flash 的擦除值与写入粒度由移植层的 `flash_area_*` 后端决定，本仓只有接口头而已 `flash_map_backend/flash_map_backend.h`，具体值咱们核不到，所以正文一律说写入一个非擦除值，`boot_swap_size_off()` 的偏移计算与 `UNSET_SWAP_SIZE` 的值咱们没展开，正文只讲到读回规模并做了校验，design.md 第 648 到 650 行那段照引的是设计文档的观点。

到这里掉电打不断的整条链就走完了。换版做完了，标志也补写齐了。咱们还要看的是新镜像能不能常住下来。下一关看的是应用侧给不给确认。没人确认的时候怎么回到旧版，这一问的答案归在[试启动之后谁确认成功，新版卡住时怎么回到旧版](43-confirm-or-roll-back.md)的那一篇里，咱们到那里接着看。
