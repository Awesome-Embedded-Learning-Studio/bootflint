---
title: "44 · 回到可用旧版与拒绝未经允许的降级有什么区别"
description: "跟着 MCUboot 读硬件防降级的一条路，看镜像自带的安全计数器怎么在验证时被比对、又在哪三个时机抬升，读完就能说清回退放行旧版而防降级拦下未经允许的降级的分工。"
chapter: 8
order: 44
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - downgrade-prevention
  - security-counter
  - kconfig
---

# 回到可用旧版与拒绝未经允许的降级有什么区别

本篇是编八的第六篇，假设咱们会 C 的基本语法，编八的前几篇读过最好，槽尾与换版类型的叫法都从那里来。上一篇收在回退做完而旧版回到主槽的出口上，判定的表与确认的接口都在[试启动之后谁确认成功，新版卡住时怎么回到旧版](43-confirm-or-roll-back.md)的那一篇里，咱们接着读跟它配套的另一面。

回退负责放行回到可用的旧版，防降级负责拦下未经允许的降级，两套机制看管的方向刚好相反，因为回退服务于还没证明自己的新版，而防降级拦着把设备刷回旧版本的路，咱们把防降级这边的代码摆出来，跟讲确认与回退的那篇对一遍。

MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，底下要配一个移植层）咱们读它提交 `e78d55046bc3` 的工作副本，正文里的行号是笔者用 `nl -ba` 现取的，提交不动的话行号就不漂，主路按硬件防降级开启的状态来讲。配置的入口在 Kconfig 选项 `MCUBOOT_HW_DOWNGRADE_PREVENTION`，它映射出来的代码宏叫 `MCUBOOT_HW_ROLLBACK_PROT`，同一件事的两个名字，本篇引配置的时候用 Kconfig 名，引代码条件的时候用宏名。换版算法沿用默认的 scratch，交底与第 40 到 43 篇用的是同一处。

## 文档口径：防降级的定义与两个小节

防降级在 MCUboot 的文档里占着独立的一节，原文在提交 `e78d55046bc3` 的 `docs/design.md` 第 1424 到 1456 行，章题的下面是定义，再分成软件与硬件的两个小节，咱们把硬件小节的正文整段贴出来。

```text
Each signed image can contain a security counter in its protected TLV area, which
can be added to the image using the `-s` option of the [imgtool](imgtool.md) script.
During the hardware based downgrade prevention (alias rollback protection) the
new image's security counter will be compared with the currently active security
counter value which must be stored in a non-volatile and trusted component of
the device. It is beneficial to handle this counter independently from image
version number:

  * It does not need to increase with each software release,
  * It makes it possible to do software downgrade to some extent: if the
    security counter has the same value in the older image then it is accepted.

It is an optional step of the image validation process and can be enabled with
the `MCUBOOT_HW_ROLLBACK_PROT` config option. When enabled, the target must
provide an implementation of the security counter interface defined in
`boot/bootutil/include/bootutil/security_cnt.h`.
```

引文的意思咱们讲一下，比较的对象是平台上存着的现役计数器值，那个值必须放在非易失而且受信的部件里，它也不必跟着每一次的发布上涨，同值的旧镜像也照收（第 1450 到 1451 行），启用以后目标板必须提供 `security_cnt.h` 声明的接口实现（第 1453 到 1456 行），文档还给硬件这一路起了又名回退保护的别名（第 1443 行）。

软件小节自述这一路只在覆盖式的更新策略下可用（第 1435 到 1437 行），定义说防降级拦下刷回可能有漏洞的旧版本的动作（第 1426 到 1429 行），软件小节的口径与代码守卫的出入咱们到软性的一节里摆，两边的说法本篇都保留。

## 镜像这边：计数器住在保护 TLV 区

安全计数器是跟着镜像走的，它住在镜像的保护 TLV 区里（镜像头后面带保护标记的数据区），是一个 4 字节的值，用 imgtool（MCUboot 的打包脚本）的 `-s` 选项写进去，TLV 的定义叫 `IMAGE_TLV_SEC_CNT`，它带的值是 `0x50`（`boot/bootutil/include/bootutil/image.h` 第 120 行）。咱们还有一处交底，这个提交的 `boot/bootutil/src/` 下没有 `security.c`，计数器相关的代码散在好几份文件里，咱们沿路要碰到的至少有 `bootutil_img_security_cnt.c`、`image_validate.c`、`bootutil_loader.c`、`loader.c`，接口的声明另住在 `security_cnt.h`，写 boot record 的 `boot_record.c` 也是沾着计数器的一份，不过它归平台汇报的一侧，本篇沿路就不展开它了，沿路的地方咱们分别指出来。

