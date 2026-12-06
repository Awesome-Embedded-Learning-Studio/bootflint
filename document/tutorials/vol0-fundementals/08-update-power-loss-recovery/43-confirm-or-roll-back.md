---
title: "43 · 试启动之后谁确认成功，新版卡住时怎么回到旧版"
description: "跟着 MCUboot 读每次复位都跑的换版类型判定与回退的执行链，看没人确认的新版怎么被换出主槽、确认接口的那一笔写在哪里，读完就能说出试新版为什么任何一刻掉电都收得回来。"
chapter: 8
order: 43
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - confirm
  - revert
  - trailer
---

# 试启动之后谁确认成功，新版卡住时怎么回到旧版

本篇是编八的第五篇。上一篇收在换版进度读回、断点接着搬的时刻，续做把中断的换版做完靠的就是那一路，读进度与续做的经过在[更新到一半掉电，从哪里读出进度并判断下一步](42-resuming-after-power-loss.md)的那一篇里，咱们不再重复。换版做完以后的确认归谁管，其实是本篇要答的问题，没人确认的话下一次复位就把旧版换回来，本篇就把判定、回退的执行与确认的落笔一路读完。

本篇假设咱们会 C 的基本语法，编八的前几篇咱们读过最好，槽尾、换版类型与续做的叫法都从那里来，没读过的话也不要紧，用到的地方咱们会指回去。MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，而底下要配一个移植层）咱们读它提交 `e78d55046bc3` 的工作副本，正文里的行号全都对着这个提交，行号是笔者用带行号的 `nl -ba` 现取的，提交不动所以行号也不会漂。

主配置咱们跟前三篇用同一处交底，默认的 scratch 换版算法在七个策略宏全不定义的时候自动启用（`boot/bootutil/src/bootutil_priv.h` 第 122 到 130 行），回退的执行与收尾的补写在非覆盖式的构建里生效（`boot/bootutil/src/loader.c` 第 1359 行与第 2105 行的守卫），覆盖式的构建没有换版状态，所以回退也就不适用，direct-xip 与 ram-load 各有自己的回退机制（`docs/design.md` 第 508 到 511 行），两样的边界咱们不展开。本篇的路线从槽尾四样字段的读回出发，中间经过判定表的核对、判定函数的对表、主循环（`context_boot_go()` 的类型分派循环）的分派与收尾的补写，到应用侧确认接口的落笔为止，读完咱们就能说出没人确认的新版为什么会被换回去、确认的落笔写在哪一行。

## 起点：槽尾的四样字段从哪里读回来

进入判定以前的状态咱们摆一摆，上一次启动留下的是两个槽槽尾的标志区状态，MCUboot 管这一小段的叫法是 trailer，它就是前几篇说的槽尾保留区，后文的进度区与进度条目也都落在这里，四样字段是判定要吃的输入，`magic` 的活是当槽尾格式的印记，`swap_info` 里装着换版类型与镜像号的字节，`copy_done` 的记录管复制做完没有，`image_ok` 的记录管被确认过没有。

读的动作咱们跟着 `boot_read_swap_state` 走（`boot/bootutil/src/bootutil_public.c` 第 242 到 284 行），四个字段各占各的位置，`magic` 的判读看字节是不是全擦除（第 251 到 260 行），全擦除的话算 UNSET，`swap_info` 的剥取把类型与镜像号分开（第 262 到 276 行），擦除态或者类型值越界的都归成 NONE，`copy_done` 的读取在第 278 到 281 行而 `image_ok` 的位置在第 283 行，读的过程里任何一步 flash 读失败就返回 `BOOT_EFLASH`（第 253 到 255、264 到 266、278 到 281 行），按区号读的包装 `boot_read_swap_state_by_id()` 在第 287 到 299 行，下一节的判定表拿读回来的这几样对表。

## 判定表：整张贴出来看四行的分工

判定要对的表叫 `boot_swap_tables`，咱们把它整张贴出来（`boot/bootutil/src/bootutil_public.c` 第 105 到 150 行），字段的定义与表的顺序注释摆在表的前头（第 81 到 104 行），表顺序的讲究在注释里交代了（第 94 到 100 行），副槽的行排在前头、须按序匹配，表的行数跟一个编译开关有关，`MCUBOOT_SWAP_USING_OFFSET` 开着的时候四行，不开的时候三行，本册的默认构建不开 offset，所以正文按实际生效的行数讲，咱们连守卫一起照原样贴。

