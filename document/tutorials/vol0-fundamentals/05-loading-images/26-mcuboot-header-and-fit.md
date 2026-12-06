---
title: "26 · MCUboot 镜像头与 U-Boot FIT：怎么描述固件和附带的启动数据"
description: "跟着 MCUboot 的镜像头与 TLV 属性尾巴走一遍自述的读法，再对照 U-Boot FIT 的容器身份与属性搬运，结尾把定长头与开放树摆在一起。"
chapter: 5
order: 26
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - u-boot
  - fit
  - tlv
---

# MCUboot 镜像头与 U-Boot FIT：怎么描述固件和附带的启动数据

上一篇咱们停在[裸二进制、ELF 与 EFI 可执行文件：怎么确定装载范围和入口](25-binary-elf-and-pe-images.md)的结尾，那里的收尾把三种入口形态对照过了，装载范围与入口各有各的出处。本篇往前多问了一步，问的是镜像除了范围与入口，还要怎么说清自己是谁，附带的数据与校验材料放在哪，这一问咱们拿两份材料来答。

本篇读的是两个项目。MCUboot 是一个开源的启动程序库，管固件镜像的校验、选择和换版，底下配的是一层移植层（`docs/design.md` 把它分成库与移植层两个包），咱们取的提交是 `e78d55046bc3`，它给的答案是一份三段拼接的二进制镜像，32 字节的头加上镜像体，再往后跟的是一串 TLV 属性，TLV 说的就是 type-length-value，一项属性由四个字节的头与一段数据组成。U-Boot 的提交是 `40bafcab3bea`，它的 FIT 是一棵设备树（device tree）形状的容器，设备树是嵌入式世界用来描述数据布局的树形结构，二进制的形态叫 FDT，构建时由 `.its` 的文本经 mkimage 编成 `.itb` 文件，mkimage 是 U-Boot 的打包工具。行号全部对着两份工作副本各自的提交，本篇只读了源码，哪一边咱们都没有构建过。

读法咱们说一句就开工，MCUboot 的腿从头走到哈希覆盖为止，U-Boot 腿从容器身份走到 `bootm` 的调用链为止，`bootm` 是 U-Boot 用来启动镜像的命令，中途走不通的地方单独立了一节，结尾交接给安排执行地址的下一篇。

## 32 字节头与属性尾巴的类型表

头的结构咱们整段贴出来（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/include/bootutil/image.h` 的第 166 到 176 行），字段后面跟的是源码自己的注释。

```c
/** Image header.  All fields are in little endian byte order. */
STRUCT_PACKED image_header {
    uint32_t ih_magic;
    uint32_t ih_load_addr;
    uint16_t ih_hdr_size;               /* Size of image header (bytes). */
    uint16_t ih_protect_tlv_size;       /* Size of protected TLV area (bytes). */
    uint32_t ih_img_size;               /* Does not include header. */
    uint32_t ih_flags;                  /* IMAGE_F_[...]. */
    struct image_version ih_ver;
    uint32_t _pad1;
};
```

字段咱们挨个认过去。`ih_magic` 认的是身份，它的值必须是 `0x96f3b83d`，`ih_hdr_size` 记的是头本身有多大，`ih_img_size` 记的是镜像体有多大，第 172 行的注释写着它不含头，原话写的是 `Does not include header.`，`ih_protect_tlv_size` 记的是受保护区有多大，`ih_flags` 记的是能力位。属性区为什么分两段咱们在这里说清，紧贴镜像体的一段叫受保护区，头里记的就是它的大小，排在后面的一段叫不受保护区，哈希只盖的是前面一段，咱们到哈希覆盖那一段再对一遍。注释还说头里的字段全部是小端的字节序。版本结构 `image_version` 也是头里的字段，占的是第 149 到 154 行，主版本与次版本各占的是一个字节，修订号占了两个字节，构建号占了四个字节。编译期的断言还有一条（第 202 到 203 行），它要求头的尺寸在编译期等于 32，常量的名字是 `IMAGE_HEADER_SIZE`，结构体与常量有一边漂了，编译当场就停了下来。

镜像体后面跟的是属性尾巴，咱们把白话放在前头，TLV 是 type-length-value 的缩写，一项属性由四个字节的头与一段数据组成，头里是两个字节的类型加上两个字节的长度。整个属性区的开头是一个信息头（`image_tlv_info`），两字节的魔数加两字节的总长，总长把信息头自己也算进去（注释的原话是 `including tlv_info header`），后面跟着的是一串项头（`image_tlv`），两个结构体都在 `image.h` 的第 178 到 188 行里。

类型号集中定义在类型表里（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/include/bootutil/image.h` 的第 99 到 121 行），咱们原样引在下面。

