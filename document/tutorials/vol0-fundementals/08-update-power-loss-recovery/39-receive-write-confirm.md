---
title: "39 · 收到镜像、写完镜像和同意启动新版为什么要分开"
description: "跟着 MCUboot 读每个镜像槽末尾那一小段标志区，看请求、写完与验收三张票分别由谁在什么时候写下，读完就能说出为什么任何一刻掉电都推得回来。"
chapter: 8
order: 39
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - trailer
  - swap
  - dfu
---

# 收到镜像、写完镜像和同意启动新版为什么要分开

本篇是编八的头一篇，编八管的是固件升级、掉电与救援。上一篇是编七的末篇，收在交接完成的时刻，定时器与中断停了，设备停用了，缓存也处置过了，全部写法在[定时器、中断和设备的内存读写怎么停用或移交，缓存何时要处理](../07-handing-over/38-stopping-timers-irq-dma-cache.md)的那一篇里，咱们从控制权交出去以后接着走，看镜像进了介质以后版本怎么管。

本篇假设咱们会 C 的基本语法，读得懂 `#if` 与 `#ifdef` 围出来的代码，MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版，底下要配一个移植层）咱们用没用过都不要紧。咱们读它提交 `e78d55046bc3` 的工作副本，正文里的行号全都对着这个提交，路径写的都是它在 MCUboot 仓里的位置。

本篇的路径从串口上传收到镜像那一刻开始，到主槽尾的三张票齐全、副槽尾复原为止。三张票住在镜像槽末尾的一小段 flash 上，MCUboot 在代码里的叫法是 `trailer`，本册里咱们统一叫槽尾。写票的人分三拨，收到镜像的应用或工具写下请求票 `swap_info`，做完换版的启动程序（bootloader）写下写完票 `copy_done`，跑起来的新版应用写下验收票 `image_ok`，本篇把每张票的落笔时刻与落笔人一一找出来。

## 起点：两个槽与槽尾上的三个标志位

咱们进这一段的时候，主槽里住着正在服役的旧版，副槽里躺着一份完整、签好的新镜像，两个槽的末尾各留了一小段 flash 放标志。让本篇代码生效的配置，是三个宏 `MCUBOOT_SWAP_USING_MOVE`、`MCUBOOT_SWAP_USING_SCRATCH` 与 `MCUBOOT_SWAP_USING_OFFSET` 里的任一个成立，`boot/bootutil/src/swap_misc.c` 整个文件包在第 34 行的预处理门里，对应的 `#endif` 在第 271 行。宏的来源咱们核到了三处，Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面，Kconfig 的选择放在 `boot/zephyr/Kconfig` 第 617 到 621 行，是一个叫 `BOOT_IMAGE_UPGRADE_MODE` 的 choice，choice 的意思是 Kconfig 里一组互斥的选项，它列了三条默认，`BOOT_PREFER_SWAP_OFFSET` 成立的时候默认让给 `BOOT_SWAP_USING_OFFSET`，`BOOT_PREFER_SWAP_MOVE` 成立的时候让给 `BOOT_SWAP_USING_MOVE`（第 619 与 620 行），两条都不成立的时候落在 `BOOT_SWAP_USING_SCRATCH` 上（第 621 行）。Kconfig 的开关到 C 宏的映射在 `boot/zephyr/include/mcuboot_config/mcuboot_config.h` 第 82 到 98 行，覆盖、move 换版与 offset 换版的对应咱们核到了。兜底的一处直接写在 MCUboot 仓里，`boot/bootutil/src/bootutil_priv.h` 第 122 到 130 行管的就是这件事，其余的模式宏全都没有定义的时候，兜底的落笔就在第 129 行，`MCUBOOT_SWAP_USING_SCRATCH` 在那里被定义成了 1，也就是说什么都不选的话，落在 scratch 换版上的就是 MCUboot 自己。Zephyr 一侧还有没有再显式映射的一层，笔者没核到，工作副本里只克隆了部分目录，好在这并不妨碍咱们说话，因为兜底的定义处是仓内核到的事实。

槽尾从前往后的次序写在 `struct image_trailer` 里（`boot/bootutil/include/bootutil/bootutil.h` 第 65 到 79 行），咱们把原文贴出来。

