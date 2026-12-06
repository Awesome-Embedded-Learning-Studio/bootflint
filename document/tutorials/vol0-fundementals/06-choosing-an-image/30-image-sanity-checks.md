---
title: "30 · 长度、地址和平台匹配检查：什么样的镜像可以继续处理"
description: "跟着 MCUboot 读槽首的镜像头、静态检查与按编译策略三选一的地址检查，再看 U-Boot 的旧式头四查、解压缓冲上限与装载重叠检查，看完知道一份镜像要满足什么才有资格被继续处理。"
chapter: 5
order: 30
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - u-boot
  - image-header
---

# 长度、地址和平台匹配检查：什么样的镜像可以继续处理

候选清单在[候选怎么来：固定槽、设备扫描与启动菜单](28-where-candidates-come-from.md)那一篇里摊开的，那边的三条腿说的是三种候选的来源，来源交代了，验证的活留在后面，本篇咱们接它的头一半，答的就是标题里的问题，问题问的是什么样的镜像有资格被继续处理。咱们假设读到这里的人已经会 C 的基本语法，前面几篇里的槽位与换版类型都见过了，手边备好了两份工作副本，都是浅克隆的副本，取的是某一个提交的快照，因为它把历史与子模块都省掉了。

本篇咱们读两条腿，一条是 MCUboot 的源码线，另一条是 U-Boot 的。MCUboot 咱们在讲候选的那一篇里见过，它是一个开源的启动程序库，管的是固件镜像的校验、选择和换版，它底下要配的是一个移植层，咱们取的提交是 `e78d55046bc3`，MCUboot 的腿从槽首读头开始，走到整镜像验证的入口为止，哈希与签名的本体归下一篇。U-Boot 的腿从格式探测走到装载阶段的长度上限与重叠检查为止，咱们取的提交是 `40bafcab3bea`。行号都对着两份副本各自的提交，本篇只读了源码，两边咱们都没有构建过。

镜像头是镜像开头自带的一段自述数据，装载程序不解析本体就把头读走了。MCUboot 的头是 32 字节的小端结构，里面没有体系结构的字段，所以篇名里的平台匹配在 MCUboot 腿上落成地址的比对。U-Boot 的旧式头是 64 字节的大端结构，体系结构是显式的字段，检查拿的就是字段对表，两条腿的分工咱们在沿途会反复对上。路径咱们顺带交代一句，MCUboot 在咱们取的提交里没有叫 `src/image.c` 的文件，头部的静态检查落在 `bootutil_loader.c` 与 `bootutil_priv.h`，整镜像验证的入口在 `image_validate.c`，咱们引用时按实际位置走。

## 两个镜像头，32 字节与 64 字节

咱们拿 MCUboot 的头开路，出处是 `boot/bootutil/include/bootutil/image.h` 第 166 到 176 行的结构体定义，写的是公共的定义，没有配置的前提。头是八个字段的 32 字节结构，`ih_magic` 是魔数（头里标识格式的固定常量），全平台用的都是 `0x96f3b83d`，它不编码任何的平台信息。剩下的字段咱们一个个认，装载地址写在 `ih_load_addr` 里，头自身的长度写在 `ih_hdr_size` 里，受保护 TLV 区的长度写在 `ih_protect_tlv_size` 里（TLV 指类型、长度、值这样的三元组，MCUboot 把元数据放在了里面，本篇咱们只消费它的长度），镜像本体的长度写在 `ih_img_size` 里而且不含头，三段合起来就是后面尺寸校验的输入。

标志位 `ih_flags` 里本篇用得到的有四个，`IMAGE_F_NON_BOOTABLE` 表示的是镜像不可启动（`image.h` 的第 64 行），`IMAGE_F_ROM_FIXED` 声明的是固定的运行地址（第 76 行），加密与压缩标志（第 62、81 行）决定了镜像声明的形态。版本号的位置在 `ih_ver` 里，结构体的末尾还有一个填充字段，大小的静态断言在第 202 到 203 行，它保证了实际大小与 `IMAGE_HEADER_SIZE`（第 55 行）一致。魔数常量本身的定义在第 49 行，咱们到下一节才会用到它。