提取的活归 `bootutil_get_img_security_cnt()`（`boot/bootutil/src/bootutil_img_security_cnt.c` 第 49 到 102 行），它的声明在 `image.h` 的第 236 到 238 行，函数的活咱们分成四步数，头一步要求头部的 `ih_protect_tlv_size` 非 0，不然计数器的 TLV 就不在保护区里了，不满足的话返回 `BOOT_EBADIMAGE`（第 67 到 70 行）。

剩下的三步咱们接着数，查找的一步在保护区里遍历 `IMAGE_TLV_SEC_CNT`，找不到的返回 -1（第 76 到 89 行），长度的检查卡在 4 字节上（第 91 到 94 行），末尾的读取用 `LOAD_IMAGE_DATA` 完成（第 96 到 99 行），空指针的参数则返回 `BOOT_EBADARGS`（第 59 到 65 行）。

## 验证的时候：低于板上的值就拒

验证的入口叫 `bootutil_img_validate()`（`boot/bootutil/src/image_validate.c` 第 206 行起），计数器相关的部分都包在 `MCUBOOT_HW_ROLLBACK_PROT` 的守卫里，它经 `boot_check_image()`（`boot/bootutil/src/bootutil_loader.c` 第 154 行起）进到 `boot_validate_slot()` 的调用里（`boot/bootutil/src/loader.c` 第 675 行），咱们跟着 TLV 的扫描走到计数器的分支，引文咱们分两块贴。

```c
#ifdef MCUBOOT_HW_ROLLBACK_PROT
        case IMAGE_TLV_SEC_CNT:
        {
            /*
             * Verify the image's security counter.
             * This must always be present.
             */
            if (len != sizeof(img_security_cnt)) {
                /* Security counter is not valid. */
                rc = -1;
                goto out;
            }

            rc = LOAD_IMAGE_DATA(hdr, fap, off, &img_security_cnt, len);
            if (rc) {
                goto out;
            }
```

引文的前半段咱们念一下，扫到计数器的 TLV 就进这个分支，长度不是 4 字节的当场失败（第 477 到 481 行），读出镜像自带的值靠 `LOAD_IMAGE_DATA`（第 483 到 486 行），注释里的 `This must always be present` 说的就是开启硬件防降级以后镜像必须带着计数器。

```c
            FIH_CALL(boot_nv_security_counter_get, fih_rc, image_index,
                                                           &security_cnt);
            if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
                FIH_SET(fih_rc, FIH_FAILURE);
                goto out;
            }

            /* Compare the new image's security counter value against the
             * stored security counter value.
             */
            fih_rc = fih_ret_encode_zero_equality(img_security_cnt <
                                   (uint32_t)fih_int_decode(security_cnt));
            if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
                BOOT_LOG_ERR("Image security counter value %u lower than monotonic value %u",
                             img_security_cnt, (uint32_t)fih_int_decode(security_cnt));
                FIH_SET(fih_rc, FIH_FAILURE);
                goto out;
            }
```

后半段的活咱们念一下，`FIH_CALL` 按镜像号把板上存着的单调值（只增不减的计数）读出来（`boot/bootutil/src/image_validate.c` 第 488 到 493 行），镜像的值低于存储的值就失败，失败的那行日志原话是 `Image security counter value %u lower than monotonic value %u`（第 495 到 505 行），等于或者高于的都放行，同值的旧镜像照收，与文档第 1450 到 1451 行的口径对上了。后面跟着的变体分支（第 507 到 524 行），`MCUBOOT_HW_ROLLBACK_PROT_COUNTER_LIMITED` 开着的时候镜像值高于存储值还得再问一次板上的更新做不做得成，做不成的也拒。

镜像里根本没带计数器的话这个分支就进不去，咱们还能看到状态标记 `security_counter_valid` 停在初值 `FIH_FAILURE` 上（第 252 行），函数末尾的检查判整体验证失败（第 598 到 603 行），也就是说开启硬件防降级以后不带计数器的镜像过不了验证，读不出板上的值也一样过不去。

## 接口与抬升：计数器在哪三个时机涨