```c
static const struct boot_swap_table boot_swap_tables[] = {
#if defined(MCUBOOT_SWAP_USING_OFFSET)
    {
        .magic_primary_slot =       BOOT_MAGIC_ANY,
        .magic_secondary_slot =     BOOT_MAGIC_GOOD,
        .image_ok_primary_slot =    BOOT_FLAG_ANY,
        .image_ok_secondary_slot =  BOOT_FLAG_UNSET,
        .copy_done_primary_slot =   BOOT_FLAG_ANY,
        .copy_done_secondary_slot = BOOT_FLAG_SET,
        .swap_type =                BOOT_SWAP_TYPE_REVERT,
    },
#endif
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
```

上半块里有偏移的那一行（第 106 到 116 行），咱们默认的构建不定义 `MCUBOOT_SWAP_USING_OFFSET`，所以它不参与编译，剩下的三行里试新版的判定行打头（第 117 到 127 行），条件的写法是副槽 `magic` GOOD 加副槽 `image_ok` UNSET，写下这个组合的活归第 39 篇，下半块咱们贴换到新版本并转正式与回退旧版的判定行。

```c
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
};
```

下半块的两行咱们分开讲，换到新版本并转正式的判定行看副槽 `image_ok` SET（第 128 到 138 行），属于升级方提前确认过的结果，回退旧版的判定行看主槽 `magic` GOOD、主槽 `image_ok` UNSET、主槽 `copy_done` SET 的组合（第 139 到 149 行），试新版跑过了而没人确认的现场就是它，一行都不中的话表就没有活派，类型的答案出在判定函数的返回上。

取值的写法咱们在第 41 篇交代过了，ANY 与 NOTGOOD 的匹配走 `boot_magic_compatible_check()`（`boot/bootutil/src/bootutil_public.c` 第 181 到 194 行），ANY 恒真而 NOTGOOD 算不等于 GOOD，取值的定义集中在 `bootutil_public.h` 里（第 93 到 97 行与第 102 到 104 行），咱们碰到的时候就照着核对。

## boot_swap_type_multi：每次复位都把表对一遍

对表的函数是 `boot_swap_type_multi`（`boot/bootutil/src/bootutil_public.c` 第 424 到 492 行），它在每次启动的时候都执行，调用的通道交给 `boot_validated_swap_type()`（`boot/bootutil/src/loader.c` 第 1654 行），咱们跟着它的开头走，主槽的状态由可替换的钩子读一遍（第 433 到 434 行），主槽读失败的出口是 PANIC（第 440 到 442 行），副槽的读法有一个宽的出口，打不开（`BOOT_EFLASH`）的情形不算错误，各字段按 UNSET 填了再对表（第 446 到 453 行），其余的错误照样返回 PANIC（第 454 到 456 行）。

对表的部分在第 458 到 487 行，全部条件对上的行命中，命中了就打一条日志（第 476 到 480 行）并把该行的类型返回，命中行的类型若不是 TEST、PERM、REVERT 三者之一就按 PANIC 兜底（第 481 到 485 行），一行都不中的话打 `Swap type: none` 的日志并返回 NONE（第 490 到 492 行），不换版的答案就这么定了。函数的行为咱们用一句白话收拢，它不搬数据而只读状态出类型，应用跑着的这版要是没确认，表就答出 REVERT 的结果，答案交给调用方而由后头的分派决定搬不搬。

## 分派与执行：回退与试新版共用同一条搬动路

分派的顺序咱们从读进度捋起，`swap_read_status()` 的活是把进度与类型读回（`boot/bootutil/src/loader.c` 第 1570 行），而读进度的细节归第 42 篇讲过了，进度是复位初值的话说明没有中断现场，判断的活交给 `boot_status_is_reset()`（第 423 到 434 行），类型是 NONE 的时候就走判定，调用的通道交给 `boot_validated_swap_type()`（第 1654 行），它再去调前面讲过的判定函数（调用行在 `loader.c` 的第 768 行），判出升级类的类型还要验副槽的镜像，验不过的话按情形给 NONE 或者 FAIL（第 769 到 780 行），`bs->swap_type` 不是 NONE 的话，验证完了就照原值沿用（第 1655 到 1663 行）。`bs` 是装断点与类型的续做状态结构体，断点与类型都装在它的身上。

