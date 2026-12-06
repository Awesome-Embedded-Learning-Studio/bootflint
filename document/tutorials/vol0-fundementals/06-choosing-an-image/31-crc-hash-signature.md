---
title: "31 · CRC、哈希和数字签名分别检查什么"
description: "跟着 MCUboot 读槽尾 TLV 区里的哈希、签名与密钥条目，跟 U-Boot 从 FIT 的 hash 子节点走到 RSA 验签本体，读完能说出三级检查各自挡什么、在哪里挡。"
chapter: 5
order: 31
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - u-boot
  - hash
  - signature
---

# CRC、哈希和数字签名分别检查什么

上一篇咱们停在[长度、地址和平台匹配检查：什么样的镜像可以继续处理](30-image-sanity-checks.md)里，镜像的魔数、长度与体系结构的匹配都在那边过了关，那边留下的问题是内容本身有没有被人改过，咱们本篇就来走完它。读的对象是两个项目，MCUboot 是一个开源的启动程序库，管的是固件镜像的校验、选择和换版，底下的移植层要由用它的平台来配，咱们取的提交是 `e78d55046bc3`，U-Boot 的提交是 `40bafcab3bea`，行号咱们全部对着两份工作副本各自的提交，咱们只读了源码，两边的构建咱们都没有做过。

三级检查的分工咱们在开头摆一句，CRC 防的是搬运与存储中偶发的位翻转，哈希防的是内容被人改动，签名在哈希之上还要再加一道出处的检查。MCUboot 把哈希与签名这样的检查摆成了槽尾 TLV 区里的条目，TLV 咱们沿讲镜像头的那一篇的叫法，指的是镜像尾部一组带类型号与长度的条目，每条的前头是类型与长度，后头装的才是内容。U-Boot 的情况要分两种格式来说，旧式的镜像头里只有两个 CRC 字段，FIT 的格式才有哈希与签名的子节点。

读法咱们交代一下就开工，两个项目各有一条要走的路线，咱们把它们叫作腿，MCUboot 的腿按源码的顺序走，编译期的选型打头，哈希的计算跟在后面，随后才回到 `bootutil_img_validate` 的第 265 行，在讲静态检查的那一篇（第 30 篇）停住的地方接上，咱们顺着 TLV 的循环走到 RSA 验签的本体，U-Boot 的腿从 FIT 验证的进场走到 RSA 的验签，旧式镜像的 CRC 本体也归那一篇采过的口径，本篇里咱们只把它当对照。走不通的情形咱们单独立了一节，证据的口径咱们放在结尾交代。

## 三级检查各挡什么，旧式镜像到 CRC 为止

CRC32 是 32 位的校验值，它挡得住偶发的位翻转，而故意的改动它挡不住，因为改镜像的人把 CRC 重算一遍就能配上新的值。哈希的挡法咱们接着说，SHA256 这类算法把整段镜像压成一份固定长度的指纹，指纹对得上的时候才算数据没变，但是指纹跟镜像放在一起，MCUboot 的哈希条目与 FIT 的 hash 子节点都是这个摆法，改镜像的人可以连指纹一起重算。签名在指纹之上还要再加一层出处的检查，只有拿私钥的人才算得出签名值，装载方内置的是公钥，改过内容的镜像配不出能通过的新签名。

两个项目摆这套层级的位置咱们对着看，MCUboot 的哈希、签名、密钥都是槽尾 TLV 区里的条目（`boot/bootutil/include/bootutil/image.h` 第 99 到 121 行），验证针对的是同一片镜像数据的三种读取，条目号 `0x10` 到 `0x12` 装的是哈希，`0x20` 到 `0x25` 装的是签名，`0x01` 与 `0x02` 装的是密钥。U-Boot 的旧式镜像头里与完整性有关的只有 `ih_hcrc` 与 `ih_dcrc` 两个 CRC 字段（`include/image.h` 第 326 到 339 行），格式本身没有装哈希与签名的字段，FIT 的格式里才有 hash 子节点与 signature 子节点，两者都挂在镜像节点的下面，签名还能配成必需与非必需的两级策略。

格式之间的次序咱们要说清，旧式镜像与 FIT 是两套互斥的格式，旧式的到 CRC 为止，FIT 的才有哈希与签名，从 CRC 到 RSA 验签的递进是跨格式的教学顺序，而不是一条启动链上的台阶。旧式头咱们只按对照来念，头自身的 CRC 摆在 `ih_hcrc` 里，数据区的 CRC 摆在 `ih_dcrc` 里，算 CRC 的分块与喂看门狗的细节归讲静态检查的那一篇采过的口径，本篇就不再展开了。

