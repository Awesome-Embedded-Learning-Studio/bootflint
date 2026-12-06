---
title: "41 · 单槽重刷与双槽换版各能提供什么保障"
description: "跟着 MCUboot 读换版类型的判定链，看 NONE、TEST、PERM、REVERT 各自在什么字段组合下成立，FAIL 与 PANIC 什么时候出现，单槽与覆盖式把哪些保障编译掉了。"
chapter: 8
order: 41
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - swap
  - trailer
  - dfu
---

# 单槽重刷与双槽换版各能提供什么保障

本篇是编八的第三篇。上一篇收在 scratch 换版跑完的时刻，每个扇区分块都换了位置，槽尾保留区里记进度的那些格子也写满了，保留区成了完整的尾部（保留区是双槽布局里槽尾那几小节专门记交换状态与进度的区域），讲确认的那一篇咱们还会回到它，它的正题是[试启动之后谁确认成功，新版卡住时怎么回到旧版](43-confirm-or-roll-back.md)的那一篇。搬动的经过在[Flash 擦写的最小单位怎样影响布局和更新顺序](40-flash-erase-units.md)里，咱们不再重复。换版该不该发生的问题，其实是启动那一刻由判定链定下来的，本篇就把判定链从槽尾的字段一路读到类型的分派。

本篇假设咱们会 C 的基本语法，读得懂 `#if` 与 `#ifdef` 围出来的代码，编八的前两篇咱们读过最好，槽尾、换版与擦写单位的叫法都从那里来，没读过的话也不要紧，用到的地方咱们会指回去。MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，而底下要配一个移植层）咱们读它提交 `e78d55046bc3` 的工作副本，正文里的行号全都对着这个提交，路径写的都是它在 MCUboot 仓里的位置，行号是笔者用 `grep -n` 与带行号的 `nl -ba` 现取的。

主配置是默认的 scratch 换版 `MCUBOOT_SWAP_USING_SCRATCH`，它的交底在第 40 篇（`boot/bootutil/src/bootutil_priv.h` 第 122 到 130 行），判定链本身的代码在覆盖式与三种换版策略下都编译，覆盖式是只把副槽内容盖进主槽的路子，对应篇名里的重刷二字。本篇的路线从两个槽槽尾的四样字段出发，中间经过换版表与判定函数的核对，到 `context_boot_go()` 的类型分派走完、`boot_perform_update()` 把收尾标志补写齐为止，读完咱们就能说出 NONE、TEST、PERM、REVERT 各自在什么字段组合下成立，也就能对上 FAIL 与 PANIC 出现的时机，以及单槽与覆盖式编译掉的保障。

## 起点：扇区表备好，槽尾留着上一轮的记录

咱们跟着判定链进来的时刻，两个槽的扇区表已经备好了，备表的活交给 `boot_read_sectors()`（`boot/bootutil/src/bootutil_misc.c` 第 653 行起），扇区表读失败的时候类型直接置成 NONE、更新不做（`boot/bootutil/src/loader.c` 第 1994 到 2000 行），两槽的兼容性检查过了才轮到判定（`boot/bootutil/src/loader.c` 第 1566 行）。正常的情况下主槽里住着正在服役的旧版，而副槽里躺着一份完整的新镜像，两个槽尾上可能有上一轮留下的标志，也可能全是擦除的状态，标志由谁在什么场景写下的分工归第 39 篇，咱们在本节只管把它们读出来对表。

## 六个换版类型：每次复位要答的六种结果

类型的常量一共六个，摆在 `boot/bootutil/include/bootutil/bootutil_public.h` 的第 53 到 75 行，值是从 1 排到 5 再加一个 0xff 的安排。NONE 的意思是直接启动主槽，`docs/design.md` 第 484 到 506 行的类型定义跟常量摆在同一节，文档里管它叫通常的情况。TEST 的意思是试新版，换到副槽的镜像上跑一次，没有确认命令的话下次启动就退回来了。PERM 的意思是换到新版并且常住，升级方提前确认过才有的结果。REVERT 的意思是回退旧版，上一次试运行没有被确认的话，本轮就把旧镜像换回来了。FAIL 的意思是失败的情况，要运行的镜像验不过。PANIC 的值是 0xff，判定过程本身出了不可恢复的错误才会出现。咱们可以把六个值看成每次复位要给出的答案全集，启动、试新、住新、回旧、验不过、没法定，本篇的任务就是把每个答案在什么字段组合下成立从源码里核出来。