```c
/* This is not actually used by mcuboot's code but can be used by apps
 * when attempting to read/write a trailer.
 */
struct image_trailer {
    uint8_t swap_type;
    uint8_t pad1[BOOT_MAX_ALIGN - 1];
    uint8_t copy_done;
    uint8_t pad2[BOOT_MAX_ALIGN - 1];
    uint8_t image_ok;
    uint8_t pad3[BOOT_MAX_ALIGN - 1];
#if BOOT_MAX_ALIGN > BOOT_MAGIC_SZ
    uint8_t pad4[BOOT_MAGIC_ALIGN_SIZE - BOOT_MAGIC_SZ];
#endif
    uint8_t magic[BOOT_MAGIC_SZ];
};
```

结构体的注释自述它不被 MCUboot 自己的代码使用，留出来是给应用读写槽尾时参考的，它给出的是从前往后的次序，`swap_type`（也就是请求票的字节）、`copy_done`、`image_ok`，末尾的 `magic` 占 16 字节（`BOOT_MAGIC_SZ` 在 `bootutil_public.h` 第 77 行定义为 16），它管的是整组槽尾记录写齐了没有，是全部记录的总标记，读出来的相有三种，全是擦除值的时候算 `BOOT_MAGIC_UNSET`，比对中了标记本身的算 `BOOT_MAGIC_GOOD`，其余的值一律算 `BOOT_MAGIC_BAD`。咱们倒过来从槽尾往回数，数出来的次序是 `magic`、`image_ok`、`copy_done`、`swap_info`，后文讲位置的时候都按这个方向数。每个标志各占一个 `BOOT_MAX_ALIGN` 的位置，它管的是最小写对齐，移植给了就用移植的值，没给的时候默认是 8（`bootutil_public.h` 第 86 到 91 行），其余的字节保持擦除值。flash 的物理特性咱们按常识交代一句，位的写入只能把 1 变成 0，位的擦除才能回到擦除值，所以 `BOOT_FLAG_SET` 的落笔定在字节值 0x01（常量的注释在 `bootutil_public.h` 第 99 到 101 行，写明它是要真写进 flash 的）。

读槽尾的判法落在 `boot_read_flag`（`boot/bootutil/src/bootutil_public.c` 第 217 到 233 行），咱们跟着走一遍，比对的活交给 `bootutil_buffer_is_erased`（第 196 到 215 行），全等的时候判 `BOOT_FLAG_UNSET`，不然的话再过 `boot_flag_decode`（第 155 到 162 行），判出不是 `BOOT_FLAG_SET` 的一律算 `BOOT_FLAG_BAD`。标志读出来的相只有擦除态、已置与坏值三种，后面的查表全靠它们分岔。一次性读全的函数是 `boot_read_swap_state`（第 242 到 284 行），它读的次序咱们跟着捋一遍，读到的 `magic` 若是擦除态就记作 `BOOT_MAGIC_UNSET`（第 256 到 260 行），读到的 `swap_info` 要拆成类型与镜像序号（第 262 到 276 行）。拆法靠 `bootutil_public.h` 第 122 到 131 行的两组宏，低四位装的是类型，高四位装的是镜像序号，排在最后读的是 `copy_done` 与 `image_ok`（第 278 到 283 行）。

## 收到镜像只擦不标，请求是另一条命令

收镜像的入口在串口这一侧，MCUboot 仓里的上传实现就在 `boot/boot_serial/src/boot_serial.c` 里，它管的是一种串口升级协议，编译门是 `MCUBOOT_SERIAL` 一类的开关，具体的 Kconfig 名笔者没逐个核，这里咱们照实交代。上传从收到偏移 0 的第一块开始（第 1260 到 1264 行的注释自述偏移 0 的块会复位上传状态，等于从头传了一遍），非渐进的模式把整槽擦掉（第 1294 到 1301 行），渐进模式只记下擦到了哪（第 1303 行）。两条路都过同一个地方，第 1306 到 1321 行把从 `boot_swap_info_off` 到槽尾的那一段写满擦除值，注释交代的动机是确保启动状态标志处于擦除态，免得旧的标志被复用。