U-Boot 的旧式头在 `include/image.h` 的第 322 到 339 行，名字叫 `struct legacy_img_hdr`（mkimage 工具生成的传统格式的头），注释写明了全部数据是网络字节序，也就是常说的大端。十二个字段咱们一个个过，`ih_magic` 的值是 `0x27051956`（第 316 行），`ih_hcrc` 与 `ih_dcrc` 是头与数据的循环冗余校验（CRC 属于校验和的一种），数据长度的位置在 `ih_size` 里，装载地址与入口地址分别放在 `ih_load` 与 `ih_ep` 里。单字节的 `ih_os`、`ih_arch`、`ih_type`、`ih_comp` 是四张分类表的索引，体系结构的取值就在其中，从第 114 行起的枚举里来，ARM 对应的值是 2。时间戳与名字的两格也在头里，`ih_time` 记的是镜像生成的时刻，`ih_name` 留了 32 字节给镜像的名字，本篇的检查不看它们，位置咱们点到就算交了底。多字节字段的读取都经过第 958 到 969 行的字节序转换宏，单字节的字段不经转换照原样读，咱们读多字节时按大端理解就行。

两个头摆在一起看的时候，差别就出来了，MCUboot 靠地址的检查保证镜像属于正确的槽，U-Boot 靠头里的字段直接对表，而且 MCUboot 的魔数不分平台，U-Boot 的体系结构字段分平台，分工的两头咱们在地址检查与四查的小节里各自展开。

## 头读进来，静态检查过四道门

检查的原料是头，所以咱们从读头看起。启动时读进内存的是每个槽的头，入口函数是 `bootutil_loader.c` 第 114 到 151 行的 `boot_read_image_headers`，读的动作每个槽各做一次，平台钩子愿意的话可以接手，返回了常规值才走默认的读取。读失败的处理按编译策略分岔，DIRECT_XIP 的路线是不搬镜像，RAM_LOAD 的路线是把镜像拷进 RAM，两种策略下两个槽都有启动的资格，坏槽的头清了零，循环就继续走了，默认换版策略下第 0 槽的读失败是致命错误，直接就返回了，其余的槽在 `require_all` 未设时容忍，读不出来的槽留给后面的检查去排除。读头的本体按换版策略分了三份（`swap_scratch.c` 的第 1137 行起、`swap_move.c` 的第 94 行起、`swap_offset.c` 的第 100 行起），咱们只核了函数名与起始行，正文按读 32 字节头理解就够了。

槽是空的这件事不算错，咱们要看 MCUboot 怎么区分空与坏，出处是 `bootutil_loader.c` 第 52 到 67 行的 `boot_check_header_erased`，它拿的是魔数的四个字节，问的是 flash 算不算擦除态，算的话就返回真，意思说的是这里没有候选，而不是候选不合格。

候选的头在 `boot_check_header_valid` 过四道门，咱们把原文贴出来，出处是 `bootutil_loader.c` 的第 69 到 112 行，加密分支看的是 `MCUBOOT_ENC_IMAGES`，压缩分支看的是 `MCUBOOT_DECOMPRESS_IMAGES`（第 87、99 行）：

```c
bool
boot_check_header_valid(struct boot_loader_state *state, int slot)
{
    const struct flash_area *fap = NULL;
    struct image_header *hdr;

    fap = BOOT_IMG_AREA(state, slot);
    ASSERT(fap != NULL);

    hdr = boot_img_hdr(state, slot);
    if (hdr->ih_magic != IMAGE_MAGIC) {
        return false;
    }

    if (!bootutil_image_hdr_sizes_valid(hdr, fap, BOOT_CURR_IMG(state))) {
        return false;
    }

#if !defined(MCUBOOT_ENC_IMAGES)
    if (IS_ENCRYPTED(hdr)) {
        return false;
    }
#else
    if ((hdr->ih_flags & IMAGE_F_ENCRYPTED_AES128) &&
        (hdr->ih_flags & IMAGE_F_ENCRYPTED_AES256))
    {
        return false;
    }
#endif

#if !defined(MCUBOOT_DECOMPRESS_IMAGES)
    if (IS_COMPRESSED(hdr)) {
        return false;
    }
#else
    if ((hdr->ih_flags & IMAGE_F_COMPRESSED_LZMA1) &&
        (hdr->ih_flags & IMAGE_F_COMPRESSED_LZMA2))
    {
        return false;
    }
#endif

    return true;
}
```

四道门咱们按顺序数，魔数查的是与 `IMAGE_MAGIC` 的相等（第 79 行），尺寸查的是通过与否（第 83 行的展开在下一段），没开加密支持时不许出现加密的标志（第 87 到 90 行），开了的话也不许同时声明 AES128 与 AES256（第 92 到 96 行），压缩的同款约束在第 99 到 108 行。任何一项不过就返回了假，调用方的处理是把整个槽当作无效，所以咱们问的是镜像自述的形态，认不认得由咱们手里的这个启动程序说了算。