板上那个值咱们放到移植层来看，接口的声明在 `boot/bootutil/include/bootutil/security_cnt.h`，第 13 到 25 行的注释给实现定了两条硬要求，掉电的时候计数的动作要么续上要么回到一致的状态，值一旦稳定下来了就不许再变小，介质可以是熔丝一类的部件，映射的活归平台代码。抬升用的接口叫 `boot_nv_security_counter_update()`（第 52 到 64 行），注释说新的值必须大于等于现值，实现只在更大的时候才写，读取与能不能继续更新的接口分别在第 50 行与第 76 到 77 行，锁定的接口包在 `MCUBOOT_HW_ROLLBACK_PROT_LOCK` 的守卫里（第 79 到 88 行）。

`boot_nv_security_counter_init()` 的声明在第 40 行，咱们在核心与 Zephyr（一个开源的实时操作系统，MCUboot 专为它写的那一层就跑在 `boot/zephyr/` 里，最后跳转到应用的那一步由它做）侧的源码里都搜过，没有任何一处调用了它，初始化的责任归哪一层没核到，咱们把它列为待验证。

抬升动作本身是 `boot_update_security_counter()`（`boot/bootutil/src/bootutil_loader.c` 第 242 到 266 行）而声明在 `bootutil_loader.h` 的第 129 到 143 行，它做的只有两步，从指定槽的镜像头取出计数器的值而交给 `boot_nv_security_counter_update()`，后者只在更大的时候才写，三个时机的差别不在实现上，而差别在什么时候允许抬，咱们按顺序数下去。

时机一在覆盖式的路径上，所在的 `boot_copy_image()` 整个包在覆盖式或者 bootstrap 的守卫里（`boot/bootutil/src/loader.c` 第 964 行），守卫的原文是 `#if defined(MCUBOOT_OVERWRITE_ONLY) || defined(MCUBOOT_BOOTSTRAP)`，bootstrap 对应的宏就是 `MCUBOOT_BOOTSTRAP`，复制落定以后的抬升就在其中（`boot/bootutil/src/loader.c` 第 1080 到 1091 行），失败的当场返回（第 1086 到 1089 行），覆盖式的更新没有回退可言，所以不经过确认的关口，函数里还有按 `MCUBOOT_SWAP_USING_OFFSET` 分岔的复制调用，本篇就不展开了。时机二在换版的收尾，咱们把引文贴出来（所在函数 `boot_swap_image()` 从第 1189 行起）。

```c
#ifdef MCUBOOT_HW_ROLLBACK_PROT
    if (swap_type == BOOT_SWAP_TYPE_PERM) {
        /* Update the stored security counter with the new image's security
         * counter value. The primary slot holds the new image at this point,
         * but the secondary slot's image header must be passed since image
         * headers in the boot_data structure have not been updated yet.
         *
         * In case of a permanent image swap mcuboot will never attempt to
         * revert the images on the next reboot. Therefore, the security
         * counter must be increased right after the image upgrade.
         */
        rc = boot_update_security_counter(state, BOOT_SLOT_PRIMARY, BOOT_SLOT_SECONDARY);
        if (rc != 0) {
            BOOT_LOG_ERR("Security counter update failed after image upgrade: %d", rc);
            BOOT_SWAP_TYPE(state) = BOOT_SWAP_TYPE_PANIC;
        }
    }
#endif /* MCUBOOT_HW_ROLLBACK_PROT */
```

引文咱们念一遍，分支只认换到新版的类型（第 1372 到 1389 行），回退旧版的类型进不来，注释把原因交代了，永久换版之后 MCUboot 就再也不回退了，所以计数器必须跟着换版当场抬，但是试新版也当场抬的话，还没确认就把值抬上去了，回退想放旧版回来的时候，主槽也做验证的配置里（`MCUBOOT_VALIDATE_PRIMARY_SLOT` 开着）旧版就过不了验证。抬失败的话类型改判 `BOOT_SWAP_TYPE_PANIC`（第 1384 到 1386 行），主循环打出了 `panic!` 就进死循环（第 2118 到 2124 行）。

时机三在每次启动都要走的路径上，所在的函数叫 `boot_update_hw_rollback_protection()`（`boot/bootutil/src/loader.c` 第 1721 到 1770 行），调用点在换版半区的 `context_boot_go()` 里（第 2199 到 2203 行），那时验证已经完成而共享数据还没写出，共享数据指的是紧随其后的 `boot_add_shared_data()` 写出的内容，它是留给接手镜像看的状态，咱们把条件的引文贴出来。