TEST 的注释写明了没有确认命令就在下次启动回退，REVERT 的注释写明了一次确认就把它变回 NONE，两句话指向的都是同一个动作，也就是应用侧的确认，确认本身的动作归第 43 篇展开。另外咱们核到一个口径，保留区里持久化的类型只有 TEST、PERM、REVERT 三个，原因是读状态的代码把比 REVERT 大的值一律归成 NONE（拆法咱们放到下一节），而 FAIL 与 PANIC 是不进保留区的，它们只在判定与分派的过程里存在。design.md 第 473 到 478 行还有一段测试换版防变砖的论述，笔者照原文把它当设计意图看，而不当代码行为写，本篇引到的都是代码里核得到的。

## 判定的输入：槽尾四样字段

判定吃的输入是两个槽的状态，每个槽的状态就是槽尾四样字段的组合，一次读全的函数是 `boot_read_swap_state`（`boot/bootutil/src/bootutil_public.c` 第 242 到 284 行），咱们跟着它的读法走。槽尾的 `magic` 占 16 字节，位置是按区大小减 16 来算的（`boot/bootutil/src/bootutil_misc.h` 第 31 行），全擦除的槽尾算 UNSET，对上了固定图案算 GOOD，对不上的情形算 BAD（`boot/bootutil/src/bootutil_misc.h` 第 19 到 26 行）。咱们从 `magic` 往槽头方向回数，紧挨着的第一个对齐单位是 `image_ok`（`boot/bootutil/src/bootutil_misc.h` 第 34 到 38 行，位置是 `magic` 的偏移减一个对齐单位再向下对齐），往前的一个是 `copy_done`（第 40 到 44 行），再往前的一个是 `swap_info`（`boot/bootutil/src/bootutil_public.c` 第 164 到 168 行，它的偏移是 `copy_done` 再减一个对齐单位），低 4 位装的类型、高 4 位装的镜像号，拆字的宏在 `boot/bootutil/include/bootutil/bootutil_public.h` 第 122 到 123 行。

三个字段的位置各占一个对齐单位，管着镜像被确认没有与搬完没有的记录。读出来的类型值如果比 REVERT 大，或者整个字节还是擦除的状态，读函数的处置是把它归成 NONE、镜像号归零（`boot/bootutil/src/bootutil_public.c` 第 272 到 276 行），上一节说的持久化口径就是从这里来的，FAIL 的值是 5，比 REVERT 的 4 大，所以写进保留区也会被读成 NONE。读的过程里任何一步 flash 读失败就返回 `BOOT_EFLASH`（同一个函数里第 253 到 255、264 到 266、279 到 281 行），错误交给上一级的判定函数处置。四样字段的含义咱们用一句白话收拢，`magic` 是槽尾格式对不对的 16 字节印记，`swap_info` 扛着换到什么类型的字节，`copy_done` 管镜像搬完了没有，`image_ok` 管住进去的镜像被确认过没有（`docs/design.md` 第 641 到 664 行给的字段白话），判定就是拿两个槽各四样字段对表的事。

## 换版表：字段组合翻译成类型

判定要对的表叫 `boot_swap_tables`，位置在 `boot/bootutil/src/bootutil_public.c` 的第 81 到 153 行，表的上面有一段注释（第 96 到 100 行），写明了比对要按顺序逐行来，副槽的行排在前头，副槽的匹配压过主槽。表的行数跟一个编译开关有关，`MCUBOOT_SWAP_USING_OFFSET` 开着的时候多一行（第 106 到 116 行），不开的时候就是笔者贴出来的三行（第 117 到 149 行），本册的默认算法是 scratch，所以正文按三行说。咱们把三行贴出来。