```c
#define IMAGE_TLV_KEYHASH           0x01    /* hash of the public key */
#define IMAGE_TLV_PUBKEY            0x02    /* public key */
#define IMAGE_TLV_SHA256            0x10    /* SHA256 of image hdr and body */
#define IMAGE_TLV_SHA384            0x11    /* SHA384 of image hdr and body */
#define IMAGE_TLV_SHA512            0x12    /* SHA512 of image hdr and body */
#define IMAGE_TLV_RSA2048_PSS       0x20    /* RSA2048 of hash output */
#define IMAGE_TLV_ECDSA224          0x21    /* ECDSA of hash output - Not supported anymore */
#define IMAGE_TLV_ECDSA_SIG         0x22    /* ECDSA of hash output */
#define IMAGE_TLV_RSA3072_PSS       0x23    /* RSA3072 of hash output */
#define IMAGE_TLV_ED25519           0x24    /* ed25519 of hash output */
#define IMAGE_TLV_SIG_PURE          0x25    /* Indicator that attached signature has been prepared
                                             * over image rather than its digest.
                                             */
#define IMAGE_TLV_ENC_RSA2048       0x30    /* Key encrypted with RSA-OAEP-2048 */
#define IMAGE_TLV_ENC_KW            0x31    /* Key encrypted with AES-KW 128 or 256*/
#define IMAGE_TLV_ENC_EC256         0x32    /* Key encrypted with ECIES-EC256 */
#define IMAGE_TLV_ENC_X25519        0x33    /* Key encrypted with ECIES-X25519 */
#define IMAGE_TLV_ENC_X25519_SHA512 0x34    /* Key exchange using ECIES-X25519 and SHA512 for MAC
                                             * tag and HKDF in key derivation process
                                             */
#define IMAGE_TLV_DEPENDENCY        0x40    /* Image depends on other image */
#define IMAGE_TLV_SEC_CNT           0x50    /* security counter */
#define IMAGE_TLV_BOOT_RECORD       0x60    /* measured boot record */
```

表咱们按段读。`0x01` 与 `0x02` 是密钥的标识，一个存的是公钥哈希，另一个存的是公钥本体。`0x10` 段装的是哈希，`SHA256` 那一行的注释写着 `of image hdr and body`，覆盖的是头加镜像体，这个说法咱们到 imgtool 那一段还会对一次。`0x20` 段装的是签名，`image.h` 第 91 到 98 行的注释说明了签名的组织方式，签名算的是镜像的哈希，出现时是分开的两项 TLV，一项标的是公钥，另一项装的是签名本体。`0x30` 段装的是加密用的密钥包装，`0x40` 起的是元数据，里面装的是依赖关系，安全计数与启动记录在后面的段里。

头里的能力位（第 61 到 76 行）咱们也看了一眼，与本篇有关的有两个。`IMAGE_F_RAM_LOAD` 表示的是镜像要搬进 RAM 里跑，目标地址写在 `ih_load_addr` 的字段里，`IMAGE_F_ROM_FIXED` 表示的是 `ih_load_addr` 记的镜像编译时对准的那个固化地址。`IMAGE_F_PIC` 的注释原样标着 `Not supported.`，位置无关的方向在这个提交里没有做。`IMAGE_F_NON_BOOTABLE` 是不可启动的位，正式读头会拒的就有它，咱们到读头那一段再对。

## TLV 区从哪算起，迭代器怎么走