```c
    /* Update the stored security counter with the active image's security
     * counter value. It will only be updated if the new security counter is
     * greater than the stored value.
     *
     * In case of a successful image swapping when the swap type is TEST the
     * security counter can be increased only after a reset, when the image has
     * marked itself "OK" (the image_ok flag has been set). This way a "revert"
     * can be performed when it's necessary.
     */
    if (swap_state.magic != BOOT_MAGIC_GOOD || swap_state.image_ok == BOOT_FLAG_SET) {
        rc = boot_update_security_counter(state, BOOT_SLOT_PRIMARY, BOOT_SLOT_PRIMARY);
        if (rc != 0) {
            BOOT_LOG_ERR("Security counter update failed after image %d validation: %d",
                         BOOT_CURR_IMG(state), rc);
            return rc;
        }
```

条件的位置咱们对着第 1745 行看，主槽槽尾的 `magic` 不是 GOOD，或者 `image_ok` 已经写了，这样的组合才抬，注释里交代了原因，试新版成功以后的计数器要等下一次复位，而且要等到镜像自己写下了 OK 才涨，这样需要回退的时候还回得去，文档在流程口径里的一句 `Increase the security counter if needed`（`docs/design.md` 第 982 到 983 行）对应的正是这里。

文件按算法分成两半的写法咱们交代一下，第 787 行的守卫开换版路径的前半，第 2319 行起是 direct-xip 与 ram-load（两种不经换版的执行方式）的后半，`boot_update_hw_rollback_protection()` 在两边各有一份（后半的函数在第 2615 到 2662 行）而调用点同样在各自的 `context_boot_go()` 里，后半的条件是 `MCUBOOT_DIRECT_XIP_REVERT` 开着而且 `image_ok` 已经写了（第 2627 到 2634 行），理由也跟前半的一样。

抬升成功以后还有锁定的一步（第 1753 到 1760 行），两个半区都有一样的动作（后半在第 2644 到 2651 行），咱们用一句白话收拢，抬计数器等于把回退的路收窄一截，新版没确认的时候路必须留着，不然想退回去的时候，主槽也做验证的配置里咱们就把自己挡在了外面。

## 软性的一路：比版本或者比两槽的计数器

另一路不碰板上的单调值，咱们把它叫作软性的一路，函数的名字是 `check_downgrade_prevention()`（`boot/bootutil/src/loader.c` 第 1772 到 1824 行），生效的守卫是宏 `MCUBOOT_DOWNGRADE_PREVENTION` 加上 `MCUBOOT_SWAP_USING_MOVE` 或者 `MCUBOOT_SWAP_USING_SCRATCH` 或者 `MCUBOOT_SWAP_USING_OFFSET` 三者取一（第 1785 到 1786 行），调用的入口在主循环的试新版与换到新版两个分支（第 2072 到 2079 行），拒绝的时候类型被改回 NONE（第 2076 到 2078 行），这一切发生在换版执行以前的阶段，主槽还在原封不动的状态上。

```c
    if (MCUBOOT_DOWNGRADE_PREVENTION_SECURITY_COUNTER) {
        /* If there was security no counter in slot 0, allow swap */
        rc = bootutil_get_img_security_cnt(state, BOOT_SLOT_PRIMARY,
                                           BOOT_IMG_AREA(state, 0),
                                           &security_counter[0]);
        if (rc != 0) {
            return 0;
        }
        /* If there is no security counter in slot 1, or it's lower than
         * that of slot 0, prevent downgrade */
        rc = bootutil_get_img_security_cnt(state, BOOT_SLOT_SECONDARY,
                                           BOOT_IMG_AREA(state, 1),
                                           &security_counter[1]);
        if (rc != 0 || security_counter[0] > security_counter[1]) {
            rc = -1;
        }
    }
```

计数器模式的逻辑咱们念一下，主槽的镜像没带计数器就直接放行（第 1791 到 1797 行），副槽没带计数器或者值低于主槽的拒绝（第 1798 到 1805 行），严格小于的情形才触发拒绝，同值的照旧放行，与硬件一路的口径一致。