```c
    {
        .magic_primary_slot =       BOOT_MAGIC_ANY,
        .magic_secondary_slot =     BOOT_MAGIC_GOOD,
        .image_ok_primary_slot =    BOOT_FLAG_ANY,
        .image_ok_secondary_slot =  BOOT_FLAG_UNSET,
        .copy_done_primary_slot =   BOOT_FLAG_ANY,
#if defined(MCUBOOT_SWAP_USING_OFFSET)
        .copy_done_secondary_slot = BOOT_FLAG_ANY,
#endif
        .swap_type =                BOOT_SWAP_TYPE_TEST,
    },
    {
        .magic_primary_slot =       BOOT_MAGIC_ANY,
        .magic_secondary_slot =     BOOT_MAGIC_GOOD,
        .image_ok_primary_slot =    BOOT_FLAG_ANY,
        .image_ok_secondary_slot =  BOOT_FLAG_SET,
        .copy_done_primary_slot =   BOOT_FLAG_ANY,
#if defined(MCUBOOT_SWAP_USING_OFFSET)
        .copy_done_secondary_slot = BOOT_FLAG_ANY,
#endif
        .swap_type =                BOOT_SWAP_TYPE_PERM,
    },
    {
        .magic_primary_slot =       BOOT_MAGIC_GOOD,
        .magic_secondary_slot =     BOOT_MAGIC_ANY,
        .image_ok_primary_slot =    BOOT_FLAG_UNSET,
        .image_ok_secondary_slot =  BOOT_FLAG_ANY,
        .copy_done_primary_slot =   BOOT_FLAG_SET,
#if defined(MCUBOOT_SWAP_USING_OFFSET)
        .copy_done_secondary_slot = BOOT_FLAG_ANY,
#endif
        .swap_type =                BOOT_SWAP_TYPE_REVERT,
    },
```

行里的条件咱们按三行分开说，每行都是两槽的 `magic`、两槽的 `image_ok` 加主槽的 `copy_done` 全对上才命中，开了 offset 的支再多比一列副槽的 `copy_done`，命中的行把类型交出去。TEST 行的条件是副槽 `magic` GOOD 且副槽 `image_ok` 没写，副槽里躺着待试的新镜像。PERM 行的条件是副槽 `magic` GOOD 且副槽 `image_ok` 已写，升级方提前确认过了，试的一步省掉了。REVERT 行的条件是主槽 `magic` GOOD、主槽 `copy_done` 已写、主槽 `image_ok` 没写的组合，主槽里的镜像是刚换过来还没确认的。表的收尾有一个数行数的宏 `BOOT_SWAP_TABLES_COUNT`（第 152 到 153 行），判定函数拿它当循环的边界。

design.md 第 744 到 805 行有一张相近的状态表（State I 到 V），其中的 State I 标注着 swap using offset only，对应 offset 支独有的代码行（第 106 到 116 行），State I 到 IV 与代码表的换版条件行是彼此对应的两种写法，State V 没有对应的表行，表外的三种结果各有各的来路，NONE 出在查完表没命中的兜底里，FAIL 出在验镜像的失败里，PANIC 出在读状态的错误里，咱们按代码表说。行里的 `BOOT_MAGIC_ANY` 与 `BOOT_FLAG_ANY` 是通配值（`boot/bootutil/include/bootutil/bootutil_public.h` 第 93 到 105 行），magic 的通配怎么算匹配由 `boot_magic_compatible_check()` 定（`boot/bootutil/src/bootutil_public.c` 第 181 到 194 行），ANY 的情形算恒真、NOTGOOD 的情形算不等于 GOOD、其余的情形严格相等，flag 的通配比对直接写在判定函数的条件里，咱们到那里接着看。

## boot_swap_type_multi：读状态、对表、报类型

对表的函数是 `boot_swap_type_multi`（`boot/bootutil/src/bootutil_public.c` 第 424 到 492 行），它是无条件编译的，咱们跟着它的开头走，主槽的状态由可替换的钩子读一遍（第 433 到 439 行），钩子不管的时候落回普通读法，主槽读失败的出口是 PANIC（第 440 到 442 行）。副槽的读法有一个宽的出口，打不开（`BOOT_EFLASH`）的情形不算错误，函数打一条副槽不可达、按空处理的日志，副槽的五个状态字段清成空值再对表（第 446 到 453 行），第五个字段是从 `swap_info` 高 4 位拆出来的镜像号 `image_num`，槽尾没有给它的独立格子，参与判定的四样之外它只是跟着清零，副槽缺失的构建就这样自然落到 NONE，副槽的其他错误照样返回 PANIC（第 454 到 456 行）。