尺寸的检查在头文件里，咱们翻到 `boot/bootutil/src/bootutil_priv.h` 第 457 到 499 行的 `bootutil_image_hdr_sizes_valid`，它做了三件事，头自身的长度不许小于 32（第 476 到 478 行），镜像长加头长的和，再加受保护的 TLV 长度（第 480、489 行），总和必须严格小于槽的大小（第 494 到 496 行）。开了解压支持且副槽镜像确实要解压时，受保护 TLV 不计入求和（第 484 到 492 行的编译分支）。加法走的是第 443 到 455 行的 `boot_u32_safe_add`，它拿减法做了预判，在加以前减了一下，回绕的路就探出来了，两个正数加出负数的可能堵住了，因为损坏或恶意构造的头最爱把长度填成 `0xFFFFFFFF` 这样的值来绕过边界。

它的调用有两处，`boot_check_header_valid`（`bootutil_loader.c` 的第 83 行）与整镜像验证入口的开头（`image_validate.c` 的第 265 行），静态检查与整镜像验证各查了一次，而且规则一致，咱们在槽级调度的小节里会再碰见它。

## 槽级调度串到整镜像验证的入口

一个槽的验证总管是 `boot_validate_slot`（`boot/bootutil/src/loader.c` 第 574 到 750 行），咱们把它走过的岔口理一遍。头是擦除态或者带着 `IMAGE_F_NON_BOOTABLE` 的标志，按没有可启动镜像返回了 `FIH_NO_BOOTABLE_IMAGE`（第 592 到 627 行），换版策略下它顺手把残留的槽尾清掉（第 606 行），源码注释解释这是防擦除中途掉电留下半擦的槽尾挡住后续升级。头无效的情形在第 668 到 670 行记下了 `FIH_FAILURE`，头有效就进了整镜像验证，平台钩子愿意的话可以接手，否则交给了 `boot_check_image`（第 672 到 676 行），验证不过的失败与头无效在出函数以前走的是同一段公共出口，出口把失败统一改写成没有可启动镜像的值再交出去，行号咱们留在走不通那一段念。返回值分派给换版类型的那一步，本节讲验证时机的那一段咱们再收回来。

`boot_check_image` 在加密未开 RAM 装载时取的是密钥（`bootutil_loader.c` 第 173 到 184 行），然后调的是 `bootutil_img_validate`（第 186 到 187 行），整镜像验证的入口就是它。它把尺寸校验重做了一遍（`image_validate.c` 第 265 到 268 行），做完哈希（第 271 到 274 行的本体归下一篇），再拿 TLV 区的总长与该策略下的镜像可用上限比对（第 312 到 316 行），超限的报文是 `TLV beyond image size`。上限由 `bootutil_max_image_size` 按策略给出（`bootutil_misc.c` 的第 371 到 392 行），单槽配置给的是槽尾状态区的起点，换版三策略（scratch、move、offset 三个文件对应的三种换版算法）给的是该策略下的数据区容量，覆盖走的编译门是 `MCUBOOT_OVERWRITE_ONLY`（全册统一叫重刷），它与 DIRECT_XIP、RAM_LOAD 是一路的，给的都是槽尾 `swap_info` 字段的偏移。咱们要交代一句，换版分支引用的 `app_max_size` 定义链没有采完，正文就写到容量为止了，算式就不给了。

验证的时机咱们单独看，它住在 `boot_validated_swap_type`（`loader.c` 的第 761 到 785 行），条件编译把整个函数包了起来（第 752、785 行），生效的前提是不选 DIRECT_XIP，也不走 RAM_LOAD 的路线。上一篇的查表说出了换版类型，类型落在要升级的一侧（`BOOT_IS_UPGRADE` 的值为真）才去细看副槽里的镜像合不合格，验证返回了 `FIH_NO_BOOTABLE_IMAGE` 就把类型压回 `BOOT_SWAP_TYPE_NONE`，返回了 `FIH_FAILURE` 才定成 `BOOT_SWAP_TYPE_FAIL`（第 773 到 780 行），能漏到这里拿 FAIL 的只有读失败一类直返的，头无效与整镜像验证不过的失败在 `boot_validate_slot` 内部就被公共出口改写成了没有可启动镜像（第 692 行），然后交回[原地执行、搬入内存或解压：怎样安排地址并避免覆盖](../05-loading-images/27-xip-ram-load-and-decompress.md)与讲候选来源那一篇采过的分发处（调用点在 `loader.c` 的第 1654 行，落在 `boot_prepare_image_for_update` 的体内）。候选判定与资格审查是分开的两步，查表说值得换的时候，才轮到本篇的检查说话。主槽的验证在另一处，`boot_perform_update` 的 `MCUBOOT_BOOTSTRAP` 分支（第 1340 到 1351 行）也验一次主槽，验的时机在决定复制还是交换以前。