之后的每个分块都直接写进镜像区，写字节的活是 `flash_area_write`（第 1396 到 1440 行），四条写路径按编译开关二选一的事咱们不逐条展开了。传完最后一个字节的时候（`curr_off == img_size` 的判断落在第 1463 行），渐进模式把槽尾所在的扇区补擦一次（第 1464 到 1475 行），补擦的注释解释了为什么不能早擦，镜像的尾部可能已经写进了那个扇区。传完以后的收尾只做两件事，一件是把 `boot_serial_uploaded_hook` 钩子调了一遍（第 1476 到 1477 行），另一件是打 `Upload complete` 的日志（第 1482 到 1483 行）。收到镜像这一步对槽尾的全部影响就这些，是清空而不是置位，钩子的默认实现按通用行为写是不碰槽尾的，移植层改没改笔者没逐行核。

咱们核下来，请求升级确实不在上传的活里，它是另一条命令的事。同一个文件里命令层把两件事分成了两条命令，上传的入口是 `bs_upload`（第 1157 行起），字段用的是 CBOR（一种二进制编码格式），镜像号与数据的字段名是 `image` 和 `data`，长度与偏移的字段名是 `len` 和 `off`（第 1195 到 1200 行），把某个槽标成下次启动对象的 set 进 `bs_set`（第 598 行起），第 595 到 597 行的注释写明它设的是镜像状态，字段是 `confirm` 加可选的哈希。两条消息是互不相干的，而请求的动作由后一条带进 `boot_set_next`，咱们把函数里的一小段贴出来，开头的 `set_image_state:` 是源码里本来就有的跳转标号（`boot/boot_serial/src/boot_serial.c` 第 868 到 869 行）。

```c
set_image_state:
    rc = boot_set_next(BOOT_IMG_AREA(state, slot), active_slot, confirm);
```

咱们在命令层里还看到一个防御（第 837 到 845 行），目标槽的 `magic` 已是 GOOD 的时候，`image_ok` 已置的直接拒绝，拒绝的时候带回 `MGMT_ERR_EBADSTATE`，`copy_done` 已置而这一把又不是确认操作的同样拒绝。另一个实交点笔者核到在 Zephyr 的 USB DFU 移植里，DFU 的全称是设备固件更新，`boot/zephyr/usbd_dfu.c` 第 249 行调了 `boot_set_pending`，下载完成以后的标记动作由移植层来做。

请求的单一入口是 `boot_set_next`（`boot/bootutil/src/bootutil_public.c` 第 526 到 592 行，这一版对应的是换版模式，从第 506 行起的编译门把它与 DirectXIP 库用的另一版分开），DirectXIP 是 MCUboot 的一种原地执行模式，镜像一动不动地留在自己的槽里直接跑。`boot_set_next` 的参数里有两个布尔值，咱们一个一个看：`active` 说明动的是活跃槽还是非活跃槽，`confirm` 说明要的是永久还是测试。测试请求由 `boot_set_pending_multi`（第 689 到 704 行）接下了，再带着副槽与两个 false 进了 `boot_set_next`。槽尾的 `magic` 还没写的时候走 `BOOT_MAGIC_UNSET` 分支（第 555 到 574 行），`boot_write_magic` 在第 557 行把 16 字节的标记写进槽尾。写入的实现是把整个缓冲填满擦除值以后，只把尾部的 16 字节换成标记（第 302 到 337 行），第 313 到 319 行的注释交代了理由，落笔的标记与对齐填充要挤在同一个最小写单元里，不对齐的写会被 flash 拒绝。类型跟着 `confirm` 的值走，false 的时候定下的是 `BOOT_SWAP_TYPE_TEST`（第 563 到 571 行），类型与镜像序号被压成了一个字节，落笔的位置是请求票（第 402 到 422 行的实现咱们贴在下面）。同一分支里 `confirm` 为 true 时连 `image_ok` 也一起写了（第 559 到 561 行），那是永久的请求，一步就把票写全了。

写请求票的底层函数咱们接着贴（`bootutil_public.c` 第 402 到 422 行），注释把为什么要单独持久化这件事说全了。