属性区的起点由一个一行式的宏给出（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/src/bootutil_priv.h` 的第 580 行），咱们贴在下面。

```c
#define BOOT_TLV_OFF(hdr) ((hdr)->ih_hdr_size + (hdr)->ih_img_size)
```

公式咱们一看就明白，算的是头加镜像体，也就是 `ih_hdr_size + ih_img_size` 的和。镜像体有多长是头自己说了算的，所以这个偏移本身也属于自述的一部分。同文件里还有个管校验的函数，它的名字是 `bootutil_image_tlv_off_valid_set`，占的是第 501 到 540 行，咱们看它把这个偏移算出来的时候顺手做了三道检查，头大小不得小于编译期的最小值，三段的加法逐段用 `boot_u32_safe_add` 查溢出，TLV 信息头必须落在槽的范围之内，不管哪一道不过，返回的都是 false。`start_off` 这个参数只在 `MCUBOOT_SWAP_USING_OFFSET` 的配置下非零，默认的值是 0。本篇走的这些路径没有配置开关拦着，受保护的属性区出不出现，由头里的 `ih_protect_tlv_size` 说了算，写的值是 0 就是没有。

有了起点咱们进 `tlv.c` 看迭代器怎么建，`bootutil_tlv_iter_begin` 的主体在第 59 到 112 行。它按公式算出的是位置，读的是第一个信息头，然后分的是两种情况。读到的魔数是 `0x6908` 的话，说明落在这里的是受保护区，头里记录的 `ih_protect_tlv_size` 必须与现场记录的总长一致，对不上返回的就是 -1，接着跳过的是整个受保护区，再读的是不受保护区（`0x6907`）的信息头。读到的直接就是 `0x6907`，而头里却记了非零的受保护区大小，同样是不认的。两条路最后要求的都是站在 `0x6907` 上。

边界咱们再看一眼。迭代器算出的是两个终点，`prot_end` 是受保护区的终点，用的是头里的自述值，`tlv_end` 是整个属性区的终点，两者都要落回槽内（第 100 到 104 行的检查管着），迭代的位置定在第一项属性上（第 110 行）。属性区的排列于是固定下来，镜像体的后面是受保护区，排在再后面的是不受保护区，三段是相连的，读数据走的 `LOAD_IMAGE_DATA` 宏（`bootutil_priv.h` 第 697 到 725 行）在开启 RAM 加载时按 `ih_load_addr` 换算地址直接读内存，否则走的是 `flash_area_read` 读 flash，两种读法指向的是同一份内容。

推进的函数 `bootutil_tlv_iter_next` 在第 126 到 224 行，咱们按要点读。只搜受保护区的时候，位置越过了 `prot_end` 就直接报没找到而不是报错，注释里给了理由，不受保护区里的畸形项不能把一次受保护的搜索变成错误。跨过受保护区边界的时候，要跳过的是不受保护区自己的信息头。每一项读之前有两道越界的检查，四字节的项头要落在当前的区段内，项头里声明的数据长度也不许越过区段的终点。类型对上（或者调用方要的是 `IMAGE_TLV_ANY` 通配）就把数据的偏移与长度交给调用方，位置推进到了下一项，对不上的话就只推进。

返回值咱们特意分清，0 的意思是找到，1 的意思是找完了没有，负 1 的意思是区段本身畸形。调用方靠的是这个区分，某项属性的缺失与镜像的损坏是两回事，咱们读到后面讲校验的那一篇时会用到这个分别。迭代器还带的是一个查询（`bootutil_tlv_iter_is_prot` 这样的名字，占的是第 236 到 244 行），按偏移判断的是一项在不在受保护区里，它支持只搜受保护区的用法，具体哪些消费者这么搜，这一层咱们没有展开。

## 读头的两条路

头的读取有两条路，候选扫描走的是一条，正式启动走的是另一条。扫描用的两个函数都写在 `boot/bootutil/src/bootutil_loader.c` 里，咱们挨个看。`boot_check_header_erased` 拿魔数的四个字节查它是不是擦除态，查到就把这个槽当空的，代码占的是第 52 到 67 行。`boot_check_header_valid` 验的是魔数，再验的是总尺寸，然后按编译配置拒绝装不动的形态，没配加密功能却标了加密位的就拒，没配解压功能却标了压缩位的也拒，两个分支分别归 `MCUBOOT_ENC_IMAGES` 与 `MCUBOOT_DECOMPRESS_IMAGES` 管的，函数体占的是第 69 到 112 行，它调的尺寸校验在 `bootutil_priv.h` 的第 461 到 499 行。

正式读头走的是 `boot_image_load_header`（MCUboot 的提交 `e78d55046bc3`，`boot/bootutil/src/bootutil_public.c` 的第 767 到 802 行）。它从槽首读的是 32 字节，头一道验的是魔数，魔数不对就报 `Bad image magic` 并返回 `BOOT_EBADIMAGE`（第 781 到 785 行的事），再拒掉的是 `IMAGE_F_NON_BOOTABLE` 位，最后验的是三段尺寸，头加体加受保护区用安全加法累起来（第 793 到 795 行的算式），算出的总和必须小于槽的容量。两条路的强度咱们对比过，扫描路会因为配置拒绝加密或压缩的候选，正式路不管的是加密压缩，管的是尺寸与可启动位，三处的尺寸算式与属性区偏移是同一个来源，用的都是头自述值加安全加法。

## imgtool 打包与哈希覆盖

头是由打包工具写进镜像的，打包的活归 imgtool。它是 MCUboot 的打包工具，工具本身用 Python 写的，头部的打包代码在 `scripts/imgtool/image.py` 的第 837 到 864 行，字段的排列与前面贴的结构体一一对应，其中还有一条断言把 32 字节锚住了，结构体或打包格式哪一边漂了，打包当场就停了下来。`ih_load_addr` 的取值是 `rom_fixed or load_addr`（第 852 行），对应的正是 `ROM_FIXED` 与 `RAM_LOAD` 的两种语义。头大小这件事咱们也多看了一眼，`ih_hdr_size` 来自的是工具参数 `header_size`，`image.py` 第 290 行给的默认值是 `IMAGE_HEADER_SIZE`，想要对齐余量的话可以传更大的值，工具还能在头前垫擦除的字节（第 390 到 395 行），垫字节的完整参数语义咱们没有核到，正文的交代到这里为止。

哈希覆盖的范围是消费侧定的，代码在 `boot/bootutil/src/bootutil_img_hash.c`（MCUboot 的提交 `e78d55046bc3`，占的是第 113 到 135 行），注释把覆盖范围讲在了前头，咱们整段贴出来。

```c
    /* Hash is computed over image header and image itself, and over the
     * protected TLVs when they are present. The sizes of all three come from
     * the image header, which is not authenticated at this point, so add them
     * up without overflowing and check that the resulting span lies within the
     * area holding the image before any of it is read. The header check done
     * before an image is validated leaves the protected TLVs out of the size
     * it compares against the slot when the image is to be decompressed, and
     * several callers reach this point without performing it at all.
     */
    hdr_size = hdr->ih_hdr_size;

    if (!boot_u32_safe_add(&size, hdr->ih_img_size, hdr_size)) {
        return -1;
    }

    tlv_off = size;

    if (!boot_u32_safe_add(&size, size, hdr->ih_protect_tlv_size) ||
        !boot_u32_safe_add(&end, size, sector_off) ||
        end > flash_area_get_size(fap)) {
        BOOT_LOG_DBG("bootutil_img_hash: image does not fit the flash area");
        return -1;
    }