还有一处咱们只报位置，`boot_validate_slot` 第 649 到 667 行有版本下限的检查，放行它的是 `MCUBOOT_OVERWRITE_ONLY` 加 `MCUBOOT_DOWNGRADE_PREVENTION` 两个配置，它调的是 `boot_compare_version`，展开的活归[回到可用旧版与拒绝未经允许的降级有什么区别](../08-update-power-loss-recovery/44-rollback-vs-anti-rollback.md)接手。

## 地址检查三选一

MCUboot 的头里没有体系结构的字段，平台匹配的问题于是换个问法，问的是镜像想在哪跑，咱们再看它实际会在哪跑，而答案取决于编译策略，所以检查按策略三选一。两个地址检查的配置项都在 `boot/zephyr/Kconfig` 第 1497 到 1520 行，两个的名字是 `MCUBOOT_CHECK_HEADER_LOAD_ADDRESS` 与 `MCUBOOT_VERIFY_IMG_ADDRESS`，后者标了弃用，DIRECT_XIP 与 RAM_LOAD 的检查，在下面的段落里各自展开。两个配置管的是同一段比对，副槽落点的检查整块由它们合围的编译门守着（`loader.c` 的第 694 到 695 行），两个都开的时候听新配置的，比对值的来路由它定。

换版策略下副槽的镜像换过去是要在主槽的地址上跑的，咱们看 `boot_validate_slot` 里管地址的块，出处是 `loader.c` 的第 696 到 710 行，它算出的是主槽的地址区间，取值的路有两条可以走，`MCUBOOT_CHECK_HEADER_LOAD_ADDRESS` 开着就直接用头里的 `ih_load_addr`（第 714 行），否则从镜像体的 `ih_hdr_size + RESET_OFFSET` 处读出复位向量（第 716 到 724 行），读失败的话返回 `FIH_NO_BOOTABLE_IMAGE`，`RESET_OFFSET` 是移植层提供的宏，定义点咱们没有采。比对不合格的处理咱们贴原文（`loader.c` 的第 730 到 746 行）：

```c
        if (internal_img_addr < min_addr || internal_img_addr >= max_addr) {
            BOOT_LOG_ERR("Binary in secondary slot of image %d is not designated for the primary slot",
                         BOOT_CURR_IMG(state));
            BOOT_LOG_ERR("Erasing image from secondary slot");

            /* The vector table in the image located in the secondary
             * slot does not target the primary slot. This might
             * indicate that the image was loaded to the wrong slot.
             *
             * Erase the image and continue booting from the primary slot.
             */
            boot_scramble_slot(fap, slot);
            fih_rc = FIH_NO_BOOTABLE_IMAGE;
            goto out;
        }
    }
#endif
```

咱们对着贴出的原文把结果说清，落点说的是镜像自报的执行地址，落到了主槽区间 `[min_addr, max_addr)` 的外面，两条日志就打出来了，副槽被 `boot_scramble_slot` 擦掉了，返回的值是 `FIH_NO_BOOTABLE_IMAGE`。整块只在副槽做（第 703 行的判断），但是宁可擦掉也不换，因为落点不对说明镜像传错了槽。地址的比对是 MCUboot 里最接近平台匹配的一处，Kconfig 的帮助文本（第 1515 到 1520 行）还说明了不开它时的后果，错传的镜像会被换进主槽，然后起不来了。

DIRECT_XIP 的策略不搬镜像，镜像在哪个槽就在哪儿的地址上跑，所以约束反过来压在镜像自己的声明上。咱们看 `boot_rom_address_check`（`loader.c` 第 540 到 563 行），整个函数包在 `MCUBOOT_DIRECT_XIP` 的条件里，它拿 `IMAGE_F_ROM_FIXED` 声明的 `ih_load_addr` 与本槽的实际偏移比对，声明了而地址不符就打一条警告并返回 1，调用点（第 2554 到 2562 行）把它从候选的名单里除名，`slot_available` 置了假，活动槽清成了空，然后看的是另一个槽。咱们要把语义说清，返回值非零表示的是跳过候选，而不是验证失败。没声明 `IMAGE_F_ROM_FIXED` 的镜像不受此查（第 551 行的条件短路）。

RAM_LOAD 的做法是把镜像从 flash 拷进 RAM 再跑，装载目的地址要过的是可执行 RAM 的资格审查，把关的是 `boot_verify_ram_load_address`（`boot/bootutil/src/ram_load.c` 第 66 到 106 行），整个文件包在 `MCUBOOT_RAM_LOAD` 的条件里。可执行 RAM 的区间按 `MULTIPLE_EXECUTABLE_RAM_REGIONS` 分岔取（第 77 到 88 行），默认用的是 `IMAGE_EXECUTABLE_RAM_START` 与 `IMAGE_EXECUTABLE_RAM_SIZE`，两个宏的提供方是移植层，定义点咱们没有采。边界判定咱们贴原文（`ram_load.c` 的第 90 到 106 行）：