```c
/**
 * Writes the specified value to the `swap-type` field of an image trailer.
 * This value is persisted so that the boot loader knows what swap operation to
 * resume in case of an unexpected reset.
 */
int
boot_write_swap_info(const struct flash_area *fap, uint8_t swap_type,
                     uint8_t image_num)
{
    uint32_t off;
    uint8_t swap_info;

    BOOT_SET_SWAP_INFO(swap_info, image_num, swap_type);
    off = boot_swap_info_off(fap);
    BOOT_LOG_DBG("writing swap_info; fa_id=%d off=0x%lx (0x%lx), swap_type=0x%x"
                 " image_num=0x%x",
                 flash_area_get_id(fap), (unsigned long)off,
                 (unsigned long)(flash_area_get_off(fap) + off),
                 swap_type, image_num);
    return boot_write_trailer(fap, off, (const uint8_t *) &swap_info, 1);
}
```

咱们看到的局面是这样的，擦槽与写字节的活传输协议自己会干，可替人做决定不是它的事，镜像完整地躺进了副槽，槽尾却是空的。请求这一步跟传输是分开的，测试还是永久也是后定的，篇名里收到与同意启动要分开的头一层意思说的就是这件事。工具写下的标记是持久的，断电了也不丢，测试与永久的区别只是请求票里一个字节的类型值不同，后面的决策表靠它分岔。应用侧的名字照这个提交写，请求用的名字是 `boot_set_pending` 与 `boot_set_pending_multi`，确认用的名字是 `boot_set_confirmed` 与 `boot_set_confirmed_multi`，`bootutil_public.c` 的文件头（第 29 到 37 行）自述这个实现可以与应用链接在一起，跟 MCUboot 的启动程序互动。

## 引导时查表定型，三张票在这里合流

每次复位的时候启动程序都把槽尾读一遍，读的函数是 `boot_swap_type_multi`（`boot/bootutil/src/bootutil_public.c` 第 424 到 492 行），主槽的读取有一个可覆写的钩子 `boot_read_swap_state_primary_slot_hook`（第 433 到 439 行），移植层接手了它就由移植层来读主槽的槽尾，钩子不接手的时候启动程序才照常规自己读。副槽读不出来的时候咱们也不慌，空槽按整槽擦平的样子来填（第 446 到 453 行），填的对象是解码后的内存态 `struct boot_swap_state`（`bootutil_public.h` 第 151 到 157 行），它的五个字段比贴出来的 flash 布局多出一个，多出的是 `image_num`（镜像序号，从请求票字节的高四位拆出来的），`image_num` 填的是 0，`magic` 填的是 `BOOT_MAGIC_UNSET`，`swap_type` 填的是 `BOOT_SWAP_TYPE_NONE`，`copy_done` 与 `image_ok` 各自填了 `BOOT_FLAG_UNSET`，只有真的读挂了才报 `BOOT_SWAP_TYPE_PANIC`（第 454 到 456 行）。读到的两槽状态对着这些表逐条比，表的张数是由配置定的，`MCUBOOT_SWAP_USING_OFFSET` 成立时编译出来的是四张，本篇主走的 move 与 scratch 两档是三张，表的定义咱们贴出来（`bootutil_public.c` 第 105 到 150 行，咱们拆成两段贴）。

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
```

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
};
```

表自己带了一段注释（第 94 到 104 行），两条意思咱们转述一下，副槽的设置地位更高，所以排在了前面，表里只列需要启动程序动手的状态。格子里写 `BOOT_FLAG_ANY` 或 `BOOT_MAGIC_ANY` 的表示这一项不管是什么都算匹配，比对 magic 用的匹配函数 `boot_magic_compatible_check` 在第 181 到 194 行。三张表翻成咱们自己的三票说法，正好对上篇名的几个时刻，副槽的 `magic` GOOD 加 `image_ok` UNSET 的组合判 TEST，说的是收到过请求还没换上去跑，副槽的 `magic` GOOD 加 `image_ok` SET 的组合判 PERM，说的是请求时就说好了永久，主槽的 `magic` GOOD 加 `image_ok` UNSET 加 `copy_done` SET 的组合判 REVERT，说的是新版已经搬进主槽跑过了可没人验收，引文里包在 OFFSET 条件块中的行是 REVERT 的一支变体，它得靠着 `MCUBOOT_SWAP_USING_OFFSET` 的成立才编得进表，本篇主走的 move 档编译后没有它。三票分开写的价值在这里看得最清楚，每一种做了一半的中间态在表里都有唯一的一行，复位多少次咱们都推得回来。