```c
    else {
        rc = boot_compare_version(
            &boot_img_hdr(state, BOOT_SLOT_SECONDARY)->ih_ver,
            &boot_img_hdr(state, BOOT_SLOT_PRIMARY)->ih_ver);
    }
    if (rc < 0) {
        /* Image in slot 0 prevents downgrade, delete image in slot 1 */
        BOOT_LOG_INF("Image %d in slot 1 erased due to downgrade prevention", BOOT_CURR_IMG(state));
        boot_scramble_slot(BOOT_IMG_AREA(state, 1), BOOT_SLOT_SECONDARY);
    } else {
        rc = 0;
    }
    return rc;
```

版本模式咱们也念一下，走的是 `boot_compare_version()`（第 1807 到 1811 行），比较的对象是两槽头部里的版本号，拒绝的后果写在引文的后半，副槽被整个擦掉的那一下落在 `boot_scramble_slot()` 上（第 1812 到 1815 行）。

覆盖式的路径另有一处版本检查在 `boot_validate_slot()` 里（`boot/bootutil/src/loader.c` 第 649 到 667 行），守卫是 `MCUBOOT_OVERWRITE_ONLY` 与 `MCUBOOT_DOWNGRADE_PREVENTION` 的同开，副槽的版本低而主槽非空的话擦掉副槽返回 `NO_BOOTABLE_IMAGE`（第 657 到 664 行），文档自述的可用范围只在覆盖式（第 1435 到 1437 行），对应的正是软件小节的口径，而换版路径里的检查文档没有提，两边的口径本篇都摆出来，咱们不替文档圆场。

## 拒绝的后果：候选被擦掉而老版照常启动

计数器验证失败汇进普通的镜像无效处理，`boot_validate_slot()` 的失败分支咱们贴出来（函数的范围在第 575 到 694 行）。

```c
    if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
#if !defined(__BOOTSIM__)
        BOOT_LOG_ERR("Image in the %s slot is not valid!",
                     (slot == BOOT_SLOT_PRIMARY) ? "primary" : "secondary");
#endif
        if ((slot != BOOT_SLOT_PRIMARY) || ARE_SLOTS_EQUIVALENT()) {
            boot_scramble_slot(fap, slot);
            /* Image is invalid, erase it to prevent further unnecessary
             * attempts to validate and boot it.
             */
        }
        fih_rc = FIH_NO_BOOTABLE_IMAGE;
        goto out;
    }
```

引文的逻辑咱们捋一遍，副槽或者等价的槽整个擦掉（第 686 到 687 行），返回的值是 `FIH_NO_BOOTABLE_IMAGE`（第 692 行），主槽的验证失败而且槽不等价的话不擦，因为主槽里是现在跑着的版本，擦了就没得退了。调用侧的 `boot_validated_swap_type()` 把 `NO_BOOTABLE_IMAGE` 归成 NONE（第 775 到 776 行），其余的失败归 FAIL（第 777 到 778 行），主循环的 NONE 分支空过直接启动主槽（第 2069 到 2070 行），FAIL 分支补写 `image_ok` 防无谓的回退（第 2100 到 2112 行）。

咱们跟第 43 篇的回退对比一下就看出差别了，回退的路是新版进了主槽再被换出来，这里的候选连换版都没轮到就被擦掉了，但是主槽在这个过程中是始终没有被碰过的。

## 配置的入口：一个 choice 与两组映射

Zephyr 侧的 Kconfig 咱们来读，把防降级做成了可以不选的 choice（`boot/zephyr/Kconfig` 第 1207 到 1262 行），choice 声明为 optional 的形式而且两个选项都没有默认值，不选的话两条路都不开，软件版的选项 `MCUBOOT_DOWNGRADE_PREVENTION` 排在第 1211 到 1219 行，依赖的条件是 `!BOOT_DIRECT_XIP`（第 1213 行），帮助文本自述防范 JTAG 一类写旧版本号的攻击。

硬件版的选项咱们接着看，`MCUBOOT_HW_DOWNGRADE_PREVENTION` 的位置在第 1221 到 1227 行，帮助文本自述的口径是大于等于放行，允许一定程度的降级，后面跟着三个附加的选项（第 1231 到 1262 行），头一个把软性一路改成计数器的比较而且依赖三种换版算法（第 1234 行），随之而来的一个给单调计数器加上更新次数的上限，更新做不成的时候连升级也拒，最后的那个选项把锁住的活放在应用启动以前，免得应用误改自己的记录。