```c
    for (i = 0; i < BOOT_SWAP_TABLES_COUNT; i++) {
        table = boot_swap_tables + i;

        if (boot_magic_compatible_check(table->magic_primary_slot,
                                        primary_slot.magic) &&
            boot_magic_compatible_check(table->magic_secondary_slot,
                                        secondary_slot.magic) &&
            (table->image_ok_primary_slot == BOOT_FLAG_ANY   ||
                table->image_ok_primary_slot == primary_slot.image_ok) &&
            (table->image_ok_secondary_slot == BOOT_FLAG_ANY ||
                table->image_ok_secondary_slot == secondary_slot.image_ok) &&
            (table->copy_done_primary_slot == BOOT_FLAG_ANY  ||
                table->copy_done_primary_slot == primary_slot.copy_done)
#if defined(MCUBOOT_SWAP_USING_OFFSET)
            && (table->copy_done_secondary_slot == BOOT_FLAG_ANY  ||
                table->copy_done_secondary_slot == secondary_slot.copy_done)
#endif
            ) {
            BOOT_LOG_INF("Image index: %d, Swap type: %s", image_index,
                         table->swap_type == BOOT_SWAP_TYPE_TEST   ? "test"   :
                         table->swap_type == BOOT_SWAP_TYPE_PERM   ? "perm"   :
                         table->swap_type == BOOT_SWAP_TYPE_REVERT ? "revert" :
                         "BUG; can't happen");
            if (table->swap_type != BOOT_SWAP_TYPE_TEST &&
                    table->swap_type != BOOT_SWAP_TYPE_PERM &&
                    table->swap_type != BOOT_SWAP_TYPE_REVERT) {
                return BOOT_SWAP_TYPE_PANIC;
            }
            return table->swap_type;
        }
    }

    BOOT_LOG_INF("Image index: %d, Swap type: none", image_index);
    return BOOT_SWAP_TYPE_NONE;
}
```

咱们跟着循环体看比对，magic 的比对交给兼容检查，flag 的通配比对直接写在条件里（第 465 到 470 行），全部条件对上的行命中，命中的类型按代码表的结构只可能是 TEST、PERM、REVERT，落到别的值的情形返回 PANIC（第 481 到 485 行），日志里对应着 BUG 字样的那个分支（第 480 行）。一行都没命中的时候返回 NONE（第 490 到 491 行），所以不换版的答案不在表里，出在查完表以后的兜底里。咱们把分界看清了，函数不搬数据、而只读状态出类型，判出来的结果归调用方决定后头搬不搬。

同一个文件里还有一个不带参数的包装函数 `boot_swap_type()`（第 665 到 673 行），它的注释自述启动器自己不用，它是给 mcumgr 一类外部升级工具用的 API，函数体里只有返回 `boot_swap_type_multi(0)` 的一句，启动时的判定并不经过它，咱们按代码如实交底。design.md 第 504 到 506 行给判定收了一句总括，说类型是启动结果的高层表示，后面几节讲怎么从 flash 的位级内容把它定出来，咱们核到的函数与表正是它说的那两样。

## 入口校验与类型分派

咱们回到 `boot/bootutil/src/loader.c` 看判定被谁调用，判定的入口函数是 `boot_validated_swap_type`（第 761 到 784 行），让本节代码生效的守卫在第 752 行，条件是非 direct-xip 且非 ram-load 的组合，覆盖式的构建也在内。咱们把函数贴出来，函数名里成串的 `FIH_` 前缀是 MCUboot 的故障注入加固机制，它给关键的判断加上防篡改的重复检查，细节咱们留到失败场景那一段再补。

```c
static int
boot_validated_swap_type(struct boot_loader_state *state,
                         struct boot_status *bs)
{
    int swap_type;
    FIH_DECLARE(fih_rc, FIH_FAILURE);

    swap_type = boot_swap_type_multi(BOOT_CURR_IMG(state));
    if (BOOT_IS_UPGRADE(swap_type)) {
        /* Boot loader wants to switch to the secondary slot.
         * Ensure image is valid.
         */
        FIH_CALL(boot_validate_slot, fih_rc, state, BOOT_SLOT_SECONDARY, bs, swap_type);
        if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
            if (FIH_EQ(fih_rc, FIH_NO_BOOTABLE_IMAGE)) {
                swap_type = BOOT_SWAP_TYPE_NONE;
            } else {
                swap_type = BOOT_SWAP_TYPE_FAIL;
            }
        }
    }

    return swap_type;
}
```