查表命中了以后代码里还有个双保险（双保险的位置在第 481 到 485 行，咱们没贴那段），表里给出的类型不是 TEST、PERM、REVERT 三个合法值之一就返回 PANIC，日志里备了一句不可能出现的话给那样的状态。三张表全不匹配的时候返回 `BOOT_SWAP_TYPE_NONE`（第 490 到 491 行），这样的槽尾没有留下任何一行能套的状态，启动程序直接启动主槽里已确认的镜像，槽尾的一个字节也不动。查表得到的结果还要再过一道验证，干这活的是 `boot_validated_swap_type`（`boot/bootutil/src/loader.c` 第 761 到 784 行）。结果属于升级型的时候（判定宏 `BOOT_IS_UPGRADE` 在 `boot/bootutil/src/bootutil_priv.h` 第 582 到 585 行），副槽的镜像验证不过就把类型降级，没有镜像的降成 NONE，镜像坏了的降成 FAIL，FAIL 的下场咱们放到走不通的那一段讲。

## 换版开工：请求抄进主槽尾，magic 最后写

查表判出了要换版以后，正式开工的第一拍在拷贝循环的开头（`boot/bootutil/src/swap_move.c` 第 418 到 439 行，条件写的是 `bs->idx == BOOT_STATUS_IDX_0`），主槽尾的旧内容被 scramble 写满擦除值，重新初始化的活交给 `swap_status_init`（`boot/bootutil/src/swap_misc.c` 第 108 到 169 行），咱们把调用处的原文贴出来。

```c
    if (bs->idx == BOOT_STATUS_IDX_0) {
        if (bs->source != BOOT_STATUS_SOURCE_PRIMARY_SLOT) {
            /* Remove data and prepare for write on devices requiring erase */
            rc = swap_scramble_trailer_sectors(state, fap_pri);
            if (rc != 0) {
                return rc;
            }

            rc = swap_status_init(state, fap_pri, bs);
            if (rc != 0) {
                return rc;
            }
        }

        /* Remove status from secondary slot trailer, in case of device with
	 * erase requirement this will also prepare traier for write.
	 */
        rc = swap_scramble_trailer_sectors(state, fap_sec);
        if (rc != 0) {
            return rc;
        }
    }
```

`swap_status_init` 写的次序咱们按行念，副槽里的请求类型 `bs->swap_type` 抄一份写进主槽尾的 `swap_info`（第 132 到 137 行），副槽的 `image_ok` 已确认的话也复制一份过来（第 139 到 144 行），然后写的是换版的总长 `swap_size`（第 146 到 149 行），排在最后写的是 `magic`（第 167 到 168 行），注释的原话说 magic 必须最后写，为的是标记这组记录有效。magic 放最后的原因咱们挑明，它是这组记录有效的总标记，magic 缺了的话，前面写了一半的记录不算数，掉电打断初始化的时候启动程序只会看到一张没开头的记录。副槽的槽尾在同一拍里被清掉（第 432 到 438 行），换版完成以后的副槽尾不再持有请求。另外两个算法的同型调用点笔者核到了行号，`swap_scratch.c` 的两处在第 793 与 808 行。`swap_offset.c` 的两处在第 648 与 722 行，三种算法的差异归讲 Flash 擦写单位的那一篇与讲掉电续做的那一篇。

断点续做的时候槽尾怎么读，它的读法写在 `swap_read_status` 里（`boot/bootutil/src/swap_misc.c` 第 171 到 224 行），它问状态源而读进度字节，末了补读 `swap_info`（第 204 到 220 行，擦除态当 NONE 的处理也在里面）。讲到这里咱们打住，换版途中的槽尾一直持有进度与类型，细讲归讲掉电续做的那一篇。有 `swap_status_init` 的只有三种换版算法的门（门是文件第 34 行的那一对预处理条件），覆盖模式里没有它的位置，没有换版的话自然也没有这些写入。

## 写完镜像：copy_done 由启动程序落笔