```

覆盖的范围咱们照注释与代码对了一遍，盖住的是头加镜像体加受保护区，不受保护区不在盖住的范围里，与类型表里 `SHA256` 那一行的注释是同一个说法。第 128 行的 `tlv_off = size` 把镜像体的终点留了下来，它恰好就是属性区的起点，与 `BOOT_TLV_OFF` 的公式对上了。注释还把为什么要逐段查溢出讲明了，三段的大小全部来自此时还没有被验证的头，所以加法得一步一步查。咱们把这件事压成一句白话，算哈希的时候头是一起算进去的，改了一个字节的头，哈希就对不上了。

## FIT 的容器身份与属性读取

咱们换到 U-Boot 这一侧，用的提交还是 `40bafcab3bea`。FIT 的身份检查在 `boot/image-fit.c` 的 `fit_check_format`（第 1822 到 1890 行），它把检查分成了两件事，一件看的是结构合不合法，另一件看的是内容合不合规。结构这关的头一道是 `fdt_check_header`（第 1827 行），它的出身是 libfdt，libfdt 是 U-Boot 里管读写 FDT 的那套 C 库，碰上非 FDT 的东西报的是 `Wrong FIT format: not a flattened device tree`，返回的是 `-ENOEXEC`。开着 `CONFIG_FIT_FULL_CHECK` 的时候再用 `fdt_check_full` 把整棵树验一遍，另外还有一道检查咱们念了出来，开着签名的时候要拒绝带 `@` 单元地址的节点（第 1860 到 1867 行），单元地址说的是 FDT 节点的名字里 `@` 后面跟的那一段，原因是 libfdt 匹配节点时忽略的是单元地址，插一个同名带地址的假节点，验签就可能看错了节点。`size` 参数传 `IMAGE_SIZE_INVAL` 的时候按 FDT 自报的总长算（第 1847 到 1848 行），注释里写的是这样不够安全。这些配置的默认值咱们没有核到，正文一律按开着的时候来表述。

内容合规看的是三个必需项，根节点要有的是 `description` 属性，开了时间戳还要有 `timestamp`，最后要有的是 `/images` 这个父节点，缺了任何一项检查就不放行。`fit_check_images_node` 对 `/images` 子节点的具体要求咱们没有展开，咱们写到调用为止。属性名的字符串常量集中在 `include/image.h` 的第 1214 到 1243 行，`description` 与 `/images` 的路径常量也在里面（第 1178 到 1179 行）。

地址属性的读取咱们整段贴出来（U-Boot 的提交 `40bafcab3bea`，`boot/image-fit.c` 的第 856 到 884 行），`load` 与 `entry` 两个属性共用的是它。

```c
static int fit_image_get_address(const void *fit, int noffset, char *name,
			  ulong *load)
{
	int len, cell_len;
	const fdt32_t *cell;
	uint64_t load64 = 0;

	cell = fdt_getprop(fit, noffset, name, &len);
	if (cell == NULL) {
		fit_get_debug(fit, noffset, name, len);
		return -1;
	}

	cell_len = len >> 2;
	/* Use load64 to avoid compiling warning for 32-bit target */
	while (cell_len--) {
		load64 = (load64 << 32) | uimage_to_cpu(*cell);
		cell++;
	}

	if (len > sizeof(ulong) && (uint32_t)(load64 >> 32)) {
		printf("Unsupported %s address size\n", name);
		return -1;
	}

	*load = (ulong)load64;

	return 0;
}
```

拼地址的规则咱们跟着循环走，属性值是一串 32 位的小端 cell，循环从高往低拼进 64 位的变量（第 871 到 874 行），拼完之后如果长度超过了 `ulong` 的宽度而且高 32 位非零，报的就是 `Unsupported address size`，接着把这个请求拒掉了。`doc/usage/fit/howto.rst` 里的例子 `load = <0x8 0x8000000>` 用了两个 cell，表示的是一个高于 4GB 的地址，高位的 cell 在前，地址本身的含义咱们没有核，引格式就够用了。`fit_image_get_load` 与 `fit_image_get_entry`（第 898 到 901 行与第 920 到 923 行）包的就是这一层，是两个现成的入口。

内容属性 `data` 的两种形态咱们都看了。内嵌的形态走 `fit_image_get_emb_data`（第 940 到 954 行），返回的就是属性指针与长度。外置的形态用 `data-offset` 加 `data-size`，镜像体放在 FIT 的属性区之外，`fit_image_get_data`（第 1131 到 1194 行）拿到外置偏移后按 FIT 的基址加偏移算出指针（第 1179 行），偏移与长度都要过地址范围的检查，签名开着时还查的是 `FIT_SIGNATURE_MAX_SIZE` 的上限，上限的默认值咱们没有核，数值咱们没有写。找不到外置属性时返回的是 `-ENOENT`，函数就回落到内嵌的读取（第 1140 到 1141 行）。两种形态的取舍是 mkimage 构建时定的，boot 这一侧读的是两种。

## 配置节点与子镜像的搬运

FIT 里 `/images` 下面的每个子节点是一个子镜像，`/configurations` 下面的每个子节点是一种组合。组合怎么选咱们看 `fit_conf_get_node`（`boot/image-fit.c` 的第 2003 到 2060 行），名字不给的话从配置父节点的 `default` 属性里读（第 2026 到 2027 行），开着 `CONFIG_MULTI_DTB_FIT` 的时候改走的是 `fit_find_config_node` 按板匹配（第 2020 到 2024 行），匹配的算法咱们没有展开。名字里带 `#` 的，`#` 连同后缀会被剥掉（占的是第 2037 到 2049 行），语法来自 `addr#config` 形式的命令行参数。