类型属于 TEST、PERM、REVERT 三种要动槽的（判据宏 `BOOT_IS_UPGRADE` 在 `boot/bootutil/src/bootutil_priv.h` 第 582 到 585 行），函数才去验副槽的镜像，验不出可启动镜像的话类型落 NONE，其余的失败值落 FAIL（第 773 到 780 行），两条岔路的实况咱们放到失败场景里展开。

判定的结果还要过一道续做的分岔，咱们在 `boot_prepare_image_for_update()` 里找有没有中断的换版（第 1602 到 1663 行），查到了就续做，覆盖式的构建里没有交换状态，所以续做被断言挡住（第 1611 到 1615 行），续做完成的时候类型归 NONE。没查到中断的话才看 `bs->swap_type`，空的话走上一节的表（第 1654 行），非空的值说明续做刚起步、类型已知，类型是验完副槽以后照值取的（第 1655 到 1662 行），咱们顺着这一道分岔就能看到续做与初判的汇合。

定好的类型交给 `context_boot_go()` 的分派开关（第 2068 行起），NONE 的分支直接跳过换版，TEST 与 PERM 的分支走防降级检查，防的是换到比现行版本还旧的镜像，没过的降成 NONE（第 2075 到 2079 行），防降级的细节归第 44 篇，三种升级类型的分支都会调 `boot_perform_update()` 去搬（第 2087 行），搬动失败且没置 PANIC 的话不启动，留下的现场在保留区里等下次启动的续做（第 2089 到 2097 行），FAIL 与兜底的分支咱们贴出来。

```c
        case BOOT_SWAP_TYPE_FAIL:
            /* The image in secondary slot was invalid and is now erased. Ensure
             * we don't try to boot into it again on the next reboot. Do this by
             * pretending we just reverted back to primary slot.
             */
#ifndef MCUBOOT_OVERWRITE_ONLY
            /* image_ok needs to be explicitly set to avoid a new revert. */
            rc = swap_set_image_ok(BOOT_CURR_IMG(state));
            if (rc != 0) {
                BOOT_SWAP_TYPE(state) = BOOT_SWAP_TYPE_PANIC;
            }
#endif /* !MCUBOOT_OVERWRITE_ONLY */
            break;

        default:
            BOOT_SWAP_TYPE(state) = BOOT_SWAP_TYPE_PANIC;
        }
```

FAIL 的分支咱们细看，它把主槽的 `image_ok` 补写上（第 2100 到 2111 行），写这个标志是为了防反复无效的尝试，覆盖式的构建里这一步编译掉，写标志的函数 `swap_set_image_ok()` 是幂等的（`boot/bootutil/src/swap_misc.c` 第 243 到 269 行），已经是 SET 的话就不再写（判断落在第 262 到 264 行）。其余的值进 default 臂，被置成 PANIC 以后就进了死循环（第 2114 到 2124 行），而启动是不会发生的。

两处出入是设计文档跟代码对不上的地方，咱们照实记下。design.md 第 811 到 812 行的话是 FAIL 或 PANIC 时 MCUboot 挂住不启动，代码里的实况是 FAIL 补写标志以后继续走主槽的重验并启动，而只有 PANIC 进死循环。design.md 第 815 到 822 行的 State V 注里还有副槽验不过按 State IV 处理外加把主槽标 OK 的说法，代码里的实况是副槽验证失败统一转成 `FIH_NO_BOOTABLE_IMAGE`（第 692 行）、类型落 NONE（第 776 行），本篇的两处都以代码为准。

搬动的活归 `boot_perform_update()` 管，咱们看它函数的顶部按策略选搬法（第 1338 到 1354 行），覆盖式的分支调 `boot_copy_image()`，其余的策略调 `boot_swap_image()`，搬完的收尾写标志（第 1359 到 1397 行），REVERT 与 PERM 的收尾补写 `image_ok`，注释自述为的是避免再来一次回退（第 1360 到 1361 行），升级类的类型补写 `copy_done`，这些收尾的代码整段包在 `#ifndef MCUBOOT_OVERWRITE_ONLY` 里，覆盖式的构建一样不写。保障的差别到这里就显形了，换版式的每一步都往保留区写痕迹（`swap_info`、进度格、`copy_done`、`image_ok`），掉电了能续，换错了能回，而覆盖式没有交换状态，判定完直接把副槽的内容盖到主槽，`copy_done` 与 `swap_info` 是它不写的两样，断点续做与试完回退的保障都不存在，design.md 第 400 到 404 行的自述是覆盖式实现上简单得多，代价就是换版式的保障没了。