换版本体跑完了以后，TEST、PERM 与 REVERT 三个类型的补写有两笔，触发的地方在 `boot_perform_update`（`boot/bootutil/src/loader.c` 第 1322 到 1400 行），分派来自 `context_boot_go` 的决策段（第 2068 到 2098 行）。`copy_done` 的条件是 `BOOT_IS_UPGRADE(swap_type)`（第 1391 到 1396 行），TEST、PERM 与 REVERT 的结果都要写这一票，因为刚做完的都是镜像换过位置这件事，写完票的语义由此而来，说的是新镜像已经完整地落进了主槽，写这一票的时候不分输赢。另一笔是 `image_ok` 的补写，它的条件是 REVERT 或 PERM（第 1363 到 1370 行），为什么 REVERT 也要写，咱们放到验收票那一段说。

写入的路径咱们贴出来，外层的一步是开主槽再写（`loader.c` 第 1391 到 1396 行调的 `swap_set_copy_done` 在 `boot/bootutil/src/swap_misc.c` 第 226 到 241 行），内层的活是 `boot_write_copy_done` 干的，它把 `BOOT_FLAG_SET` 这个字节写在了偏移上（`bootutil_public.c` 第 494 到 504 行）。

```c
int
swap_set_copy_done(uint8_t image_index)
{
    const struct flash_area *fap;
    int rc;

    rc = flash_area_open(FLASH_AREA_IMAGE_PRIMARY(image_index),
            &fap);
    if (rc != 0) {
        return BOOT_EFLASH;
    }

    rc = boot_write_copy_done(fap);
    flash_area_close(fap);
    return rc;
}
```

写它的人是启动程序，落笔的时机是搬完最后一个扇区以后，`swap_set_copy_done` 开的是主槽，`boot_write_copy_done` 往 `copy_done` 的偏移写一个 `BOOT_FLAG_SET` 的字节，不足一个写单元的填充由 `boot_write_trailer_flag`（`bootutil_public.c` 第 376 到 382 行）补齐。写完票把搬与验收切开了，这笔写入落了地以后，咱们看到的主槽里已经是一个完整的新镜像，可它欠的验收票还没有写，下次复位是继续跑还是换回去的事，就看欠着的那笔验收票。

任何一笔补写失败了，类型都会改成 `BOOT_SWAP_TYPE_PANIC` 的取值（第 1368 与 1394 行，断点续做版在 `boot_complete_partial_swap` 的第 1433 与 1440 行，语义是一样的），PANIC 的下场咱们放到走不通的那一段讲。防降级的检查把升级拦下的时候（第 2075 到 2079 行），类型改回了 NONE，本次的槽尾一个也不动。覆盖模式 `MCUBOOT_OVERWRITE_ONLY` 把这整段挡在了编译门外（第 1359 与 1397 行的两个 `#ifndef`），覆盖完成了就没有 `copy_done` 可写，这也是写完票只在换版型升级里存在的边界。贴出的那一块覆盖范围之外还有一笔安全计数器的更新（门是 `MCUBOOT_HW_ROLLBACK_PROT`），它在贴块更靠后的位置，[回到可用旧版与拒绝未经允许的降级有什么区别](44-rollback-vs-anti-rollback.md)那一篇接手了它，本篇里咱们不展开。

## 验收票 image_ok：确认由应用写，没确认就由启动程序补

验收票的落笔人在三拨人里最特别，它要等到新版应用真的跑起来了才写得成。应用自测通过了（连上了服务器、外设齐了、业务跑通了，判据是应用自己的事），它调的就是 `boot_set_confirmed_multi`（`bootutil_public.c` 第 734 到 751 行），咱们把原文分两段贴出来。

```c
/**
 * Marks the image with the given index in the primary slot as confirmed.  The
 * system will continue booting into the image in the primary slot until told to
 * boot from a different slot.
 *
 * @param image_index       Image pair index.
 *
 * @return                  0 on success; nonzero on failure.
 */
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
```

```c

    rc = boot_set_next(fap, true, true);

    flash_area_close(fap);
    return rc;
}
```