查不查的开关咱们分两层交代，环境变量 `verify` 取到否值的时候，数据 CRC 整项跳过（`boot/bootm.c` 第 91 行的门），头 CRC 的查法不受这个标志管，照查的路线不变（第 82 到 86 行），这样的跳过是配置关掉检查后的既定行为，而不是错误的路径。编译期的联动咱们也记一笔，`CONFIG_FIT_SIGNATURE` 打开时 `CONFIG_LEGACY_IMAGE_FORMAT` 默认被压掉了（`boot/Kconfig` 第 134 到 138 行的帮助文本说明了其中的联动），旧式镜像整体就不让装了，`CONFIG_FIT_SIGNATURE` 本身默认的是 n，依赖的是 `DM`（第 119 到 138 行），它被选中的时候把 `HASH`、`IMAGE_SIGN_INFO` 与 `FIT_FULL_CHECK` 一并选中，`RSA` 与 `RSA_VERIFY` 属于 imply 的写法，可以被反向地关掉。

## MCUboot 编译期定下认哪些条目，哈希算头声明的三段

MCUboot 的腿咱们从编译期看起，验证器认哪种签名是编译期就定了的，`boot/bootutil/src/image_validate.c` 的第 72 到 77 行把四种签名类型的宏相加，结果超过一就 `#error` 拒绝编译，一次编译认下的只有一种。选了 RSA 的话长度还得二选一，`MCUBOOT_SIGN_RSA_LEN` 取的只能是 2048 与 3072 之中的一个，别的长度直接编译失败（第 80 到 86 行），期望的签名条目随之定成 `IMAGE_TLV_RSA2048_PSS` 或者 `IMAGE_TLV_RSA3072_PSS`，签名的缓冲长度等于密钥的字节数，收到的签名长度不等就算错（第 87 到 88 行）。ECDSA 的长度检查写成了恒真（第 94 行的注释说明了原因），长度的把关交给了 ASN.1 解析，ASN.1 咱们白话一句，它是把数据结构编成字节的一种格式。

密钥条目的形态也是编译期定的（第 106 到 122 行），默认配的是公钥哈希 `IMAGE_TLV_KEYHASH`，开了 `MCUBOOT_HW_KEY` 配的是整把公钥 `IMAGE_TLV_PUBKEY`，多留的 24 字节是给编码与指数用的，开了 `MCUBOOT_BUILTIN_KEY` 就不要密钥条目了。什么签名类型都没配的时候 `EXPECTED_SIG_TLV` 不定义，签名与密钥的整段代码不进编译，验证里就只剩下了哈希比对，这个形态对应的 Kconfig 开关咱们放到后面签名的小节里说。

条目号的全表咱们扫一眼就够了，哈希的三类装在 `0x10` 到 `0x12` 里，签名的六类装在 `0x20` 到 `0x25` 里，其中 `0x21` 的条目在源码里标了不再支持，密钥的两类是 `0x01` 与 `0x02`，剩下的加密、依赖、安全计数与启动记录本篇用不到。期望的哈希按配置三选（`boot/bootutil/include/bootutil/crypto/sha.h` 第 44 到 53 行），配了 `MCUBOOT_SHA512` 期望的是 SHA512、摘要 64 字节，配了 `MCUBOOT_SIGN_EC384` 期望的是 SHA384、摘要 48 字节，其余的期望 SHA256、摘要 32 字节，条目号是跟着期望一起变的。

密钥从哪里来咱们也交代了，公钥数组由构建系统按密钥文件生成（`boot/zephyr/keys.c` 第 66 到 69 行的注释），表与计数的组装在 `keys.c` 的第 72 到 79 行，密钥的数量由构建系统给，没给的话就报错（第 36 到 38 行），`MCUBOOT_HW_KEY` 的配置下表里只有占位（第 81 到 90 行），真公钥的填入由硬件侧在运行时做。

哈希的计算咱们走到 `boot/bootutil/src/bootutil_img_hash.c`，算的范围是头、镜像本体与受保护 TLV 三段之和，受保护区咱们顺一句，TLV 区里被头声明为受保护的那段条目跟头与本体一起进哈希，三段的长度全来自尚未通过验证的头，所以加法用 `boot_u32_safe_add`（讲静态检查的那一篇采过的溢出安全加法）逐段做，总和越出槽位的容量立刻放弃（第 124 到 135 行），槽位咱们顺手交代，它是存放一份镜像的位置。函数注释自己交代了动机，别处的前置检查在某些调用路径上不发生，这里不能信头里的数。哈希的上下文初始化以后喂的是种子（split image 的场景在第 141 到 143 行），随后按默认的配置分块读 flash。