## 续做时类型从保留区里来

咱们往前追一步，判定定下的类型会被写进保留区，换版起步的时候 `swap_status_init()` 把它写进去（`boot/bootutil/src/swap_misc.c` 第 132 到 137 行），scratch 换版每走完一个扇区分块、把保留区抄回主槽的时候再抄一次类型（`boot/bootutil/src/swap_scratch.c` 第 939 到 945 行），合成的动作由 `boot_write_swap_info()` 完成（`boot/bootutil/src/bootutil_public.c` 第 407 到 422 行），写出去的类型与镜像号占一个字节。掉电以后的读回咱们贴出来（`boot/bootutil/src/swap_misc.c` 第 204 到 224 行）。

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

咱们看掉电重启后的读回，`swap_read_status()`（`boot/bootutil/src/swap_misc.c` 第 171 到 224 行）的活是把进度从保留区读回，`swap_info` 的低 4 位被剥出来当 `bs->swap_type`（第 218 到 219 行），`swap_info` 还是擦除态的话就当 NONE（第 213 到 216 行），进度来源的分派在它前面（第 179 到 200 行），scratch 还是主槽的挑法第 40 篇讲过。design.md 第 825 到 831 行的 Resumed swaps 一节跟这段对应，续做的场景用不上状态表，类型是直接从 `swap_info` 拿的。叫法上咱们跟第 42 篇分好工，查表的过程叫判定，掉电后的断点恢复叫续做，判定的事归本篇讲，读进度的细节归第 42 篇，有了持久化的类型，续做就不会把测试换版误续成永久换版了。

## 单槽与覆盖式：编译期裁掉的东西

槽数的单选、策略的互斥与默认 scratch 的兜底都摆在 `boot/bootutil/src/bootutil_priv.h`（第 100 到 130 行），咱们贴开头的一段（第 100 到 115 行）。

```c
/** Number of image slots in flash; currently limited to two. */
#if defined(MCUBOOT_SINGLE_APPLICATION_SLOT) || defined(MCUBOOT_SINGLE_APPLICATION_SLOT_RAM_LOAD)
#define BOOT_NUM_SLOTS                  1
#else
#define BOOT_NUM_SLOTS                  2
#endif

#if (defined(MCUBOOT_OVERWRITE_ONLY) + \
     defined(MCUBOOT_SWAP_USING_MOVE) + \
     defined(MCUBOOT_SWAP_USING_OFFSET) + \
     defined(MCUBOOT_DIRECT_XIP) + \
     defined(MCUBOOT_RAM_LOAD) + \
     defined(MCUBOOT_FIRMWARE_LOADER) + \
     defined(MCUBOOT_SWAP_USING_SCRATCH)) > 1
#error "Please enable only one of MCUBOOT_OVERWRITE_ONLY, MCUBOOT_SWAP_USING_MOVE, MCUBOOT_SWAP_USING_OFFSET, MCUBOOT_DIRECT_XIP, MCUBOOT_RAM_LOAD or MCUBOOT_FIRMWARE_LOADER"
#endif
```

咱们看编译期的单选，七个策略宏至多定义一个（第 107 到 115 行的检查），定义了两个以上的构建直接编译不过，一个都不定义的话 scratch 自动顶上（第 122 到 130 行），它的交底在第 40 篇，单槽的宏把槽数压成 1（第 101 到 105 行）。

单槽的裁剪还不止槽数，保留区的交换状态字段算成 0（`boot/bootutil/src/bootutil_area.c` 第 74 到 78 行），注释的话是单槽模式没有交换状态字段，双槽的 flash 区打开函数整个编译掉（`boot/bootutil/src/bootutil_loader.c` 第 304 行与第 376 行的守卫），`swap_misc.c` 的三个函数也只在三种换版策略下存在（第 34 行与第 271 行的守卫），覆盖式与单槽的构建里整个文件编译掉，direct-xip 与 ram-load 的构建也一样。Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面，它那一侧的映射咱们也核到了，`CONFIG_BOOT_UPGRADE_ONLY` 的映射是覆盖式加快速覆盖（`boot/zephyr/include/mcuboot_config/mcuboot_config.h` 第 82 到 85 行），`CONFIG_SINGLE_APPLICATION_SLOT` 的映射是单槽加单镜像（第 87 到 89 行），这些开关的挑选由 Kconfig 这套配置系统来定，选择项的本体在 Zephyr 的树里、MCUboot 仓核不到，咱们的引文来自映射头。