Kconfig 的选项名到代码宏的映射咱们收个尾，Zephyr 落宏的做法是在 Kconfig 名前面加 `CONFIG_`，所以前文引配置用的 `MCUBOOT_HW_DOWNGRADE_PREVENTION` 在宏这一侧就带着前缀出现，全部的落点在 `boot/zephyr/include/mcuboot_config/mcuboot_config.h` 里（第 221 到 243 行），`CONFIG_MCUBOOT_HW_DOWNGRADE_PREVENTION` 映射成 `MCUBOOT_HW_ROLLBACK_PROT` 的落笔在第 233 到 235 行，上限与锁定的变体也各自有对应的宏，软性一路的 `MCUBOOT_DOWNGRADE_PREVENTION_SECURITY_COUNTER` 在第 221 到 231 行里当布尔量来用，注释自述它是恒被定义的，不过它的定义整个包在 `CONFIG_MCUBOOT_DOWNGRADE_PREVENTION` 的条件下，软性一路开了才有定义。

## 失败的场景：候选被拒、收尾失败与复位重试

头一个现场咱们摆出来，副槽里的候选低于板上的值，硬件防降级开着而副槽放了一个计数器较小的镜像，验证的分支判失败（`image_validate.c` 第 498 到 505 行），回到 `boot_validate_slot()` 里的擦除（第 686 到 693 行），类型归成 NONE 的判定在第 775 到 776 行，主循环空过而老版照常启动，副槽的候选已经被擦了，剩下的路就是重新上传一份。

第二个现场咱们接着摆，出在永久换版的收尾，槽交换已经做完而 `boot_update_security_counter()` 写失败了，平台计数器的异常是一类由头，改判的落笔在引文里（第 1384 到 1386 行），主循环打出了 `panic!` 就进死循环（第 2118 到 2124 行），设备停在新版在主槽而计数器没抬的状态上，剩下的只能靠复位重来。

第三个现场出在确认以后的复位上，应用写了 `image_ok` 而时机三的条件成立（第 1745 行），抬升返回错误的话调用点置 `FIH_FAILURE` 然后跳出去（第 2199 到 2203 行），这一轮就不启动任何镜像了。咱们把话说得保守一点，条件不变的话下次复位会再试同一抬升，平台侧有没有恢复的手段咱们没核到，重试之外的路径就不写成保证了。

## 终点、交接与证据

终点咱们摆成两个出口，低计数的候选在换版以前就被擦掉，类型归 NONE 而老版照常启动（第 686 到 693 与第 775 到 776 行），或者镜像被确认以后计数器抬到了新值，回退从此对新值以下的镜像关闭（第 1745 到 1751 行的条件）。

交接的清单咱们列在下面。

- 接到的是第 43 篇判定表产出的换版类型，加上副槽的镜像与它的保护 TLV，计数器住在保护区里的依据一处是 `image.h` 第 120 行的 TLV 定义，另一处是提取函数开头要求 `ih_protect_tlv_size` 非 0 的检查（`bootutil_img_security_cnt.c` 第 67 到 70 行）。
- 改掉的有板上的单调计数器，三个抬升的时机在 `loader.c` 的第 1080、1383、1746 行，拒绝时副槽被整槽擦掉（第 687、1815 行）与覆盖式的同款（第 659 行），确认以后还可能锁定计数器的更新（第 1754、2645 行）。
- 留下的是稳定的状态，板上的值大于等于当前运行镜像的计数器，计数更低的镜像从此进不来，确认接口 `boot_set_confirmed_multi()` 也在抬计数器的调用链上了。

证据的话咱们按实说，本篇只看了源码，构建的活没有做过，QEMU 与真正的开发板上也没有观察过，引文与行号都取自提交 `e78d55046bc3` 的现场。没核到的事咱们也交底，NV 计数器用什么介质存着由平台的实现决定，树内只有 cypress 的示例而 Zephyr 侧没有对应的实现文件，`boot_nv_security_counter_init()` 的初始化责任归哪一层没核到，imgtool 的 `-s` 生成 TLV 的过程不在本仓，模拟器与真正的开发板上的防降级行为也没有观察过，这些咱们一并列为待验证。

防降级与回退的分工读完了，两个槽都不可用的时候设备还剩哪条路，答案在编八的下一篇[所有应用镜像都不可用时，还有哪一段能带设备进入救援](45-last-resort-rescue.md)的那一篇里，咱们到那里见。