进度不是复位初值的话就是中断现场，`loader.c` 第 1605 到 1626 行的续做分岔把活交给 `boot_complete_partial_swap()`，咱们跟着它走，读回与续做的细节归第 42 篇。类型定好了以后主循环按类型执行（第 2068 到 2098 行），TEST 与 PERM 过了防降级检查以后落到与 REVERT 同一个分支（第 2072 到 2081 行），检查本身的代码在第 2075 到 2079 行，防降级的细节归第 44 篇，REVERT 的分支咱们照原样贴出来。

```c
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

分支的活咱们念一遍，移植层的钩子（留给移植层接管的调用点）`boot_perform_update_hook` 放行的话，主循环在第 2087 行的调用落进 `boot_perform_update()`，对调本体的调用在它内部的第 1350 行进 `boot_swap_image()`，接下来的对调由 `swap_run()` 做完，函数的本体在 `boot/bootutil/src/swap_scratch.c` 里，调用点在 `loader.c` 的第 1303 行，REVERT 与 TEST 其实共用同一个执行入口，差别只在哪份内容最终留在了主槽，执行失败而类型不是 PANIC 的话不启动，注释自己交代了升级在下次复位续做或者重试（第 2089 到 2096 行的注释），宏 `BOOT_IS_UPGRADE` 的定义把三种升级类型都算成升级（`boot/bootutil/src/bootutil_priv.h` 第 582 到 585 行）。

## 收尾与中断：image_ok 的补写与开局的两笔

收尾的补写咱们贴第一段原文（`boot/bootutil/src/loader.c` 第 1359 到 1370 行），它整段包在 `#ifndef MCUBOOT_OVERWRITE_ONLY` 的守卫里，干净换版做完以后的补写就是它。

```c
#ifndef MCUBOOT_OVERWRITE_ONLY
    /* The following state needs image_ok be explicitly set after the
     * swap was finished to avoid a new revert.
     */
    swap_type = BOOT_SWAP_TYPE(state);
    if (swap_type == BOOT_SWAP_TYPE_REVERT ||
            swap_type == BOOT_SWAP_TYPE_PERM) {
        rc = swap_set_image_ok(BOOT_CURR_IMG(state));
        if (rc != 0) {
            BOOT_SWAP_TYPE(state) = swap_type = BOOT_SWAP_TYPE_PANIC;
        }
    }
```

引文的意思咱们讲掉，注释自己交代了原因，不补写的话会再触发一次回退，类型是 REVERT 或者 PERM 的话就查 `image_ok`，没写的话补上，补写的活交给 `swap_set_image_ok()`（`boot/bootutil/src/swap_misc.c` 第 243 到 269 行），回退的场景里主槽已经回到旧版了，这次补写保证了旧版下次启动不再命中判 REVERT 的行，原文咱们分两块贴出来。

```c
int
swap_set_image_ok(uint8_t image_index)
{
    const struct flash_area *fap;
    struct boot_swap_state state;
    int rc;

    rc = flash_area_open(FLASH_AREA_IMAGE_PRIMARY(image_index),
            &fap);
    if (rc != 0) {
        return BOOT_EFLASH;
    }

    rc = boot_read_swap_state(fap, &state);
```

上半块咱们念到函数头、开区与读状态，下半块接着看失败出口与写标志的部分。

```c
    if (rc != 0) {
        rc = BOOT_EFLASH;
        goto out;
    }

    if (state.image_ok == BOOT_FLAG_UNSET) {
        rc = boot_write_image_ok(fap);
    }

out:
    flash_area_close(fap);
    return rc;
}
```