保障的差别是编译期就定下来的，单槽的模式物理上只有主槽，新镜像能走的只有盖进去的路，回退也就没了落点，因为副槽在单槽的构建里不存在，双槽加换版策略的组合才有 TEST、REVERT 的试错机制，构建时选好了就不能换。还有一处咱们照实交代，单槽宏单独使用、不同时配覆盖式的时候走哪支启动代码，咱们在 MCUboot 仓核不到，搭配的强制关系归移植层的配置，单槽的启动路径咱们不展开，只讲配置层的差异与覆盖式的代码事实。

## 失败场景：读不出来、判不下去与验不过的时候

副槽读不出来的场景咱们过一遍，触发条件是副槽的 flash 区打不开（`flash_area_open` 失败返回 `BOOT_EFLASH`），典型的原因是布局里没配副槽或者读副槽出错，第 446 到 453 行的处置是清空五个状态字段再对表，日志里打了副槽不可达、按空处理的一句话，对表的结果落在 NONE，主槽就直接启动了，副槽的缺失不算错误。

状态读出错误的场景是另一类，咱们看它的两处出口，主槽读失败或者副槽读出的错误码不是 `BOOT_EFLASH` 的话，`boot_swap_type_multi` 给出的类型是 PANIC（第 440 到 442 行与第 454 到 456 行），类型进了分派开关的 default 臂，置成 PANIC 以后就进了死循环（第 2114 到 2124 行），结果呢，设备停在一个可解释的失败态上，哪个镜像都启动不了了。

验不过的场景咱们分两路看，表判出升级类的类型而副槽镜像验不过的话，失败的两路都落在 `boot_validate_slot` 里（第 773 到 780 行），返回 `FIH_NO_BOOTABLE_IMAGE` 的时候类型落 NONE，本快照里的副槽验签失败就落在这一路，它的转换是统一的、把所有验证失败都转成 `FIH_NO_BOOTABLE_IMAGE`（第 681 到 694 行），顺手的一步是用 `boot_scramble_slot()` 把副槽抹掉（第 686 到 691 行），注释自述防反复无效尝试的动机，结果是副槽已空、启动落在主槽。另一路是别的失败值落 FAIL，本快照核到的具体触发是 offset 支读副槽失败的初值 `FIH_FAILURE`（第 637 到 639 行的 `FIH_RET(fih_rc)`），FAIL 臂补写主槽的 `image_ok` 以后继续走主槽验证并启动。FAIL 的完整触发面笔者没有核到底，开了故障注入加固的时候，`FIH_CALL` 的防篡改失败算不算另一来源，咱们没核，条件咱们限定在本提交核到的路径里说，穷举的话不说。

## 终点、交接与证据

开头答应的终点咱们现在收回来，判定链走完的标志是类型落定、换版做完、收尾标志补写齐，`BOOT_SWAP_TYPE(state)` 有了定值，`context_boot_go()` 接下来的路是逐镜像的重验与启动选择（第 2127 行起），读进度续做的路从 `swap_read_status()` 分出去、细节归第 42 篇。

改动的清单咱们报一下，判定本身是不改任何字节的，判定函数是纯读的，真正动 flash 的分两处，换版本体按选好的策略搬，搬法的讲解在第 40 篇，续做的路归第 42 篇，收尾的补写落 `swap_info`、`copy_done`、`image_ok`，三样在覆盖式的构建里都不写。

证据的话咱们按实说，本篇只看了源码，构建是没有做过的，QEMU 与真正的开发板上也没有跑过，引文与行号都是对着提交 `e78d55046bc3` 现取的，写完以后的抽查又有三处。没核到位的事咱们列过几处了，FAIL 的完整触发面、Kconfig 的选择项、单槽与覆盖式的搭配关系，前文都照实交了底，这里就不再重列了。

本篇把类型怎么判讲完了，掉电重启以后怎么读回进度、从断点接着做的活归编八的第四篇也就是[更新到一半掉电，从哪里读出进度并判断下一步](42-resuming-after-power-loss.md)的那一篇里，咱们到那里接着看。