```c
    img_dst = state->slot_usage[BOOT_CURR_IMG(state)].img_dst;
    img_sz = state->slot_usage[BOOT_CURR_IMG(state)].img_sz;

    if (img_dst < exec_ram_start) {
        return BOOT_EBADIMAGE;
    }

    if (!boot_u32_safe_add(&img_end_addr, img_dst, img_sz)) {
        return BOOT_EBADIMAGE;
    }

    if (img_end_addr > (exec_ram_start + exec_ram_size)) {
        return BOOT_EBADIMAGE;
    }

    return 0;
}
```

咱们把三处违规合起来看，返回的都是 `BOOT_EBADIMAGE`，目的地址不许低于可执行 RAM 的起点（第 93 到 95 行），目的地址加镜像长用的是前面的溢出安全加法求和（第 97 到 99 行），尾地址不许越过可执行 RAM 的终点（第 101 到 103 行）。镜像装哪儿由别处决定（`img_dst` 来自槽的使用状态），这里只验的是边界，多 RAM 区的配置查询失败时返回 `BOOT_EBADSTATUS`。三种策略凑齐了，地址检查的答案各不相同，但是问题都是同一个，镜像到得了它该到的地方吗。

## U-Boot 的格式探测与旧式头四查

U-Boot 腿的起点比 MCUboot 靠后一点，镜像已经在内存里了，咱们要看的是格式认不认，认了才谈合不合格。`bootm_find_os`（`boot/bootm.c` 第 340 行起）调 `boot_get_kernel`（同一文件的第 127 行起），后者按格式分发了（分发表在第 171 行起），旧式的格式进了 `image_get_kernel`（第 71 行起）做逐项检查。格式怎么认出来的，咱们看 `genimg_get_format`（`boot/image-board.c` 第 252 到 270 行），它靠的是魔数，旧式的魔数对上了就返回旧式，设备树的头对上了就返回 FIT（U-Boot 的一种镜像格式，描述写在设备树的结构里），Android 的头对上了就返回 Android，全都不对的话返回无效。旧式的格式由 `CONFIG_LEGACY_IMAGE_FORMAT` 放行（`boot/Kconfig` 第 1132 到 1140 行），默认是开着的，开了 `FIT_SIGNATURE` 或 `TI_SECURE_DEVICE` 的话默认就是关闭，帮助文本说明这是防无签名的镜像被装进去。

进了旧式的格式，四查就一字排开了，咱们把 `image_get_kernel` 的原文贴出来（`boot/bootm.c` 第 71 到 108 行）：

```c
static struct legacy_img_hdr *image_get_kernel(ulong img_addr, int verify)
{
	struct legacy_img_hdr *hdr = (struct legacy_img_hdr *)img_addr;

	if (!image_check_magic(hdr)) {
		puts("Bad Magic Number\n");
		bootstage_error(BOOTSTAGE_ID_CHECK_MAGIC);
		return NULL;
	}
	bootstage_mark(BOOTSTAGE_ID_CHECK_HEADER);

	if (!image_check_hcrc(hdr)) {
		puts("Bad Header Checksum\n");
		bootstage_error(BOOTSTAGE_ID_CHECK_HEADER);
		return NULL;
	}

	bootstage_mark(BOOTSTAGE_ID_CHECK_CHECKSUM);
	image_print_contents(hdr);

	if (verify) {
		puts("   Verifying Checksum ... ");
		if (!image_check_dcrc(hdr)) {
			printf("Bad Data CRC\n");
			bootstage_error(BOOTSTAGE_ID_CHECK_CHECKSUM);
			return NULL;
		}
		puts("OK\n");
	}
	bootstage_mark(BOOTSTAGE_ID_CHECK_ARCH);

	if (!image_check_target_arch(hdr)) {
		printf("Unsupported Architecture 0x%x\n", image_get_arch(hdr));
		bootstage_error(BOOTSTAGE_ID_CHECK_ARCH);
		return NULL;
	}
	return hdr;
}
```