分块的循环咱们跟着走一遍，块长取的是剩余量与临时缓冲容量里的小者（第 173 到 176 行），加密镜像的块跨界时咱们看它截到头或者本体的边界（第 181 到 189 行，块里的注释说明只有载荷是密文），读失败的话就丢弃上下文返回错误（第 195 到 201 行），落在载荷区间的块解了密再喂哈希（第 203 到 217 行），每喂完一块的时候看门狗也跟着喂一次（第 221 行），末了把摘要写进 `hash_result` 并把上下文释放掉（第 228 到 229 行）。两个变体咱们点到为止，`MCUBOOT_RAM_LOAD` 开着的时候整段已在内存里，直接从装载地址喂而不用读 flash（第 160 到 170 行），`MCUBOOT_HASH_STORAGE_DIRECTLY` 开着的时候存储能映射进地址空间，免分块的路子同样走得通（第 145 到 158 行），整个的函数体包在 `#ifndef MCUBOOT_SIGN_PURE` 里（第 41 行），纯签名模式下哈希是根本不算的。哈希算的是头声明的那三段，而整个槽位不在它的范围里，咱们带着这句话往下走。

## TLV 循环里哈希比对

循环的入口咱们从 `bootutil_img_validate` 的第 265 行接起，入口处把三段尺寸的检查又过了一遍（`boot/bootutil/src/image_validate.c` 第 265 到 268 行），跟着就调哈希计算里说的那个函数算出指纹（第 271 行），调用方要哈希的话再拷一份出去（第 276 到 278 行）。TLV 的迭代从 `bootutil_tlv_iter_begin` 起步（第 298 行），迭代器给出的 TLV 区终点不得越过该策略允许的镜像上限（第 312 到 316 行），头里的长度字段被人改大的话在这里就会拦下。

循环体里与哈希比对有关的分支咱们贴出来（`image_validate.c` 第 351 到 375 行）。

```c
        switch(type) {
#if defined(EXPECTED_HASH_TLV) && !defined(MCUBOOT_SIGN_PURE)
        case EXPECTED_HASH_TLV:
        {
            BOOT_LOG_DBG("bootutil_img_validate: EXPECTED_HASH_TLV == %d", EXPECTED_HASH_TLV);
            /* Verify the image hash. This must always be present. */
            if (len != sizeof(hash)) {
                rc = -1;
                goto out;
            }
            rc = LOAD_IMAGE_DATA(hdr, fap, off, hash_buf, sizeof(hash));
            if (rc) {
                goto out;
            }

            FIH_CALL(boot_fih_memequal, fih_rc, hash, hash_buf, sizeof(hash));
            if (FIH_NOT_EQ(fih_rc, FIH_SUCCESS)) {
                FIH_SET(fih_rc, FIH_FAILURE);
                goto out;
            }

            image_hash_valid = 1;
            break;
        }
#endif /* defined(EXPECTED_HASH_TLV) && !defined(MCUBOOT_SIGN_PURE) */
```
哈希条目按类型命中了 `EXPECTED_HASH_TLV` 才进这个分支，长度必须等于摘要的长度（第 357 到 360 行），取出的值跟现算的指纹用 `boot_fih_memequal` 来比（第 366 行，定义在 `bootutil_misc.c` 的第 84 到 91 行），比上了就立起 `image_hash_valid = 1`（第 372 行）。比较函数外面包的 `FIH` 咱们交代一句，它是抗故障注入的比较包装，机制的讲解归下一篇。取数的宏咱们也交代一句，`LOAD_IMAGE_DATA` 的定义在 `bootutil_priv.h` 的第 697 到 716 行，`MCUBOOT_SERIAL` 开着的时候按数据是否已在内存分流。白话咱们收一句，哈希比对拿的是现算的指纹对镜像自带的指纹，两份都来自当前的这块 flash，镜像的内容变过就对不上了。

两条岔路咱们也记下，`MCUBOOT_USE_TLV_ALLOW_LIST` 开着的时候，非受保护区的条目类型必须在白名单里（第 330 到 350 行，白名单表在 `image_validate.c` 的第 175 到 199 行），名单外的类型直接判失败，`MCUBOOT_SIGN_PURE` 说的是签名直接盖在整段镜像上的非常用配置，它开着的时候就不算哈希，只查纯签名的条目在不在（第 285 到 296 行）。

## 签名条目验出处，收尾归并两种失败