下半块的出口咱们数完，开区或者读状态失败的话返回 `BOOT_EFLASH`（第 252 到 259 行的出口），`image_ok` 已经写过就不动了（第 262 到 264 行的判断），补写失败的话 `boot_perform_update()` 把类型改判 PANIC（第 1368 行），后果咱们到失败现场的段落里讲，还有一处补写摆在 FAIL 的分支里（第 2100 到 2112 行），副槽镜像验不过、已被擦掉的话也补一次 `image_ok`，免得无谓的回退再来一次。

中断的回退为什么能续，咱们去开局写下的记录里找答案，`swap_status_init()` 初始化新的进度区（`boot/bootutil/src/swap_misc.c` 第 108 到 111 行是函数头），关键段咱们照原样贴出来（第 132 到 144 行）。

```c
    if (bs->swap_type != BOOT_SWAP_TYPE_NONE) {
        rc = boot_write_swap_info(fap, bs->swap_type, image_index);
        if (rc != 0) {
            return rc;
        }
    }

    if (swap_state.image_ok == BOOT_FLAG_SET) {
        rc = boot_write_image_ok(fap);
        if (rc != 0) {
            return rc;
        }
    }
```

这两笔的意思咱们讲清，类型不是 NONE 的话第一笔把本次换版类型写进 `swap_info`（第 132 到 137 行），REVERT 的标记从这里进 flash，第二笔做的是把副槽的 `image_ok` 继承过来（第 139 到 144 行），副槽的状态在第 126 到 130 行读过，回退搬到一半再掉电的话，重启以后按第 42 篇的主路径读回进度，剥出来的类型仍是 REVERT，续做继续朝回退的方向收尾（`loader.c` 第 1605 行的判断与第 1620 行的续做），而类型的沿用落在第 1424 行。

## 应用侧确认：确认的落笔写在哪一行

确认的接口咱们贴原文（`boot/bootutil/src/bootutil_public.c` 第 734 到 751 行），应用跑在主槽而自检通过了就调它，调用的名字是 `boot_set_confirmed_multi()`。

```c
int
boot_set_confirmed_multi(int image_index)
{
    const struct flash_area *fap = NULL;
    int rc;

    rc = flash_area_open(FLASH_AREA_IMAGE_PRIMARY(image_index), &fap);
    if (rc != 0) {
        BOOT_LOG_DBG("boot_set_confirmed_multi: error %d opening image %d",
                     rc, image_index);
        return BOOT_EFLASH;
    }

    rc = boot_set_next(fap, true, true);

    flash_area_close(fap);
    return rc;
}
```

接口的活咱们讲掉，打开主槽的区以后以 `active=true, confirm=true` 调 `boot_set_next()`（第 747 行），active 的情况下 confirm 被强制置真（第 532 到 534 行），`magic` GOOD 而 `image_ok` UNSET 的时候就写 `image_ok`（第 542 到 553 行），第 550 行的写入就是确认的全部落笔，跟判定表里判 REVERT 的行查的正是同一个字段，注释自己交代了故意不查 `copy_done`，编程器整片刷进来的镜像由此得到照顾，单镜像的包装叫 `boot_set_confirmed()`（第 761 到 765 行）。

底层写标志的 `boot_write_image_ok()` 落笔在 trailer 的 `image_ok` 位上（`bootutil_public.c` 第 384 到 394 行），主路变体说的是默认构建编译的一版，守卫咱们也交代（第 506 行与第 662 到 663 行的 `#if`），revert 库（`MCUBOOT_BOOTUTIL_LIB_FOR_REVERT` 定义的带回退支持库）与 direct-xip 库各自带各自的变体，确认调用失败的一面咱们数一下，开区失败的话返回 `BOOT_EFLASH`（第 740 到 745 行），读状态失败的话原样上抛（第 536 到 539 行），`magic` BAD 的时候 active 侧返回 `BOOT_EBADVECT`（第 576 到 583 行），非 active 的调用走调度新镜像的路，写的是 TEST 或者 PERM 的标记，归第 39 篇的口径。

## 失败场景：卡住、掉电与补写失败

最常见的一路咱们摆出来，试新版做完了而应用在确认以前崩了或者被复位，主槽的状态留在 `magic` GOOD、`copy_done` SET、`image_ok` UNSET 的组合里，判定函数对表命中 REVERT 的行（第 139 到 149 行），`boot_validated_swap_type()` 放行而回退旧版也算升级所以副槽要验（第 768 到 780 行），主循环的 REVERT 分支执行换版（第 2081 到 2098 行），两槽对调以后旧版回到了主槽，补写的活由 `swap_set_image_ok()` 接手（第 1366 行），然后旧版就启动起来了，下次复位的时候表里三行都不中而类型归 NONE。