四查的顺序咱们照代码数，魔数的检查在第 75 到 79 行，失败打的是 `Bad Magic Number`，头部的 CRC 在第 82 到 86 行，报文打的是 `Bad Header Checksum`，数据区的 CRC 在第 91 到 99 行，只在 `verify` 为真的时候做，失败打的是 `Bad Data CRC`，成功打的是 `OK`，体系结构的检查在第 102 到 106 行，报文打的是 `Unsupported Architecture 0x%x`。任何一查失败就返回了空指针，咱们再往下看调用方怎么接。`verify` 的来源是环境变量，第 288 行的赋值是 `images.verify = env_get_yesno("verify")`，它没设时返回什么咱们没有核到，所以默认开不开这里不下断言。体系结构的检查排在最后不是随手排的，对表要对的是好头，头 CRC 不过就对的是坏数据。

平台对表的半边在两个内联函数里，咱们把它们并排看了，`image_check_target_arch`（`include/image.h` 第 1090 到 1098 行）包在 `#ifndef USE_HOSTCC` 的条件里，宿主的工具不含它，它拿本架构编译时定好的 `IH_ARCH_DEFAULT` 去调 `image_check_arch`，ARM 上的默认值在 `arch/arm/include/asm/u-boot.h` 第 26 到 31 行按 `CONFIG_ARM64` 取 `IH_ARCH_ARM` 或 `IH_ARCH_ARM64`。`image_check_arch`（第 1070 到 1077 行）有两个特殊的分支，sandbox（U-Boot 跑在开发电脑上的构建变体）的构建放行一切体系结构（第 1073 到 1074 行），32 位 ARM 的镜像允许喂给按 ARM64 编译的 U-Boot（第 1076 行），注释说明这是迁移期留下的宽容。与 MCUboot 对照着看的话，U-Boot 靠头里显式的 `ih_arch` 字段直接对表，MCUboot 靠的是落点地址的间接保证。

四查全过的头拿到了继续处理的资格，咱们把通过者的去向跟着看一遍，`boot_get_kernel` 把它复制一份存进 `images->legacy_hdr_os_copy` 里防后续的解压覆盖（第 200 到 208 行），`bootm_find_os` 把 type、comp、os、arch、end、load 六项装进了 `images.os`（第 362 到 376 行），`ih_os` 超出了枚举的范围会报 `Unsupported OS type`（第 368 到 371 行）。拿不到有效头的路也交代一下，`boot_get_kernel` 返回的是 `-EINVAL`（第 177 到 178 行），`bootm_find_os` 打出了 `ERROR %dE: can't get kernel image!` 并放弃（第 353 到 358 行）。

## 两个 CRC，其中一个可以跳过

咱们把两个 CRC 翻出来看，它们的本体不在 `bootm.c` 里，所以值得单开一节。头 CRC 在 `boot/image.c` 第 231 到 244 行的 `image_check_hcrc`，覆盖的是整个 64 字节的头，算的时候把头里的 CRC 字段自己清零再算（第 237 到 241 行），对上头里存的值才算过。数据 CRC 在第 246 到 253 行的 `image_check_dcrc`，覆盖的是 `ih_size` 声明的数据区（头之后的整段），用的是分块版本 `crc32_wd` 按块喂，块的间隙里喂了看门狗。两个都是 32 位的 CRC，防的是意外损坏，防不了的是故意伪造，伪造要靠签名的机制，归的是下一篇。

可以跳过的是数据 CRC，`verify` 为假的时候四查只剩三查也能过，因为 CRC 是完整性的检查，按需的话就可以关。分界线咱们点到为止，它通向下一篇要讲的哈希与签名。

## 解压缓冲的上限与装载区间的重叠

过了四查的镜像开始装载，咱们跟的是 `bootm_load_os`（`boot/bootm.c` 第 772 到 858 行），解压缓冲的长度取 `CONFIG_SYS_BOOTM_LEN`（第 781 行），配置的定义在 `boot/Kconfig` 第 1178 到 1188 行，默认值分了三档，给 128 MiB 的是 PPC、ARM64 与 RISCV，x86 与 `i.MX6/7` 给的是 16 MiB，其余的给 8 MiB。不压缩且原地跑的镜像不搬动，长度是不查的（`image_decomp` 第 463 到 464 行），不压缩但要搬动的，数据长超过了缓冲长就报 `-ENOSPC`（第 465 到 468 行）。头里声明的长度已经过了数据 CRC，但是解压出来实际占多大是另一回事，缓冲上限把失控的解压挡住了。

超限的报文由 `handle_decomp_error` 判型（`boot/bootm.c` 第 641 到 672 行），`-ENOSPC` 或 gzip 的缓冲错误判成镜像太大，按上限的来源打两种提示之一，全局的上限打 `Image too large: increase CONFIG_SYS_BOOTM_LEN`（第 651 到 660 行），随后打了 `Must RESET board to recover`，返回的是 `BOOTM_ERR_RESET`（第 661 到 672 行）。算法没有编进构建的时候返回 `-ENOSYS`，只报 `Unimplemented compression type %d` 而不复位（第 527 到 529、647 到 649 行）。noload（不压缩的存放方式）的内核还有一条按压缩流自报尺寸或 8 倍估算的动态缓冲路径（第 800 到 847 行），咱们只核了概貌，8 倍系数的依据没有逐行采，提一句就算交代过了。