签名条目的前头往往摆着一个密钥条目，它的处理咱们看 `image_validate.c` 的第 376 到 406 行，默认形态下条目里装的是公钥的哈希，长度超了缓冲就直接失败（第 383 到 386 行），不然的话取出值交给 `bootutil_find_key`（`boot/bootutil/src/bootutil_find_key.c` 的第 56 到 79 行），它对每把内置的公钥算一遍 SHA 再逐把地比，中了哪把就返回哪把的下标。找不到的时候咱们要留意，验证器对这样的结果并不翻脸，`key_id` 落回 -1 就接着走（第 400 到 404 行的注释说明这是有意的设计，一个镜像可以带多对的密钥与签名）。

签名条目到来时的头一件事是查 `key_id`（第 412 到 415 行），负数或者越过了密钥表上限的话，代码就把这个签名给跳了过去，签名前没有配对的密钥条目时正是这样的情形，长度不对的才是硬失败（第 416 到 419 行），取值进了 `sig_buf` 以后经 `FIH_CALL` 调 `bootutil_verify_sig`（第 445 到 446 行）。RSA 路径的入口在 `boot/bootutil/src/image_rsa.c` 的第 263 到 291 行，它从密钥表取的是第 `key_id` 把公钥来做解析，解析用的胶水函数住在 `bootutil/crypto/rsa.h` 里按后端二选一，本体咱们没有逐行采，签名长度跟模长对不上的时候就放弃（第 281 到 284 行）。

非 PSA 后端的比较是手写的 RSA-PSS 核对，PSA 的全称是 Platform Security Architecture，它是 Arm 的安全框架规范，PSS 咱们交代一句，它是 RSA 签名的一种填充方案，参数在 `image_rsa.c` 的第 58 到 79 行全部定死了，消息的长度等于模长（2048 位的密钥对应的是 256 字节），哈希取的是 32 字节，盐取的也是 32 字节。步骤咱们概述，公钥做模幂还原出的是编码块（第 143 到 146 行），掩码生成 MGF1 的实现在第 89 到 115 行，末字节的要求是 `0xbc`（第 172 到 174 行），第 190 到 235 行执行的是 PKCS#1 的第 7 到 14 步，去掩码、清最高位、查前导零与分隔的字节 `0x01`、取盐、重算一遍哈希再用防注入的比较对上，结果经 `FIH_RET` 回出（第 237 到 238 行）。

分支咱们报完，PSA 后端（`MCUBOOT_USE_PSA_CRYPTO`）的同名比较只有第 241 到 259 行的一段，格式的检查交给了库里的 `bootutil_rsassa_pss_verify`，ECDSA 与 Ed25519 各有同名的验签入口（`image_ecdsa.c` 与 `image_ed25519.c`，本篇只核了入口的行号），模拟器的签名缓存 `MCUBOOT_SIM_SIG_CACHE`（第 425 到 443 行）把验过的三元组记下来直接放行，服务的是模拟构建。

循环走完的收尾咱们贴出来（`image_validate.c` 第 586 到 597 行）。

```c
#if defined(EXPECTED_HASH_TLV) && !defined(MCUBOOT_SIGN_PURE)
    rc = !image_hash_valid;
    if (rc) {
        goto out;
    }
#elif defined(MCUBOOT_SIGN_PURE)
    /* This returns true on EQ, rc is err on non-0 */
    rc = FIH_NOT_EQ(valid_signature, FIH_SUCCESS);
#endif
#ifdef EXPECTED_SIG_TLV
    FIH_SET(fih_rc, valid_signature);
#endif
```

收尾的三道咱们对着代码数，配了哈希时 `image_hash_valid` 必须是 1，循环里一个哈希条目都没命中的话就失败（第 586 到 590 行），长度对而内容错的早在循环里就出去了，这里拦的是根本没有哈希条目的镜像，纯签名模式改成了查签名结果本身（第 591 到 594 行），配了签名时返回值直接取签名的比对结果（第 595 到 597 行），哈希过了而签名没过的话，镜像照样被判成了不可用，出口处任何非零的 `rc` 都折算成了 `FIH_FAILURE`（第 618 到 621 行）。安全计数与 UUID 的条目在循环里各自立标记，收尾时没立起来的也算失败（第 598 到 616 行），计数的本体归下一篇。配置的默认咱们照 Kconfig 念，签名类型的 choice 默认是 RSA（`boot/zephyr/Kconfig` 的第 252 行），有个别的板型改选了别的，`CONFIG_BOOT_SIGNATURE_TYPE_NONE`（第 254 到 257 行）对应的是只查哈希的编译结果，纯签名的映射在 `mcuboot_config.h` 的第 209 到 211 行。哈希比对回答的是内容变没变，签名比对回答的是内容是否出自持钥的人，两问是分开的，所以 MCUboot 允许只配哈希而不配签名。

## FIT 验证分两层进场