从配置到子镜像还有一步换名咱们跟着走了，`fit_get_image_type_property`（第 2226 到 2255 行）把请求的镜像类型翻成配置节点里的属性名，要内核读的就是 `kernel`，要设备树读的就是 `fdt`。`fit_conf_get_prop_node`（第 2099 到 2136 行）按属性名读出子镜像的名字，再转成节点的偏移，带 phase 过滤的调用会在多个候选里挑与请求相符的那个，phase 是子镜像按启动阶段挂的标记，标着给 SPL（U-Boot 的次级加载程序，负责把主 U-Boot 搬进内存）用的候选不会被要 U-Boot 本体的那一步选中，没挂标记的候选哪个阶段都能取。选出来以后 `fit_image_select`（第 2176 到 2190 行）是验证的口，开了验哈希就调 `fit_image_verify`，验签与哈希的细节归[CRC、哈希和数字签名分别检查什么](../06-choosing-an-image/31-crc-hash-signature.md)，本篇停在调用的位置。

干活的大函数是 `fit_image_load`（`boot/image-fit.c` 的第 2333 到 2625 行），进门的顺序咱们念一遍，进门按类型要的是属性名（第 2357 行），验的是容器格式（第 2362 行），调的就是前面看过的 `fit_check_format`，选节点走的是两条路，命令行给了子镜像名就直取，否则走的是配置节点，内核场合还把选中的配置名记进 `images->fit_uname_cfg`（第 2399 到 2400 行），`images` 是 bootm 流程里各阶段共用的那个状态结构。

验证交给的是 `fit_image_select`，随后读出的是数据与 load 属性（第 2504 与 2533 行），真正的分歧在搬不搬这一步，由调用方给的模式决定，这一段咱们贴出来（U-Boot 的提交 `40bafcab3bea`，占的是第 2530 到 2563 行）。