它开的是主槽，咱们跟着它走，然后带着 true 与 true 进了 `boot_set_next`，回到请求那一段的活跃槽分支（第 541 到 553 行），`active` 为 true 的时候 `confirm` 被强制成 true（第 532 到 534 行），`magic` 是 GOOD 而 `image_ok` 还欠着，就补写下了验收票。第 546 到 549 行的注释专门交代了一个设计选择，`copy_done` 是故意不查的，为的是编程器灌进去的带填充镜像也能确认。底层的写入是 `boot_write_image_ok`（第 384 到 400 行），它往 `image_ok` 的偏移写下的就是一个 `BOOT_FLAG_SET`。验收票落了地以后，查表那一段的 REVERT 行再也不匹配（表里 `image_ok_primary_slot` 的位置要 UNSET 才匹配），下次复位启动程序看到的副槽尾是空的、主槽尾是齐的，三张表就全都对不上了，判出来的就是 NONE，安心地跑新版。启动程序这边的入口是 `swap_set_image_ok`（`boot/bootutil/src/swap_misc.c` 第 243 到 269 行），它与确认 API 的差别在于读了再写，只在当前是 `BOOT_FLAG_UNSET` 的时候落笔（第 262 到 264 行），已经确认的票它不会改掉，读出来是坏值的也不会被写成已置。

时间线的起点是测试镜像，它在主槽里跑过一次而没有人确认，主槽尾的 `copy_done` SET 加 `image_ok` UNSET 就把查表推向了 REVERT，它要的是回退旧版。回退不是一条独立的代码路，它就是一次普通的换版，只是方向反了过来（旧版从副槽回到主槽），类型上写的是 REVERT。把写完那一段的路径走到底，REVERT 命中了两个补写条件（第 1363 到 1370 行的 `image_ok` 与第 1391 到 1396 行的 `copy_done`），启动程序把两张票都补上了，注释在第 1360 到 1361 行写明了动机，换版完成以后 image_ok 必须显式地写，为的是免掉新的一次回退。补写这笔的意义拿时间线一摆就清楚，要是启动程序没有把主槽尾（这时是旧版）的 `image_ok` 补上，槽尾上留下的还是 SET 加 UNSET 的组合，下次复位又判出了一回 REVERT，机器就永远走在换回去的路上。补齐以后的主槽尾呈现完整且已确认的稳定态，也就是本篇开头说的终点状态。超时的事咱们照实说，MCUboot 只认槽尾的票而不计时，回退的触发只有复位，源码里找不到跑多久没人确认就算失败的策略。

## 走不通的四种情况

咱们看的头一种情况是副槽的镜像本身坏了，请求票还好好地待在槽尾上，签名、哈希或版本检查却过不了，`boot_validated_swap_type` 里的 `FIH_CALL(boot_validate_slot, ...)` 返回的不是成功（`loader.c` 第 768 到 779 行），类型降成了 FAIL，`boot_validate_slot` 的内部顺手把坏镜像整槽清了（第 681 到 693 行，注释说的意思是擦掉它免得以后反复验证）。分派进了 `case BOOT_SWAP_TYPE_FAIL`（第 2100 到 2112 行），FAIL 分支里的活只有一件，主槽的验收票由 `swap_set_image_ok` 来补。主槽尾归到了完整且已确认的状态，下次复位查表查出来的是 NONE，直接启动的还是旧版，副槽已经被擦空了，更新的请求作废了，应用与工具把上传与请求重新走一遍就好了。

第二种情况咱们见得不少，测试镜像跑了但没确认就复位，崩了、故意的、忘了都一样。下次复位 `boot_swap_type_multi` 读出的组合是主槽 `copy_done` SET 加 `image_ok` UNSET，对上的是 REVERT 那一行（`bootutil_public.c` 第 139 到 149 行的表，命中的是第 148 行），`loader.c` 第 1654 行的 `boot_validated_swap_type` 拿到的就是 REVERT，第 2081 到 2087 行的代码把它当成普通的换版来执行，走的方向是把旧版换回主槽，`boot_perform_update` 的尾部把 `image_ok` 与 `copy_done` 补齐（第 1363 到 1396 行）。旧版回到了主槽并被确认，新版回到了副槽，副槽尾在换版开工那一段里被整体清掉了，`magic` 与请求票都不在了，它不会再被误判成待测试的请求了，往后如果想再发一次请求的话，写 `magic` 与 `swap_info` 这两笔的活还是落在收到镜像的应用或工具手里。