重叠检查管的是另一类危险，搬过去会不会把还没搬完的源数据压了。`bootm_load_os` 的末尾（第 868 到 887 行）算出装载的目的区间与镜像原来的落点区间，两者交叠的时候分两种处理，旧式头已验证存在（`legacy_hdr_valid` 的值为真，前面复制的副本安然无恙）就返回了 `BOOTM_ERR_OVERLAP`，多组件的镜像加打一条 WARNING，`do_bootm_states` 把返回值清成了 0，往下的路就继续走了（第 1252 到 1256 行），OS 留在了原地。FIT 等新格式的头被覆盖了就救不回来，打的是 `must RESET the board to recover`，返回的就成了 `BOOTM_ERR_RESET`（第 882 到 886 行）。不压缩且目的地址就是原地址的情形不查重叠（第 868 行）。ramdisk、设备树与 OS 的重叠由 `check_overlap` 单独查（第 502 到 521 行），判定用的是三段区间的相交，返回的是 `-EXDEV`，它在状态机里的调用时机咱们没有采，这里照实交代了。

## 走不通的时候

咱们摆的头一种情形是空卡座，副槽被写进了非 MCUboot 格式的数据，魔数对不上 `IMAGE_MAGIC` 的值，而上一篇的查表恰好判定要升级，这时 `boot_check_header_valid` 返回的是假，四道门的本体在 `bootutil_loader.c` 第 69 到 112 行。`boot_validate_slot` 在第 668 到 670 行把这个失败记成了 `FIH_FAILURE`，出函数以前它还要走一段公共的出口。

出口的次序咱们按行念，控制台在第 683 行打出的就是 `Image in the secondary slot is not valid!`（格式串里的槽名在副槽情形填的是 secondary），`boot_scramble_slot` 在第 687 行把副槽擦掉了，第 692 行把返回值改成了 `FIH_NO_BOOTABLE_IMAGE` 再出函数。`boot_validated_swap_type` 拿到的就是没有可启动镜像的返回值，类型在第 775 到 776 行压回了 `BOOT_SWAP_TYPE_NONE`，主槽的启动照常进行，代价就是下次的升级要重新上传。

咱们再看尺寸，它的自述也能撒谎，`ih_img_size`、`ih_hdr_size`、`ih_protect_tlv_size` 三段之和超过了槽的大小，或者求和的过程 32 位回绕，人为改过的头字段与写坏的镜像都可能触发它，`bootutil_image_hdr_sizes_valid` 在第 480、489 或 494 行返回了假，后续走的是同一条擦槽退回的路，回绕的路被减法预判封住了。

落点的撒谎咱们摆在第三种，`MCUBOOT_CHECK_HEADER_LOAD_ADDRESS` 开着而副槽镜像自报的落点在主槽区间之外，典型原因是把给一个镜像的更新传给了另一个镜像的副槽，第 730 到 744 行打出了两条日志，擦掉了副槽，返回的是 `FIH_NO_BOOTABLE_IMAGE`，退回的路径与前面相同，Kconfig 的帮助文本说明了不开它时的后果，错传的镜像会被换进主槽，然后起不来了。

U-Boot 侧咱们也摆几种。装载地址处的数据不是旧式的格式，比如裸内核的 Image 没有套 mkimage 的头，`genimg_get_format` 返回的是无效，或者认成了别的格式，认成了旧式时 `image_get_kernel` 打出 `Bad Magic Number`，返回的是空指针，`boot_get_kernel` 返回的是 `-EINVAL`，控制台打出了 `ERROR -22E: can't get kernel image!`（U-Boot 沿用 Linux 的 errno 表，`EINVAL` 的值是 22，加负号就是打出来的 -22），bootm 命令返回了 1，装载和跳转都不做了，控制台回到了命令行。

咱们摆的下一种是体系结构不匹配，头部的 CRC 正确而 `ih_arch` 不是本架构的默认值，比如 MIPS 的镜像喂给 ARM 板，`image_get_kernel` 在第 102 到 106 行打出的是 `Unsupported Architecture 0x%x`，返回了空指针，随后走的是同一条 `-EINVAL` 的路，例外是两条放行的路，ARM 的镜像喂 ARM64 板与 sandbox 的构建都放行。