```c
	if (load_op == FIT_LOAD_IGNORED) {
		log_debug("load_op: not loading\n");
		/* Don't load */
	} else if (fit_image_get_load(fit, noffset, &load)) {
		if (load_op == FIT_LOAD_REQUIRED) {
			printf("Can't get %s subimage load address!\n",
			       prop_name);
			bootstage_error(bootstage_id + BOOTSTAGE_SUB_LOAD);
			return -EBADF;
		}
	} else if (load_op != FIT_LOAD_OPTIONAL_NON_ZERO || load) {
		ulong image_start, image_end;

		/*
		 * move image data to the load address,
		 * make sure we don't overwrite initial image
		 */
		image_start = addr;
		image_end = addr + fit_get_size(fit);

		load_end = load + len;
		if (image_type != IH_TYPE_KERNEL &&
		    load < image_end && load_end > image_start) {
			printf("Error: %s overwritten\n", prop_name);
			return -EXDEV;
		}

		/* A storage-backed image was read straight to its load address */
		if (!bootm_imagemap(images) || data != load)
			printf("   Loading %s from 0x%08lx to 0x%08lx\n",
			       prop_name, data, load);
	} else {
		load = data;	/* load address specified but set to 0 */
	}
```

分支咱们对着代码数。到了 `FIT_LOAD_IGNORED` 这里只取元数据不搬，内核阶段用的就是它。读到 load 属性失败而调用方要求必填（`FIT_LOAD_REQUIRED`）的时候，报的是 `Can't get ... load address` 然后退出。`FIT_LOAD_OPTIONAL_NON_ZERO` 的意思是 load 属性可省，给了地址而且非零的才搬。有地址要搬的时候函数算出 FIT 自身的区间（`image_start` 与 `image_end`，占的是第 2547 到 2555 行），目标区间与它重叠而且类型不是内核的话，报的是 `Error: ... overwritten`，返回的是 `-EXDEV`，内核类型不受这道检查的管，原因是内核的地址最终由 `bootm_load_os` 另行安排（第 2567 行的注释指向它）。load 属性存在但值是 0 的按没指定处理，load 回落到的就是数据当前位置（第 2561 到 2563 行）。

搬运与解压咱们也分清了。压缩属性不是 none 而且类型不是内核或 ramdisk 的话，函数当场就解压了（第 2565 到 2589 行），解压长度按原长的 20 倍估。设备树类型落在 8 字节未对齐的地址时，挪的是对齐的缓冲（第 2590 到 2594 行）。普通情况 load 与数据的位置不同，走的就是 `memcpy`（第 2595 到 2598 行）。收尾把 load 地址与长度写回的是调用方的输出参数（第 2616 到 2617 行），返回的是子镜像的节点偏移。内核的解压不在本函数做，注释指的就是 `bootm_load_os`，咱们到下一篇再接。

## bootm 调用链与文档对照

调用链咱们从 `bootm` 这头走。`bootm_find_os`（`boot/bootm.c` 的第 340 行）调的是 `boot_get_kernel`（第 127 行），后者负责的是按格式分流，FIT 格式进 `CONFIG_IS_ENABLED(FIT)` 包着的分支（第 214 行起）。旧式镜像头是 U-Boot 在 FIT 以前用的那套老镜像头，它的分支咱们不展开，本篇只跟的是 FIT。

传给 `fit_image_load` 的模式咱们也核到了，用的是 `FIT_LOAD_IGNORED`（第 234 行），内核此刻要的只是元数据，数据指针与长度写进的是 `os_data` 与 `os_len`，地址安排与解压留给后面的 `bootm_load_os`。选出的 FIT 头地址与内核节点的名称都记进了 `images` 结构（第 238 到 241 行），配置名与节点偏移也一并记了，后面的阶段引用的是它们。

另外两条调用咱们也认了名。loadables 走的函数是 `boot_get_loadable`（`boot/image-board.c` 的第 743 行起），按配置节点里 `loadables` 属性的字符串列表逐个装载，模式用的是前面见过的 `FIT_LOAD_OPTIONAL_NON_ZERO`，给了地址而且非零的才搬。FDT 的装载走的是 `boot_get_fdt_fit`，它在 `boot/image-fit.c` 的第 2756 行调 `fit_image_load`，咱们点到为止，展开归的是[板级代码和设备树：启动程序怎么知道板上有什么](../04-hardware-and-driver-init/19-board-code-and-device-tree.md)的那一篇。