U-Boot 的腿咱们从 verify 标志看起，bootm 是 U-Boot 的启动命令，状态机的起点从环境变量 `verify` 把它读进来（`boot/bootm.c` 的第 288 行，返回的语义讲静态检查的那一篇记过而没有核实，咱们不断言默认的取值），另外的一条路在 `bootm.c` 的第 1484 行直接置 1。内核的 FIT 分支把这个标志交给了 `fit_image_load`（第 230 到 234 行），验证随后分了两层来进行，头一层验的是配置节点的签名（`boot/image-fit.c` 的第 2402 到 2411 行，函数的名字是 `fit_config_verify`，本体在 `image-fit-sig.c` 的第 751 行起，本篇只报了位置），另一层对选中的镜像节点做验证（第 2444 行）。配置级的失败返回了 `EACCES`（第 2404 到 2408 行），镜像层的失败也是同一个码。

镜像层验证的门口咱们贴出来（`boot/image-fit.c` 第 2176 到 2190 行）。

```c
static int fit_image_select(const void *fit, int rd_noffset, int verify)
{
	fit_image_print(fit, rd_noffset, "   ");

	if (verify) {
		puts("   Verifying Hash Integrity ... ");
		if (!fit_image_verify(fit, rd_noffset)) {
			puts("Bad Data Hash\n");
			return -EACCES;
		}
		puts("OK\n");
	}

	return 0;
}
```

`fit_image_select` 在 verify 为真的时候调 `fit_image_verify`，失败的话打了 `Bad Data Hash` 就返回 `EACCES`。被调的函数咱们接着看（第 1532 到 1560 行），开了 `FIT_SIGNATURE` 时节点的名字带 `@` 的直接判失败（第 1539 到 1546 行），注释说明 libfdt 把同根不同后缀的名字判成相等，不拦的话会留下混淆的空间，数据取不到的也判失败，取到了就把数据连同密钥库一起交给 `fit_image_verify_with_data`（第 1553 到 1554 行），给出的密钥库是 `gd_fdt_blob()`，咱们按 U-Boot 自己的设备树来理解它。白话咱们摆一句，镜像层的验证输入是节点自己的 `data` 属性内容，而不是 flash 上的一段区间，这跟 MCUboot 对着槽位算的结构不一样。

全量检查的路咱们也报一下，`cmd/bootm.c` 第 299 到 325 行的 iminfo 路径把整个 FIT 全查一遍（`fit_all_configurations_verify` 与 `fit_all_image_verify`），返回 `-ENOENT` 而且没开 `FIT_REQUIRE_CONFIG_SIGS` 时放行（第 312 到 316 行），`bootm` 启动本身只验选中的配置与它的镜像，全量的活是查询命令的事。

## hash 子节点逐一重算，签名认 required 键

镜像层的循环本体咱们整段贴出来（`boot/image-fit.c` 第 1454 到 1517 行）。

```c
int fit_image_verify_with_data(const void *fit, int image_noffset,
			       const void *key_blob, const void *data,
			       size_t size)
{
	int		noffset = 0;
	char		*err_msg = "";
	int verify_all = 1;
	int ret;

	/* Verify all required signatures */
	if (FIT_IMAGE_ENABLE_VERIFY &&
	    fit_image_verify_required_sigs(fit, image_noffset, data, size,
					   key_blob, &verify_all)) {
		err_msg = "Unable to verify required signature";
		goto error;
	}

	/* Process all hash subnodes of the component image node */
	fdt_for_each_subnode(noffset, fit, image_noffset) {
		const char *name = fit_get_name(fit, noffset, NULL);

		/*
		 * Check subnode name, must be equal to "hash".
		 * Multiple hash nodes require unique unit node
		 * names, e.g. hash-1, hash-2, etc.
		 */
		if (!strncmp(name, FIT_HASH_NODENAME,
			     strlen(FIT_HASH_NODENAME))) {
			if (fit_image_check_hash(fit, noffset, data, size,
						 &err_msg))
				goto error;
			puts("+ ");
		} else if (FIT_IMAGE_ENABLE_VERIFY && verify_all &&
				!strncmp(name, FIT_SIG_NODENAME,
					strlen(FIT_SIG_NODENAME))) {
			ret = fit_image_check_sig(fit, noffset, data, size,
						  gd_fdt_blob(), -1, &err_msg);

			/*
			 * Show an indication on failure, but do not return
			 * an error. Only keys marked 'required' can cause
			 * an image validation failure. See the call to
			 * fit_image_verify_required_sigs() above.
			 */
			if (ret)
				puts("- ");
			else
				puts("+ ");
		}
	}

	if (noffset == -FDT_ERR_TRUNCATED || noffset == -FDT_ERR_BADSTRUCTURE) {
		err_msg = "Corrupted or truncated tree";
		goto error;
	}

	return 1;

error:
	printf(" error!\n%s for '%s' hash node in '%s' image node\n",
	       err_msg, fit_get_name(fit, noffset, NULL),
	       fit_get_name(fit, image_noffset, NULL));
	return 0;
}
```