第三种情况是对着 `magic` 坏了的槽发请求，读出来的 `magic` 既不是擦除态也不是正确的 16 字节标记，`boot_magic_decode`（`boot/bootutil/src/bootutil_misc.h` 第 19 到 26 行）比对不中时返回的就是 `BOOT_MAGIC_BAD`。咱们在这时调 `boot_set_next` 或者 `boot_set_pending`，代码走到的位置是 `bootutil_public.c` 第 576 到 583 行，活跃槽的返回值是 `BOOT_EBADVECT`，非活跃槽的返回值是 `BOOT_EBADIMAGE`，两个错误码的定义都在 `include/bootutil/bootutil_public.h` 第 107 到 115 行。请求被拒了，槽尾的一个字节都没动，DirectXIP 模式的另一份实现（第 649 到 652 行），只区分非活跃槽的 `BOOT_EBADIMAGE`。

第四种情况是补写失败了，换版本体完成了，任何一笔槽尾补写返回了非零（flash 写失败、校验失败之类），类型就被改成了 `BOOT_SWAP_TYPE_PANIC`。`context_boot_go` 在第 2118 到 2124 行打出 panic 的字样然后 `FIH_PANIC`，断点续做版的 `boot_complete_partial_swap`（第 1444 到 1450 行）是 `ASSERT(0)` 加 `while (1) {}` 的死循环。机器停在了启动程序里，启动的镜像一个也没有，这个选择是故意的，咱们把道理摆一下，槽尾已经写了一半，这时候要是跳进了任何镜像，下次复位时的状态就无法解释了，停在原地是更安全的选择。

## 终点、交接与证据

开头答应的终点咱们现在收回来，主槽尾的三张票齐全了，请求票 `swap_info` 在换版开工时从副槽尾抄写了过来，写完票 `copy_done` 与验收票 `image_ok` 都置位了，末尾的槽尾标记 `magic` 也是 GOOD，副槽尾全部回到了擦除态。走到这个状态的时候，三张表 `boot_swap_tables` 全部都不中了（`bootutil_public.c` 第 458 到 491 行），`boot_swap_type_multi` 返回的是 `BOOT_SWAP_TYPE_NONE`，启动程序直接启动主槽里已确认的镜像，槽尾的一个字节也不碰。

交接的三样咱们按清单报。接到的是副槽里躺好的完整镜像与被清空的副槽尾，主槽尾在交接前的四项是齐整的。改掉的是两槽内容的对调与主槽尾的多次写入，从 scramble 重置、抄来的请求、复制过来的验收票、换版总长到排在最后的 `magic`，再到换版完成后的写完票与按类型的验收票，确认路径里应用补的验收票发生在应用运行期，启动程序的职责里没有这笔写入。留给后面的是槽尾里的进度字节，它占的扇区数由擦除单位与换版算法决定，掉电以后从哪里读出断点归讲掉电续做的那一篇，覆盖与换版各自的保障归讲单槽重刷与双槽换版的那一篇。

本篇只看了源码，构建与运行咱们都没有做过，QEMU 与真正的开发板上都没有跑过它，引文全部是现取的，行号用 `grep -n` 与带行号的 `nl -ba` 核过，写完以后又抽查了三处。没核到位的事咱们列在下面，`MCUBOOT_SWAP_USING_SCRATCH` 仓内的兜底定义在 `bootutil_priv.h` 第 122 到 130 行，这个咱们核到了，Zephyr 一侧还有没有再显式映射一层笔者没查到，工作副本里只克隆了部分目录，Zephyr 的 mcumgr 库调 `boot_set_pending_multi` 的调用点没核到，mcumgr 是 Zephyr 侧的设备管理库，串口管理协议的实现就在它里面，核到的应用侧调用点只有串口的 `bs_set` 与 USB DFU 各一处，钩子的默认实现按通用行为写是不碰槽尾的，`boot_set_confirmed` 在主槽 `magic` 为擦除态的时候不写任何东西，在这个提交里它静默返回了 0。

本篇把三张票的落笔时刻与落笔人交代完了，篇名里的问题也就有了答案，三件事是分开写的，任何一刻掉了电都能从槽尾读出下一步。编八的第二篇是[Flash 擦写的最小单位怎样影响布局和更新顺序](40-flash-erase-units.md)，进度字节的位置怎么算归它接手，咱们到那里接着看。