咱们再摆解压超限的情形，解压出的长度到了缓冲上限，`handle_decomp_error` 打出了 `Image too large: increase CONFIG_SYS_BOOTM_LEN` 与 `Must RESET board to recover`，返回的是 `BOOTM_ERR_RESET`，`do_bootm_states` 据此走了失败的出口，bootm 就退出了，板子要按提示复位了才能恢复。

咱们摆的最后一种是区间交叠，装载地址与存放地址不同而交叠的时候，旧式头的副本还在，多组件的镜像打了一条 WARNING，返回的是 `BOOTM_ERR_OVERLAP`，`do_bootm_states` 把它清成 0 继续执行后续的状态，OS 留在了原地被启动，对照是新格式头没有副本的保险，同类的重叠直接要求复位。

## 终点与交接

走到终点咱们分开数，MCUboot 的腿上，`boot_validate_slot` 返回的有三支，验证成功的一支、没有可启动镜像的一支，加上读失败一类漏网直返的 `FIH_FAILURE` 一支。换版类型由 `boot_validated_swap_type` 按支定了下来，返回没有可启动镜像的就压成了 `BOOT_SWAP_TYPE_NONE`，漏网的失败定成 `BOOT_SWAP_TYPE_FAIL`，验证成功就维持上一篇查表的结果（第 773 到 780 行），交回讲地址安排与候选来源的那两篇采过的分发处（调用点在 `loader.c` 的第 1654 行，落在 `boot_prepare_image_for_update` 的体内），通过静态检查的镜像站到了整镜像验证的入口前。U-Boot 的腿上，过四查的头带着六项参数进了装载，装载再过长度上限与重叠的检查，然后就进入完整性的链。

改了什么咱们照实对，MCUboot 腿写 flash 的动作只有判定不可用之后的擦槽与清残留槽尾，擦槽用的是 `boot_scramble_slot`（调用行在第 659、687、741 行），槽尾的清理在第 606 行，通过验证的话不改任何状态。U-Boot 腿的检查本身只读，内存被写入是从装载开始的，检查通过了以后，头副本与 `images.os` 也进了内存，出处落的是第 200 到 208、365 到 375 行。

上一篇的结尾说验证归后面几篇，本篇答的是够格的那一半，标准咱们数成了三样，自述的合理靠魔数、尺寸与标志，落点的正确靠三选一的地址检查，头身的完好靠 CRC。内容真伪的另一半是哈希与签名，归的是下一篇，版本下限检查的展开归讲回退与拒绝降级的那一篇，交接约定的对表在[交接约定从哪里查：寄存器、执行权限、地址映射与内存归属](../07-handing-over/33-handover-contracts.md)里，跳转的活归[Cortex-M 怎样切换向量表和栈，再进入应用的启动代码](../07-handing-over/34-cortex-m-jump-to-app.md)的那一篇里。

## 证据与没核到的事

证据咱们照实报，本篇只看了源码，构建是咱们没有做过的，QEMU 与真正的开发板上咱们没有观察过任何一次检查的判定，真实的坏镜像被拒、真槽地址的比对、真解压超限的表现都没有运行的证据。有几件事咱们核不到，列成了清单放在这里。

- `boot_read_image_header` 按换版策略的三份实现咱们只核了函数名与起始行（`swap_scratch.c` 第 1137 行起、`swap_move.c` 第 94 行起、`swap_offset.c` 第 100 行起），三份的读取差异没有逐行采。
- 换版三策略分支引用的 `app_max_size` 定义链咱们没有采完，正文按该策略下的数据区容量表述，不给算式。
- `IMAGE_EXECUTABLE_RAM_START`、`IMAGE_EXECUTABLE_RAM_SIZE`、`RESET_OFFSET` 的定义点在各移植层头文件里，咱们没有采。
- `boot_scramble_slot` 的本体咱们没有采，擦除的具体方式不作断言。
- `check_overlap` 在状态机里的调用时机咱们没有采，正文只交代了判定与返回值的口径。
- `env_get_yesno` 未设置时的返回语义咱们没有核到，`verify` 默认开不下断言。
- noload 动态缓冲路径的 8 倍估算系数咱们只核了概貌，依据没有逐行采。
- FIT 的对应检查与 booti 的检查链咱们没有采，booti 是启动裸内核 Image 的命令，正文以旧式头为主，FIT 只在格式探测处一句带过。

四道门与四查都走完了，MCUboot 侧的镜像带着自述合理、落点正确的资格到了整镜像验证的入口前，U-Boot 侧的头带着 CRC 的背书进了装载，但是自述与内容对不对得上还没有验，从 CRC32 到 RSA 验签的链，咱们下一步去[CRC、哈希和数字签名分别检查什么](31-crc-hash-signature.md)里看。