循环的策略咱们念出来，函数的开头处理必需的签名（第 1464 到 1469 行），随后逐个地扫子节点，hash 子节点逐一地查值（第 1480 到 1485 行），失败的话整镜就被拒了，signature 子节点逐一地去试（第 1486 到 1502 行），失败的只打一个减号而不拦（第 1492 到 1497 行的注释把策略说死了，只有标了 required 的键能拦镜像），设备树本身截断或者结构坏的话也算失败（第 1505 到 1508 行）。必需签名验过以后 `verify_all` 清了零，非必需的 signature 子节点整段跳过。FIT 的验证策略藏在谁标了 required 里面，没标必需的签名坏了只在屏幕上留一个减号，镜像照常地往下走，它跟验签失败即拒的直觉不同，咱们特意把它念了出来。

单个 hash 子节点的校验咱们看 `fit_image_check_hash`（第 1406 到 1452 行），`algo` 属性给的是算法名（第 1418 到 1422 行），`value` 属性给的是期望值（第 1432 到 1436 行），mkimage（U-Boot 附带的镜像打包工具）的构建之外还认 `ignored` 属性，标了就跳过这个子节点（第 1424 到 1430 行），那是给调试留的口。重算走的是 `calculate_hash`（第 1362 到 1404 行），开了 `CONFIG_DM_HASH` 的话走驱动模型的设备，不然的话查静态的算法表（`hash_lookup_algo` 在 `common/hash.c` 的第 385 行起，表的内容咱们没有采），值的比对分了两道，长度的不等与内容的不等是分开报的（第 1443 到 1449 行）。镜像节点上挂的 hash 子节点可以不止一个，名字用 `hash-1` 这类带后缀的形式（第 1475 到 1479 行的注释），两个都过了才算数。

算法名把两个选择装进了同一个字符串里，`sha256,rsa2048` 就是这样的形状，逗号前的哈希名查的是校验算法表（`boot/image-sig.c` 的第 16 到 54 行），表项按编译进来的 SHA 选项生成，每条带摘要长度与 DER 编码的前缀，DER 是 X.509 证书的标准编码格式，逗号后的公钥算法查的是 crypto 表（第 72 到 92 行），crypto 表的条目由链接器从各处收集起来（宏在 `include/image.h` 第 1782 行起），RSA 的三个条目在 `lib/rsa/rsa-verify.c` 的第 602 到 618 行注册。`algo` 属性里没有逗号的话，crypto 的解析直接返回了空，验签的组装处就报 `Unknown signature algorithm`。表驱动的好处咱们说一句，mkimage 与 U-Boot 用的是同一套表来生成与校验，两边的名字对得上才成。

必需签名的策略函数咱们看 `fit_image_verify_required_sigs`（`boot/image-fit-sig.c` 的第 187 到 231 行），它扫的是控制树 `/signature` 节点下每把键的 `required` 属性，控制树的名字咱们交代一下，它就是前面 `gd_fdt_blob()` 给出的那棵 U-Boot 自己的设备树，两个叫法说的是同一份东西，值等于 `image` 的键逐一去验（第 209 到 225 行），一把失败的话整个镜像就被拒了，全过的话就把 `no_sigsp` 置成了 0（第 227 到 228 行），控制树里没有 `/signature` 节点的话就直接放行（第 202 到 207 行）。单个 signature 子节点的组装在 `fit_image_setup_verify`（第 66 到 105 行），它查过 FIT 总长的上限（第 74 到 77 行）以后，把算法名拆给了校验算法表与 crypto 表，`padding` 属性缺省取的是 `pkcs-1.5`（第 83 到 85 行），padding 名要查的是第三张 padding 表，`key-hint` 属性填进的是键名的提示。分界咱们点一句，必需与非必需写在 U-Boot 自己的控制树里，而不是写在 FIT 镜像里，mkimage 签 FIT 的时候用私钥，配对的公钥住在控制树的 `/signature` 下。

## RSA 验签把模幂外包给设备