FIT 的另一半活在文档与构建的工具里。`.its` 是构建侧的描述文本，`data` 属性用 `/incbin/` 把二进制的文件整体嵌进来，mkimage 与 dtc（设备树的编译器）把它编成 `.itb` 的容器，`doc/usage/fit/howto.rst` 里画了流程（第 43 到 45 行），也给的是完整的 `.its` 例子（第 77 到 131 行）。例子的结构咱们对着代码核对过，`/images` 节点下面每个子镜像带的属性咱们点几样，`type` 标的是类型，`os` 与 `arch` 标的是系统与架构，`compression` 标的是压缩，`load` 与 `entry` 给的是装载地址与入口，`hash` 子节点装的是校验，`configurations` 下面放的是组合，默认的组合由 `default` 属性指过去，组合里的属性按类型命名，指的是子镜像的名字。例子里 `load` 与 `entry` 用了两个 cell，文档在第 148 到 149 行解释了来历，从 32 位加宽到 64 位是为了支持 4GB 以上的地址。格式规范的本体已经不在这个仓库里了，`doc/usage/fit/source_file_format.rst` 的第 6 到 8 行只剩一行声明，说规范挪去了外部的项目，更新也交到那边去了。

## 走不通的几种情形

MCUboot 侧咱们摆的头一种情形是槽空了或者头坏了。副槽擦干净了以后，`boot_check_header_erased` 读到的魔数是擦除态（第 62 到 64 行的判定），扫描把它当没有的候选。槽里有数据但魔数不是 `0x96f3b83d` 的，可能是写了一半，也可能根本不是 MCUboot 的镜像，`boot_check_header_valid` 在第 79 到 81 行返回的是 false，候选就落选了。真要启动的时候同样的魔数检查在正式路里（第 781 到 785 行），打印的是 `Bad image magic`，返回的是 `BOOT_EBADIMAGE`，尺寸自述加起来超出槽容量的还会在第 793 到 799 行被拦下。

头与现场对不上是咱们摆的第二种情形。魔数是 `0x6908` 但总长与头里 `ih_protect_tlv_size` 记录的不一致，`tlv.c` 的第 74 到 76 行查的就是它，头里记了非零而属性区起点读到的魔数却是 `0x6907`，查它的是第 87 到 88 行，最后一处要求的是站在 `0x6907` 上（第 91 到 93 行）。三处的检查任一命中，`bootutil_tlv_iter_begin` 返回的就是 -1，迭代器就建不起来了，依赖属性区的验证动作全都无从进行。单项的越界是另一支，某项声明的长度越过了区段终点，`bootutil_tlv_iter_next` 在第 199 到 204 行返回的也是 -1，整区都按畸形处理了。

U-Boot 侧咱们摆的是容器不合规。内存里的镜像不是 FDT 的话，`fit_check_format` 在第 1827 到 1832 行报的是 `not a flattened device tree`，返回的是 `-ENOEXEC`，缺了 `description` 报的是 `-ENOMSG`（第 1874 到 1878 行），缺了 `/images` 由 `fit_check_images_node` 处理。命令侧的打印在 `fit_image_load` 的第 2362 到 2369 行，报的是 `Bad FIT ... image format! (err=N)`。错误码交回的是调用方（`boot_get_kernel` 第 235 到 236 行翻成的是 `-ENOENT`），这一趟选出的子镜像为零，`bootm` 的流程就中止了。

配置这一步咱们也走了一遍，也是会停的。`bootm <addr>#<config>` 给的名字在 `/configurations` 下不存在的话，或者没给名字而 FIT 里也没有 `default`，`fit_image_load` 在第 2387 到 2393 行报的是 `Could not find configuration node`，返回的是 `-ENOENT`。配置里缺这类子镜像的属性，比如要的是 `kernel` 而组合只写了 `firmware`，第 2418 到 2422 行报的是 `Could not find subimage node type`，返回的同样是 `-ENOENT`。要哪类子镜像由调用方给的类型决定，属性名对不上的时候在选择这一步就停了，后面就什么都没有搬。

搬运这一步的拦阻咱们单独摆，因为它带的是一条豁免。子镜像的 `load` 地址给出的区间与 FIT 自身在内存里的区间重叠的话（把 load 设成了 FIT 自己所在位置一带就会这样），`fit_image_load` 在第 2547 到 2555 行算出的是 `image_start` 与 `image_end`，相交而且类型不是内核的话，报的是 `Error: ... overwritten`，返回的是 `-EXDEV`，装载就中止了，没有被搬的数据。内核类型不受这道检查的管，原因前面咱们念过，内核的地址由 `bootm_load_os` 另行安排，本函数里内核只取的是元数据。

## 终点与交接