应用侧的失败咱们并进同一个现场里看，确认调用因主槽区打不开而返回 `BOOT_EFLASH`（第 740 到 745 行），等于 `image_ok` 没落笔而走的也是回退的路。

回退搬到一半再掉电的情形咱们接着看，REVERT 执行到一半而供电中断的话，进度区里已经写下了 REVERT 的类型与进度条目，也就是开局写下的那两笔，重启以后第 42 篇的主路径把进度读回来，`boot_status_is_reset()` 为假而落进续做分岔（`loader.c` 第 1605 到 1626 行的判断与调用），分岔的活交给 `boot_complete_partial_swap()`，剥出来的 `bs->swap_type` 仍是 REVERT（第 1419 到 1424 行），剩下的分块按回退的方向续做，收尾的补写照样落到 `image_ok` 上（第 1429 到 1435 行），再掉电的话就回到这段现场的开头。

笔者把补写失败的情形摆在最后讲，换版或者续做完成以后的 `swap_set_image_ok()` 写坏了，flash 的异常是常见的由头，改判的落笔在 `boot_perform_update()` 里（第 1366 到 1369 行），主循环判到 PANIC 就打 `panic!` 并进 `FIH_PANIC` 的死循环（第 2114 到 2124 行），续做的路径里同款的死循环停在 `boot_complete_partial_swap()` 里（`loader.c` 第 1443 到 1449 行），设备就停在一个可解释的失败态上了。

## 终点、交接与证据

终点咱们摆成两个出口来讲，新版被确认的出口里 `image_ok` 落了笔（第 550 行），下次启动的时候类型归 NONE，新版没被确认的出口里 REVERT 执行完而主槽回到旧版、`image_ok` 补写完成，执行的行号在第 2081 到 2098 行而收尾的行号在第 1359 到 1370 行，交接的清单咱们列在下面。

- 接到上一轮启动留下的 trailer 状态，主槽的 `magic`、`copy_done`、`image_ok` 三样加 `swap_info` 里的类型都在里面，读回的代码在 `bootutil_public.c` 的第 242 到 284 行，中断的现场另带进度条目一起交过来，读回归第 42 篇的主路径。
- 改掉的有内存里的类型定值 `BOOT_SWAP_TYPE(state)`（`boot/bootutil/src/bootutil_priv.h` 第 579 行），REVERT 或者 TEST 执行以后两槽的内容对调，`image_ok` 的补写落在 `swap_misc.c` 的第 263 行与 `loader.c` 的第 1366 行，PERM 场景的安全计数器更新归第 44 篇的口径（`loader.c` 第 1372 到 1389 行）。
- 稳定的状态留了下来，主槽里的旧版加写好的 `image_ok` 而类型归 NONE，确认接口 `boot_set_confirmed_multi()` 留给应用自检通过了以后调用，收尾以前再掉电的话，留下的就是带 REVERT 标记的中断现场，续做的活第 42 篇接手。

证据的话咱们按实说，本篇只看了源码，构建咱们没有做过，QEMU 与真正的开发板上也没有观察过，引文与行号都取自提交 `e78d55046bc3` 的现场，写完以后的抽查又有三处对上了原文。没核到的事咱们也交底，移植层里确认的包装名咱们没有核到，本篇的接口名只落在 `boot_set_confirmed()` 上，移植层的包装待验证，`swap_run()` 内部对方向的处理没有逐行核，本篇核到的只是共用执行入口的层，循环的细节归第 42 篇的口径，应用怎么拿到确认调用的时机不在本库的范围里，模拟器与真正的开发板上的回退行为也没有观察过。

回退讲完了以后安全计数器的活就接上，把可用的旧版守住与拒绝没被允许的降级差在哪里，编八的下一篇也就是[回到可用旧版与拒绝未经允许的降级有什么区别](44-rollback-vs-anti-rollback.md)接着讲，咱们到那里见。