crypto 表注册的入口咱们看 `rsa_verify`（`lib/rsa/rsa-verify.c` 的第 565 到 598 行），它确认的是摘要不超过签名的容量（第 582 到 587 行），对传进来的 region 算了哈希（第 590 到 591 行），跟着进的是 `rsa_verify_hash` 的选键段（第 528 到 558 行），required 键的节点排在前头，名字对得上 `key-<keyhint>` 的节点次之，都没有的话就把 `/signature` 下的每把键挨个地试。键节点里携带的模与预计算量（`rsa,num-bits`、`rsa,n0-inverse`、`rsa,exponent`、`rsa,modulus`、`rsa,r-squared`）由 `rsa_verify_with_keynode` 读出（第 463 到 480 行），凑齐了才往下走。

动手的函数是 `rsa_verify_key`（第 324 到 380 行），咱们把它的关卡摆出来，签名的长度必须等于模的字节数（第 340 到 343 行），不许超过 512 字节的栈上限（第 347 到 352 行，`RSA_MAX_SIG_BITS` 的值是 4096），模幂这一步交给了驱动模型里的设备（第 357 到 364 行，U-Boot 的驱动模型咱们白话一句，设备按类别挂进了表里，模幂是其中的一类，哈希的摘要也是另一类），还原出来的编码块再交给选中的 padding 函数，让它去做填充的检查（第 373 行）。设备找不到的话，代码打了 `RSA: Can't find Modular Exp implementation` 就返回 `EINVAL`，这是配置的问题而不是镜像的问题，错误的文本指向环境而不指向数据。mkimage 的主机构建走的是软件模幂（第 366 行），目标机上走的是设备。

两种填充咱们分开说，PKCS#1.5 的检查认的是固定的形状（第 39 到 60 行），头两个字节写的是 `0x00` 与 `0x01`，跟着的一串字节全是 `0xff`，末尾还有单个的 `0x00`，再往后是 DER 的前缀，也就是 PKCS#1 里标明哈希算法的那段固定字节，形状对了再比哈希（第 77 行）。PSS 的检查（第 208 到 306 行）走的是与 MCUboot 同形的步骤 4 到 14（第 239 到 291 行），差别在盐长是从 DB（PSS 里的数据块）里现数出来的（第 270 到 283 行），支持的是任意的盐长，MCUboot 那边把盐定成了 32 字节，要编进 PSS 的话得开 `CONFIG_RSASSA_PSS`（`lib/rsa/Kconfig` 的第 70 到 75 行，它依赖的是 `RSA_VERIFY`）。

无设备树的路咱们也交代，`rsa_verify_with_pkey`（第 396 到 418 行）走的路是现场解析 `info->key` 里的公钥，服务的是没有 FDT 的场景，配置 `CONFIG_RSA_VERIFY_WITH_PKEY` 关着的话就直接拒绝（第 402 到 403 行）。对照咱们摆在这里收，U-Boot 自己不做大数的运算，模幂外包给了设备，验证代码只管拼参数与查填充的事，MCUboot 反过来把 PSS 的核对手写在验证代码里而模幂走库，两边的分工方向是相反的，模幂设备的实际行为咱们没有运行的证据，就不下断言了。

## 走不通的几种情形

MCUboot 侧咱们摆三种情形，头一种是镜像的内容被改过，或者是哈希条目里的指纹与槽位内的数据不一致而长度仍是 32 字节的情况。比对在 `image_validate.c` 的第 366 到 370 行判了不等，`FIH_FAILURE` 之后就跳出了。所以槽位随即就被判成了不可启动，讲静态检查的那一篇采过的擦槽位的路接着走，位置在 `loader.c` 的第 659、687、741 行。屏幕上只有 debug 级的日志（默认看不见），表现是该槽位被静默地跳过了。

哈希条目缺席的情形咱们接着摆，它换了个形状。循环跑完一个哈希条目都没命中的话，第 586 到 590 行的收尾才拦下，失败点在收尾而不在循环里。两形的区分在日志的行号，一条走的第 367 行，一条走的第 588 行。

最绕的是密钥对不上号的情形，咱们把它摆在最后讲。`bootutil_find_key` 返回了 -1，或者签名条目到来的时候 `key_id` 还是 -1，代码把签名跳过而不报错（第 412 到 415 行）。失败要等到收尾的时候才结出来，形状是签名被忽略而不是当场拒绝。设计上允许一个镜像带多对的密钥与签名，全部对不上才算总的失败。

U-Boot 侧咱们也摆几种。hash 子节点的值对不上的时候，`fit_image_check_hash` 报了 `Bad hash value`（第 1446 到 1448 行），循环里进了 `goto error` 的分支（第 1482 到 1484 行），`fit_image_verify` 返回了 0，`fit_image_select` 拿到后返回的是 `EACCES`（第 2183 到 2184 行），`fit_image_load` 收下了错误码，`boot_get_kernel` 返回的是 `-ENOENT`，bootm 打出了错误并放弃启动，屏幕上看得见 `Verifying Hash Integrity ...` 后面跟着错误的信息，这是 FIT 链里最常见的拒绝路径。