走到终点咱们分开数。接到的东西是已经躺在内存或槽里的镜像，传输与槽位是前面几篇的产物，本篇答的是这些字节怎么自述，MCUboot 靠的是 32 字节头加属性尾巴，U-Boot 靠的是一棵设备树里的属性。改了什么咱们也分开对，MCUboot 腿的读路径不改任何状态，`boot_image_load_header` 把头从 flash 拷进的是内存里的状态结构（`bootutil_public.c` 第 772 行），TLV 迭代器推进的只是结构体里的偏移，flash 的内容一个字节没动。U-Boot 腿动了内存，`fit_image_load` 把子镜像数据搬到的是 `load` 属性给的地址，再把 load 的地址与长度写回输出参数，占的是第 2616 到 2617 行。

内核场合的记录咱们补全，FIT 的头地址与配置名都写进了 `images`（`boot/bootm.c` 第 238 到 241 行），节点的偏移也在其中，搬运的动作本身落在 `memcpy` 那几行（`boot/image-fit.c` 的第 2595 到 2598 行），解压或对齐的场合另有各自的搬法。MCUboot 的 `ih_load_addr` 在 bootutil 里对应的搬移动作，归的是[Cortex-M 怎样切换向量表和栈，再进入应用的启动代码](../07-handing-over/34-cortex-m-jump-to-app.md)，本篇的路径没有经过它。

留给下一篇的咱们点两处接缝。MCUboot 侧是 `RAM_LOAD` 的位与 `ih_load_addr`，原地执行还是搬进 RAM 的选择，头里一个位说了算，头结构咱们这一篇认完了。U-Boot 侧是压缩属性与内核的 `FIT_LOAD_IGNORED`，非内核子镜像的解压在 `fit_image_load` 当场做，内核的解压与地址安排在 `bootm_load_os`。两种描述形态的元数据到这里都齐了，只差最终在哪执行的这一问。

证据咱们照实报，本篇只看了源码，构建咱们没有做过，QEMU 与真正的开发板上咱们也没有观察过任何一次描述解析与装载。真实的 MCUboot 镜像十六进制与真实的 `.itb` 文件结构，加上搬运在真实板上的结果，都没有运行的证据。有几件事咱们核不到，列成了下面的清单。

- `CONFIG_FIT` 与 `CONFIG_FIT_FULL_CHECK` 加上 `CONFIG_FIT_BEST_MATCH` 与 `CONFIG_MULTI_DTB_FIT`，`CONFIG_FIT_BEST_MATCH` 管的是没给配置名时按兼容表兜底挑一个，这几个开关的 Kconfig 行号与默认值咱们没有核到，正文一律按开着时来表述。
- `FIT_SIGNATURE_MAX_SIZE` 的默认值咱们没有核到，外置数据的上限机制写了，数值没写。
- `fit_find_config_node` 与 `fit_conf_find_compat` 的匹配算法没有逐行展开，前者管按板找配置，后者管没给配置名时的兼容兜底，正文以一句按板匹配带过。
- `fit_check_images_node` 对 `/images` 子节点的具体要求没有展开。
- FIT 的 `hash` 与 `signature` 子节点结构和验签流程没有核，本篇只在例子与 `fit_image_select` 的调用处见到入口。
- `bootutil_tlv_iter_next` 的 `prot` 参数有哪些调用方在以只搜受保护区的方式使用，咱们没有展开，正文以迭代器支持只搜受保护区为限。
- `upl_add_image` 是向 UPL 记录登记装载结果的调用，UPL 说的就是统一启动协议，它的记录结构没有核，正文没有写它。
- `howto.rst` 例子里的 `load = <0x8 0x8000000>`，地址本身的含义没有核，正文引格式时写的是双 cell 拼 64 位而且高位在前。
- `IMAGE_MAGIC_V1` 在这份提交里只有定义没有使用点，它是旧版魔数的说法属于通用知识，正文没有写。
- imgtool 的 `pad_header` 与 `--header-size` 参数的完整语义没有核到，正文以头大小可由工具参数加大为限。

两种自述形态咱们对照完了，MCUboot 的自述是定长的，管事的是五个字段加属性尾巴，五个是认身份的 `ih_magic`，记头长的 `ih_hdr_size`，记体长的 `ih_img_size`，记受保护区长的 `ih_protect_tlv_size`，记能力位的 `ih_flags`，段与段的位置全部能从头部的字段算出来，FIT 的自述是开放集，属性名是字符串形式的，节点结构由构建的那一侧决定，boot 侧按的是类型名逐个问。定长头与开放树的对照，就是两种形态最根本的分别。下一步咱们去[原地执行、搬入内存或解压：怎样安排地址并避免覆盖](27-xip-ram-load-and-decompress.md)，元数据都齐了以后地址怎么安排，覆盖怎么避免，是那边要答的问题。