非必需签名失败不拦的情形咱们单摆一段，控制树里没有任何标成必需的键的时候，signature 子节点的验签失败只打一个减号（第 1498 到 1501 行），循环就继续了，函数返回了 1，镜像照常地装载，攻击者改了镜像而没法重签的时候，可见的后果只有屏幕上一个减号，要拦住它的话，控制树里得有一把标了必需的键。required 键自己也失败的话（第 217 到 223 行），代码打印的是 `Failed to verify required signature` 加上键名并返回非零，镜像就被拒了，`FIT_REQUIRE_CONFIG_SIGS`（`boot/Kconfig` 的第 140 到 155 行）再把配置级的同类检查从可选变成必查，帮助文本说明此处是为防开着门失败而设计的。

配置与环境的两种咱们收在一段，驱动模型里没有可用的模幂设备的时候，`rsa_verify_key` 打出的是找不到实现的文本并返回 `EINVAL`（第 358 到 362 行），验签的失败沿调用链回传，排障的时候按错误文本指向环境来区分。环境变量 `verify` 取到否值而镜像走旧式格式的时候，数据 CRC 的检查整段跳过（`bootm.c` 第 91 行的门不进），头 CRC 是照查的（第 82 到 86 行），数据被改过的镜像能一路走到装载，这是配置关掉检查后的既定行为，而不算是错误路径。

## 终点与交接

终点的状态咱们分开数，MCUboot 侧的循环走完以后，`bootutil_img_validate` 把签名的比对结果定成了返回值（`image_validate.c` 的第 595 到 597 行），哈希缺席、安全计数不合格的都另算失败（第 586 到 616 行），`FIH_RET` 把结果回给了 `boot_validate_slot`，失败时槽位被擦或者槽尾被清的路是讲静态检查的那一篇采过的，本篇就不重复了。U-Boot 侧镜像层的哈希与签名全过以后，`fit_image_select` 返回了 0（`image-fit.c` 的第 2189 行），`fit_image_load` 就继续装载了，解压与搬动的活是讲静态检查的那一篇采过的，任何一步不过的话返回的是负值，配置级与镜像级返回的都是 `EACCES`（第 2184 行），bootm 侧再把它折成了 `-ENOENT`（`boot/bootm.c` 的第 235 到 236 行），这次启动就到此放弃了。

两腿动了什么咱们照实对，验证的全程是只读的，MCUboot 读 flash、往内存里的哈希与签名缓冲写，flash 上的字节一个都没有动，U-Boot 读 FIT 的数据与镜像内容，写的是错误串与打印缓冲，验证失败引发的擦槽位写 flash 是讲静态检查的那一篇采过的后续动作，本篇里咱们就没有重复它。

证据的口径咱们照实报，本篇只看了源码，构建咱们没有做过，QEMU 与真正的开发板上咱们没有观察过任何一次哈希计算、哈希比对或者签名验证，真实的坏签名被拒、模幂设备的实际行为、PSS 盐长的表现，都没有运行的证据。有几件事咱们核不到，列成了清单。

- RSA 的胶水函数按后端条件编译在 `bootutil/crypto/rsa.h` 里，本体咱们没有逐行采，正文只交代了位置。
- MGF1 的实现依赖哈希上下文，`MCUBOOT_USE_MBED_TLS` 后端下的包装层咱们没有采。
- ECDSA 与 Ed25519 的验签入口咱们只核了行号，本体没有展开。
- 模幂的设备侧驱动本体咱们没有采，只核了调用的行。
- `common/hash.c` 里静态算法表的内容咱们没有采，正文只给了位置。
- `gd_fdt_blob()` 的返回语义咱们没有核到定义点，按 U-Boot 自己的设备树来理解。
- `MCUBOOT_SIGN_KEY_COUNT` 的默认数量咱们没有核到，只核到它必须由构建系统给。

留给下一篇的咱们点清楚，过了本篇的镜像拿到的是内容可信的资格，MCUboot 侧接下来轮到的是抗故障注入比较的本体与启动记录，落在了 `fault_injection_hardening.c` 与 `boot_record.c` 两份文件里，`boot_record.c` 的第 181 行也读哈希条目，把指纹写进了度量的记录，U-Boot 侧是度量启动的路子，这些都在[从信任的起点逐段验证，以及为什么还要记录实际启动的内容](32-chain-of-trust-and-boot-record.md)的那一篇里，交接的约定与跳转归再后面的两篇，咱们到那里接着走。
