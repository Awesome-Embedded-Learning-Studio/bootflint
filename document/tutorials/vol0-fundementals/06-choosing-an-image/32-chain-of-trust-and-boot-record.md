---
title: "32 · 从信任的起点逐段验证，以及为什么还要记录实际启动的内容"
description: "跟 MCUboot 读抗故障注入层与共享区里的启动记录，跟 U-Boot 从 bootm_measure 走到 TPM 的 PCR 扩展，读完能说出验证怎样防跳步、记录为什么写了才算数。"
chapter: 5
order: 32
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - u-boot
  - measured-boot
  - security
---

# 从信任的起点逐段验证，以及为什么还要记录实际启动的内容

上一篇咱们停在[CRC、哈希和数字签名分别检查什么](31-crc-hash-signature.md)的收尾，那边收在验证通过拿到资格的一步，防跳步的包装与启动凭据的记录是本篇要接的两样，本篇咱们就把它们走完。

本篇读的还是上一篇的两个项目，MCUboot 的老话照说一遍，咱们跟的是一个开源的启动程序库，固件镜像的校验、选择与换版都归它管，底下的移植层要由用它的平台来配，咱们取的提交是 `e78d55046bc3`，U-Boot 的提交是 `40bafcab3bea`，行号全部对着两份工作副本各自的提交，本篇只看了源码，两边的构建咱们都没有做过。

## 档位与返回值，成功为什么不再是 0

故障注入指的是拿电压毛刺或者时钟毛刺让处理器跳过一条指令的物理攻击，咱们把攻击的形状白话说在前头，写得再严的验证，被跳过一条比较也就全白做了，这套防护在源码里的名字是抗故障注入，英文的全称是 `fault injection hardening`，源码里的缩写是 FIH，本篇跟着源码的叫法写。

宏与 inline 函数的大头住在头文件里，C 文件里装的是全局变量、CFI 计数器和失败循环（`boot/bootutil/include/bootutil/fault_injection_hardening.h` 与 `boot/bootutil/src/fault_injection_hardening.c`），CFI 的全名是控制流完整性，与编译器选项里的同名缩写不是一物，它的展开归后文，档位的选定靠编译期的宏，MCUboot 仓库里 `boot/zephyr/Kconfig` 的选项 `BOOT_FIH_PROFILE_OFF/LOW/MEDIUM/HIGH` 四选一（第 1012 到 1049 行），映射成 C 宏 `MCUBOOT_FIH_PROFILE_*` 的活由 `boot/zephyr/include/mcuboot_config/mcuboot_config.h` 干了（第 273 到 287 行），HIGH 档把四样机制全开了，咱们把四样点一遍，四样指的是成对变量、全局失败循环、随机延迟与 CFI，MEDIUM 档少了随机延迟，LOW 档只剩下了失败循环加 CFI，OFF 档全关了，整个库退化成普通的返回值，四档跑的都是同一份源码。

返回值的常量咱们念一遍，`FIH_SUCCESS` 的值是 `0x1AAAAAAA`，`FIH_FAILURE` 的值是 `0x15555555`，两个都是零多一少交替排出来的特形位样式（头文件第 93 到 103 行），另有两个常量的值是 `0x1FCDEA88` 与 `0x19C1F6E1`，`FIH_NO_BOOTABLE_IMAGE` 与平台钩子的照常返回用的就是它们，钩子是移植层经 `BOOT_HOOK_CALL_FIH` 接进来的调用，照常返回走的是 `FIH_BOOT_HOOK_REGULAR`，两个都以全局变量的形式住在了 `fault_injection_hardening.c` 的第 16 到 19 行，OFF 档的时候全退回了 0、-1、1、1，成功返回 0 是 C 的老惯例，攻击者爱打的恰是它，把寄存器打成 0 就算成功了，特形位的样式让碰巧凑成成功值的概率掉了下去。

成对变量是四样里的头一样，咱们把它的动作挨个念过去，`FIH_ENABLE_DOUBLE_VARS` 开了以后 `fih_int` 不再是单个 int，它把值存了两份，一份放进了 `val`，另一份放进了 `msk`，装进去以前跟掩码异或了一遍（头文件第 112 到 129 行），掩码 `_fih_mask` 的值是 `0xBEEF`（头文件第 110 行与 C 文件第 13 行），带了 volatile 防优化，`fih_int_encode` 把值打了包，`fih_int_decode` 校验过了才取值，校验不过直接 `FIH_PANIC`。

三个操作宏咱们整段贴出来（头文件第 192 到 219 行）。

```c
__attribute__((always_inline)) inline
void fih_int_validate(fih_int x)
{
    if (x.val != (x.msk ^ _fih_mask)) {
        FIH_PANIC;
    }
}

/* Convert a fih_int to an int. Validate for tampering. */
__attribute__((always_inline)) inline
int fih_int_decode(fih_int x)
{
    fih_int_validate(x);
    return x.val;
}

/* Convert an int to a fih_int, can be used to encode specific error codes. */
__attribute__((always_inline)) inline
fih_int fih_int_encode(int x)
{
    fih_int ret = {x, x ^ _fih_mask};
    return ret;
}

/* Standard equality. If A == B then 1, else 0 */
#define FIH_EQ(x, y) ((x == y) && fih_delay() && !(y != x))
#define FIH_NOT_EQ(x, y) ((x != y) || !fih_delay() || !(y == x))
#define FIH_SET(x, y) x = y; if(fih_delay() && (x != y)) FIH_PANIC
```

咱们把三个宏的样子对着念，比较与赋值全被做成了两遍，`FIH_EQ` 展开是相等、再隔一个延迟、再做一次反向的比较，三样全立住了才返回真，`FIH_NOT_EQ` 的形状是不等、或者延迟失败、或者反向比较也不等，`FIH_SET` 赋了值以后隔一个延迟再读回比对，不一致就进了 `FIH_PANIC`，毛刺跳过了其中一次比较，另一遍就把它翻了出来。

MEDIUM 档的 `fih_delay()` 退化成了恒真，三个宏剩下的就是一遍比较加一个恒真，不开成对变量的是 LOW 与 OFF 两档，退化版干脆是普通的比较与赋值（头文件第 245 到 247 行），一个数存了两份互相校验，比较做了两遍中间隔着随机的时长，咱们退一步想，想靠跳一条指令改结果的话，两遍里总有一遍能把不一致的地方对出来。

## 随机延迟、CFI 计数器与 FIH_CALL 的配对

延迟排在四样机制的第三样，咱们翻开 `fih_delay`（头文件第 151 到 188 行）念一遍，它在 HIGH 档开了 `FIH_ENABLE_DELAY` 以后从密码学安全的随机数发生器取一个字节，按取到的次数空转循环，返回的恒是 1，这个 1 不参与逻辑的判断，作用在于让执行了多久变得不可预测，攻击者就对不准毛刺的时间点了，循环变量带了 volatile，函数的本体没法被优化掉。

随机数的接口声明在 `fault_injection_hardening_delay_rng.h` 里（第 17 与 24 行），两份实现咱们都看了一眼，mbedtls 版靠 CTR-DRBG（计数器模式的确定性随机数发生器）从熵源起了随机数（`fault_injection_hardening_delay_rng_mbedtls.c` 第 27 到 45 行），熵源没配的时候第 20 到 22 行的 `#error` 直接拒绝了编译，注释写明了随机延迟必须有熵源，psa 版调的是 `psa_generate_random`（`fault_injection_hardening_delay_rng_psa.c` 第 24 到 38 行），取不到就退回了常数 1，延迟退化成了固定值但不失真，没开 HIGH 档的话，`fih_delay_init` 与 `fih_delay` 都退化成了一行恒返回 1（头文件第 177 到 187 行）。

CFI 管的是重要的函数是不是按顺序真的执行了，咱们跟着计数器的进出走一遍，全局计数器 `_fih_cfi_ctr` 的走法是进一次加一、出一次减一，本体住在 C 文件里的第 24 到 27 行，开成对变量的时候它自己也是个成对变量，保存、校验、递减各占了一个函数（`fault_injection_hardening.c` 第 21 到 57 行）。

`FIH_CALL` 的展开咱们贴出来（头文件第 319 到 329 行）。

```c
#define FIH_CALL(f, ret, ...) \
    do { \
        FIH_LABEL("FIH_CALL_START"); \
        FIH_CFI_PRECALL_BLOCK; \
        ret = FIH_FAILURE; \
        if (fih_delay()) { \
            ret = f(__VA_ARGS__); \
        } \
        FIH_CFI_POSTCALL_BLOCK; \
        FIH_LABEL("FIH_CALL_END"); \
    } while (0)
```

展开干了五件事，咱们挨个数，开头插了一对测试标号，跟着把计数器的旧值存下来并且加了一，返回值预置成了 `FIH_FAILURE`，真正的调用隔了一个 `fih_delay` 才发生，返回以后校验计数器有没有回到存下来的值，被调的一方必须执行过 `FIH_RET`（头文件第 336 到 340 行），它把计数器减了回去以后才 `return`。

咱们把对不上的情形摆出来，毛刺跳过了整个调用、或者被调函数用普通的 `return` 溜了回来，计数器就都对不上了，`fih_cfi_validate` 当场进了 panic（C 文件第 44 到 46 行），头文件第 52 到 54 行的注释把约束交代给了写代码的人，凡被 `FIH_CALL` 的函数只许用 `FIH_RETURN` 返回，第 36 到 37 行的注释同时声明了它不防 ROP 与 JOP（拿返回地址或者跳转目标拼出攻击路径的两类攻击），没开 CFI 的时候三个 CFI 宏块是空展开（头文件第 362 到 364 行），`FIH_CALL` 剩下了预置失败加调函数。

## 失败统一进了死循环，整条决策包进一个 FIH_CALL

失败统一去了哪里咱们也交代，开了 `FIH_ENABLE_GLOBAL_FAIL` 以后所有失败路径的 `FIH_PANIC` 都换成了跳进同一个函数 `fih_panic_loop`（C 文件第 61 到 90 行），宏的替换在头文件第 140 到 142 行，函数体是九条指向自身的裸跳转，RISC-V 的汇编里写 `j`，其余的架构写 `b`，`used`、`noinline`、`noreturn` 三个属性挡住了编译器的手，跳转堆到九条的用意咱们照注释念，攻击者想在循环里再跳一条指令逃出失败的话，九条里跳掉了一条还有八条兜着，逃出来的话也不会紧接着执行失败以前的旧代码（头文件第 24 到 27 行的注释），不开 `FIH_ENABLE_GLOBAL_FAIL` 的时候 `FIH_PANIC` 就是原地的 `while (1) {}`（头文件第 144 行），生效的范围是 LOW 档及以上。

bootutil 是 MCUboot 的核心库，校验与换版的活都在它里面，它暴露给平台入口的总函数是 `boot_go`（`loader.c` 第 2756 到 2768 行），咱们把它的样子念一遍，开头的声明经 `FIH_SET` 展开了（`FIH_DECLARE(fih_rc, FIH_FAILURE)`），本身就是一次赋值以后的复读比对，中间 `FIH_CALL(context_boot_go, fih_rc, &boot_data, rsp)` 把整条定换版类型、验证、换版、记录的决策包住了，换版是 MCUboot 的叫法，指的是把主槽和副槽对调来换成新镜像，结尾 `FIH_RET(fih_rc)` 把失败值沿 FIH 的通道送回平台入口。

交给应用的启动响应另有一道防护，咱们跟着 `fill_and_check_rsp`（`loader.c` 第 153 到 170 行）念一遍，它把响应填了两份再逐字节 `memcmp`，不一致的时候返回非零，调用方据此判了 `FIH_FAILURE`（第 2731 到 2734 行），第 143 到 146 行的注释把这层用意写明了。

验证环节的消费点咱们接着摆，`boot_validate_slot` 的验证调用走的是 `FIH_CALL`（`loader.c` 第 675 行），结果的判断用 `FIH_NOT_EQ(fih_rc, FIH_SUCCESS)`（第 681 行），第 761 到 785 行的 `boot_validated_swap_type` 里 `FIH_DECLARE`、`FIH_CALL`、`FIH_EQ`、`FIH_NOT_EQ` 四样全在用。

## 共享记录区的布局与写入规则

共享区是 bootutil 与运行期软件之间约定好的一段内存，地址与大小由移植层的宏 `MCUBOOT_SHARED_DATA_BASE` 与 `MCUBOOT_SHARED_DATA_SIZE` 提供，bootutil 自己的代码里没有它们的定义点，记录的腿咱们从这里看起。

头文件把布局写在了注释与宏里（`boot/bootutil/include/bootutil/boot_status.h` 第 58 到 79 行与第 161 到 189 行），TLV 咱们沿用前面篇章的叫法，它指类型加长度加值的三段式小结构，开头是 4 字节的头部，装了魔数与总长，魔数 `SHARED_DATA_TLV_INFO_MAGIC` 的值是 `0x2016`，之后的每条记录带 4 字节的条目头，头里装了 16 位类型与 16 位长度，类型的 16 位拆成了 4 位 major 加 12 位 minor，所有的字段都是小端，启动状态类的记录 major 用了 `TLV_MAJOR_IAS`，值取的是 0x1（第 87 行），minor 再拆成了 6 位 sw_module 加 6 位 claim，`SW_BOOT_RECORD` 的值是 0x3F（第 99 行），另一个 major `TLV_MAJOR_BLINFO` 的值是 0x2（第 88 行），留给后面要讲的启动程序（bootloader）自述用。

写入的动作咱们跟着 `boot_add_data_to_shared_area` 走一遍（`boot/bootutil/src/boot_record.c` 第 52 到 122 行），第一次调用的时候函数把共享区清了零，跟着写进了魔数与头部总长（第 72 到 77 行），随后把现有的条目扫了一遍，同 major 同 minor 的已经在了就拒绝，拒绝的返回值是 `SHARED_MEMORY_OVERWRITE`，记录因此天然去了重（第 88 到 97 行）。

写入的细节咱们接着念，新条目的长度加进总长时用了 16 位溢出安全的 `boot_u16_safe_add`，本体在 `bootutil_priv.h` 的第 547 到 556 行，它把和算进了 32 位再去查有没有越过 `UINT16_MAX`，总长越过共享区容量的话返回 `SHARED_MEMORY_OVERFLOW`（第 109 到 111 行），条目头与数据按次序 `memcpy` 了进去，头部总长用普通的 `+=` 更新（第 113 到 119 行）。错误码的枚举在 `boot_record.h` 的第 30 到 37 行，整段函数包在 `MCUBOOT_MEASURED_BOOT` 与 `MCUBOOT_DATA_SHARING` 的或条件里（第 31 与 123 行），还留着 `MCUBOOT_CUSTOM_DATA_SHARING_FUNCTION` 的口子让人整体替换（第 42 与 124 行），条目头读的时候用了局部副本，注释说明是避免非对齐的访问（第 89 行）。

写入的脾气咱们归纳成一句，共享区一旦开了头就只进不改，同一条目写到了第二遍就会被认出来拒掉，装满了或者长度算出了回绕，代码就一概不往里写了。

## boot record 补上哈希，记录写不进去就中止启动

组装的入口是 `boot_save_boot_status`（`boot_record.c` 第 128 到 241 行），整段包在了 `MCUBOOT_MEASURED_BOOT` 里，咱们跟着它找两样东西。头一样是签名工具放进受保护区的 boot record（启动记录）条目，类型常量 `IMAGE_TLV_BOOT_RECORD` 的值是 0x60（`image.h` 第 121 行），整段读进了 `buf`，长度越过了上限就返回 -1。另一样是期望哈希的条目，长度的要求是正好等于 `IMAGE_HASH_SIZE`（第 186 到 188 行），两样缺一就返回了 -1（第 205 到 207 行），哈希的长度按配置在 64、48、32 里三选（`crypto/sha.h` 第 44 到 53 行），三选的来历，归[长度、地址和平台匹配检查：什么样的镜像可以继续处理](30-image-sanity-checks.md)的那一篇管。

关键的一段咱们贴出来（`boot_record.c` 第 209 到 241 行），第 213 行的缩进沿用了源码里的制表符。

```c
    /* Ensure that we have enough in the record for the hash.  This
     * prevents an underflow in the calculation below.
     */
    if (record_len < sizeof(image_hash)) {
	return -1;
    }

    /* Update the measurement value (hash of the image) data item in the
     * boot record. It is always the last item in the structure to make
     * it easy to calculate its position.
     * The image hash is computed over the image header, the image itself and
     * the protected TLV area (which should already include the image hash as
     * part of the boot record TLV). For this reason this field has been
     * filled with zeros during the image signing process.
     */
    offset = record_len - sizeof(image_hash);
    /* The size of 'buf' has already been checked when
     * the BOOT_RECORD TLV was read, it won't overflow.
     */
    memcpy(buf + offset, image_hash, sizeof(image_hash));

    /* Add the CBOR encoded boot record to the shared data area. */
    ias_minor = SET_IAS_MINOR(sw_module, SW_BOOT_RECORD);
    rc = boot_add_data_to_shared_area(TLV_MAJOR_IAS,
                                      ias_minor,
                                      record_len,
                                      buf);
    if (rc != SHARED_MEMORY_OK) {
        return rc;
    }

    return 0;
}
```

咱们把这一段的组装走完，boot record 的最后一个字段是给镜像哈希留的空位，签名的时候这一栏装了零（第 219 到 222 行），注释交代了哈希盖住头、本体与受保护的 TLV 区，签名过程把这个字段填了零，启动的时候 bootutil 把带签名的期望哈希填进了这个空位（第 224 到 228 行），整段记录从此成了内容经过签名的启动凭据。记录长度小于哈希长度的话会算出负的偏移，第 212 到 214 行把下溢拦在了前面，哈希条目按声明顺序排在受保护区的后面，读到哈希就可以收循环了（第 196 到 200 行的注释），末了把整段记录写进了共享区，major 沿用了 `TLV_MAJOR_IAS`，minor 由 `SET_IAS_MINOR(sw_module, SW_BOOT_RECORD)` 算了出来（第 231 到 235 行），写失败的话就原样上抛。

槽这个词咱们顺手交代，存放一份镜像的位置就叫槽位，MCUboot 的两份分别叫主槽与副槽。记录的调用点咱们数了两处，两处都排在验证全过了以后，换版策略支的 `context_boot_go` 在主槽验证与安全计数器的更新都过了以后才调 `boot_add_shared_data`（`loader.c` 第 2205 行），安全计数器防的是启动回退到旧版，主槽验证的失败值用了 `FIH_NOT_EQ` 加 `FIH_EQ` 的全枚举判断（第 2165 到 2197 行），第 2175 到 2177 行的注释说明了全查是抗故障注入。

DIRECT_XIP 与 RAM_LOAD 是镜像两种摆放的方式，DIRECT_XIP 的支让镜像原地执行，RAM_LOAD 的支把镜像搬进内存才运行，两条支在 `boot_load_and_validate_images` 成功以后走同样的调用（第 2719 行），两支是同一个函数名的两份定义，按第 787 行的大条件编译二选一，记录写失败的话，`FIH_SET(fih_rc, FIH_FAILURE)` 以后就跳出了，启动就在这里中止了（第 2205 到 2209 行，以及第 2719 到 2723 行的另一处）。被调的 `boot_add_shared_data` 咱们也看了一眼（`boot/bootutil/src/bootutil_loader.c` 第 268 到 302 行），两个配置门是并列的关系，开了度量走 `boot_save_boot_status`，开了数据共享走 `boot_save_shared_data`，都没开的话就是个空函数，共享区里的凭据 bootutil 自己不再读，交给了运行期软件去消费。

共享区里还有一组自述的条目咱们也交代，major 用了 `TLV_MAJOR_BLINFO`，写进了 `boot_save_shared_data`（`boot_record.c` 第 244 到 399 行），整段包在了 `MCUBOOT_DATA_SHARING_BOOTINFO` 里，记的内容是启动程序自己的形态，按什么换版策略编译、用什么签名算法、恢复方式走串口还是 USB DFU（一种 USB 的恢复通道）、启动的是哪个槽位、启动程序的版本号，以及每个镜像的安全计数器与可用镜像的最大尺寸，行号落在了第 327 到 358 行，安全计数的写入占第 360 到 374 行，最大尺寸的写入在第 376 到 391 行。安全计数走 FIH 的通道取值（第 362 行的 `FIH_CALL`），解码也过了 `fih_int_decode`（第 368 行），FIH 的防护在这里同样生效。第 364 行的注释说明有的平台只有一个 NV 计数器（掉电也不丢的计数器），取不到就跳过后续的镜像下标而不算失败，第 321 到 324 行的 `saved_bootinfo` 静态标志防了重写。

## U-Boot 的四笔度量插在搬运以前

U-Boot 的腿咱们从概念说起，度量启动（measured boot）是跟验证启动相对的概念，它不拦人而只把启动内容的指纹记了下来，MCUboot 的记录落在共享区，U-Boot 的记录落在 TPM 安全芯片的 PCR 里，TPM 咱们交代一句，它是板上可以配的一块安全芯片，PCR 的全名是 platform configuration register，指芯片里一组只能用累计哈希方式更新的寄存器，扩进去就回不来了。

度量的入口是 `bootm_measure`（`boot/bootm.c` 第 1121 到 1188 行），咱们把开头的一段贴出来。

```c
int bootm_measure(struct bootm_headers *images)
{
	int ret = 0;

	/* Skip measurement if EFI is going to do it */
	if (images->os.os == IH_OS_EFI &&
	    IS_ENABLED(CONFIG_EFI_TCG2_PROTOCOL) &&
	    IS_ENABLED(CONFIG_BOOTM_EFI))
		return ret;

	if (IS_ENABLED(CONFIG_MEASURED_BOOT)) {
		struct tcg2_event_log elog;
		struct udevice *dev;
		void *initrd_buf;
		void *image_buf;
		const char *s;
		u32 rd_len;
		bool ign;

		elog.log_size = 0;
		ign = IS_ENABLED(CONFIG_MEASURE_IGNORE_LOG);
		ret = tcg2_measurement_init(&dev, &elog, ign);
		if (ret)
			return ret;

		image_buf = map_sysmem(images->os.image_start,
				       images->os.image_len);
		ret = tcg2_measure_data(dev, &elog, 8, images->os.image_len,
					image_buf, EV_COMPACT_HASH,
					strlen("linux") + 1, (u8 *)"linux");
		if (ret)
			goto unmap_image;
```

四笔度量咱们对着行号数，镜像本体扩进了 PCR 8（第 1148 到 1150 行），事件描述串用了 `"linux"`，initrd 扩进了 PCR 9（第 1156 到 1158 行），描述串换成了 `"initrd"`。设备树（device tree）扩进了 PCR 1（第 1163 到 1167 行），事件类型取了 `EV_TABLE_OF_DEVICES`，开关在 `CONFIG_MEASURE_DEVICETREE` 的手里，默认值取的是 y，帮助文本说明了设备树里可能有每次启动都变的数据，想关也留了口，bootargs 环境变量扩进了 PCR 1（第 1175 到 1177 行），事件类型取了 `EV_PLATFORM_CONFIG_FLAGS`，环境里没有 bootargs 的话就按空串记。PCR 编号的分工背景归 TCG 的规范，TCG 是定这套约定的行业组织，源码里能看到的只有字面量 8、9、1，咱们按源码里的用法表述。

每笔都调了 `tcg2_measure_data`，算哈希、扩 PCR、写日志一步做完了，咱们把三步的机制留到下一节，开头的 `tcg2_measurement_init`（第 1142 行）备好了 TPM 与事件日志，结尾的 `tcg2_measurement_term`（第 1184 行）做了收尾。EFI 的镜像配了 `EFI_TCG2_PROTOCOL` 会自己度量，bootm 就跳过了（第 1126 到 1129 行），注释的原话是 “Skip measurement if EFI is going to do it”，大意是 EFI 要自己度量的，bootm 不用再量一遍了。整个函数体都包在了 `IS_ENABLED(CONFIG_MEASURED_BOOT)` 里（第 1131 行），配置关了就是个恒返回 0 的空壳。

配置的门道咱们也过一眼，`CONFIG_MEASURED_BOOT` 依赖的是 `HASH` 与 `TPM_V2`（`boot/Kconfig` 第 1142 到 1157 行），顺带选了 SHA1、SHA256、SHA384、SHA512、SM3（国产的密码哈希算法）五种哈希，度量用的地址与长度来自 `images->os.image_start` 与 `images->os.image_len`，由 `boot_get_kernel` 在 `bootm_find_os` 里给填好了（`boot/bootm.c` 第 351 到 352 行）。

状态机的推进按状态位走，咱们把 `bootm_run_states`（`boot/bootm.c` 第 1208 行起）里的门道捋一遍，每个状态位都置上而且此前无错的时候才执行对应的一段，度量排在 `BOOTM_STATE_FINDOS` 的后面（第 1230 到 1231 行），它的活是认镜像并把 `images.os` 填好，又排在 `BOOTM_STATE_LOADOS` 的前面（第 1250 行起），解压与搬运的活归它管。`boot_run`（第 1363 到 1375 行）默认把 `BOOTM_STATE_MEASURE` 位放进了状态表，位值 0x00001000 定义在 `include/image.h` 的第 420 到 432 行。`bootm`、`bootz`、`booti` 三条命令的状态表都带了同款（`cmd/booti.c` 第 147 行），booti 链的细节归后面讲 arm64 启动的篇。

所以度量拿到的字节是 `boot_get_kernel` 放在内存里的那段原样数据，搬运以前的形态，这个次序是咱们从状态机推出来的，源码的注释里没有明说。要点是第 1247 行的调用不接返回值，`bootm_measure` 失败了也不改变启动的流程，与 MCUboot 侧写不进记录就中止成了对照。

## tcg2 的三步与 TPM 命令帧

一笔度量的三步咱们看 `tcg2_measure_data`（`lib/tpm_tcg2.c` 第 538 到 558 行），有数据的话哈希算在数据上，没数据的话哈希算在事件体上（第 545 到 548 行的两个分支），随后把 PCR 扩了，末了把日志记了下来，只记事件不带独立数据的调用（分隔符、CRTM 的版本，CRTM 说的是度量链的起点），经 `tcg2_measure_event` 的宏走同一条路（`include/tpm_tcg2.h` 第 261 到 263 行）。

算哈希的活由 `tcg2_create_digest` 干（第 95 到 168 行），咱们跟着分支走，它按芯片当前启用的每个哈希 bank（算法档）各算了一份，五种算法在 switch 里逐个排了分支，SHA1、SHA256、SHA384、SHA512、SM3 各对应一个 `CONFIG_SHA*` 的编译门，芯片启用了而 U-Boot 没编的算法走 default 分支，打了 “unsupported algorithm %x”，然后 continue 跳了过去（第 154 到 157 行）。

咱们把扩与记这两步放在一起过一遍，扩 PCR 的活由 `tcg2_pcr_extend` 干（第 489 到 509 行），对每份摘要发一次底层的命令，记日志的活由 `tcg2_log_append_check` 干（第 207 到 228 行），它查了日志的余量，装不下的话打出的错误是 “log too large”，返回的值是 `-ENOBUFS`（第 215 到 220 行），装得下就按 TCG 的 `tcg_pcr_event2` 布局，把 PCR 号、事件类型、各算法的摘要、事件体，都写进了内存日志（第 170 到 205 行）。

初始化与收尾咱们也走了一遍，`tcg2_measurement_init`（第 621 到 649 行）开头把 TPM 的设备拿到手（第 626 行），跟着 `tpm_auto_start` 启动了它（本体在 `lib/tpm_api.c` 第 37 到 55 行），`tpm_init` 返回 `-EBUSY` 的时候视为已经初始化过了，这一步就放行了。跟着备好了事件日志（第 634 行），旧日志发现了就沿用，`CONFIG_MEASURE_IGNORE_LOG` 开着就忽略旧的，没发现就初始化新的日志头（`tcg2_log_prepare_buffer` 在第 560 到 619 行），最后把 U-Boot 的版本字符串 `version_string` 当第一笔事件记进了 PCR 0（第 640 到 642 行），事件类型取了 `EV_S_CRTM_VERSION`（`include/tpm_tcg2.h` 第 26 行），中途任何一步的失败都会调 `tcg2_measurement_term` 清场再上抛。

收尾的 `tcg2_measurement_term`（第 651 到 663 行）给 0 到 7 号 PCR 各写了一条 `EV_SEPARATOR` 的分隔事件，出错的时候写 0x00000001，成功的时候写 0xffffffff（第 654 行），再解除了日志的内存映射，事件日志（event log）咱们也交代过了，它与 PCR 的扩展同步追加，格式按 TCG 的 `tcg_pcr_event2`，PCR 的扩展给硬件留存，日志是给软件留存的，两边记的必须一致。

咱们跟着帧的拼装走一遍，最底层的命令帧在 `tpm2_pcr_extend` 里拼出来（`lib/tpm-v2.c` 第 343 到 398 行），一条 TPM2_PCR_Extend 的命令在这里拼装，命令码落在了 `TPM2_CC_PCR_EXTEND` 上，PCR 号摆在了句柄位（第 354 行）。摘要本体在偏移 33 以后用 `pack_byte_string` 填了进去（第 392 到 393 行），最后经 `tpm_sendrecv_command` 发了出去（第 397 行），授权区是平台默认授权的空壳 `TPM2_RS_PW`（第 358 行）。

咱们跟着发以前的检查走一遍，查的是芯片启用的算法 bank 是不是都被 U-Boot 支持（第 375 行的 `tpm2_check_active_banks`），不支持的话就打 `log_err`，`CONFIG_TPM_PCR_ALLOCATE` 开着的话再调 `tpm2_activate_banks(dev, 0)` 重新分配，注释说明了新分配要等下一次 TPM2_Startup 才生效，分配成功的路径还会复位板子（第 378 到 384 行），随后返回了 `-EINVAL`，摘要指针为空的话同样返回 `-EINVAL`（第 372 到 373 行），每次调用只带了一个算法的摘要，多算法由 `tcg2_pcr_extend` 循环逐次地调，到这一层不再是 U-Boot 的策略了，剩下的活是按 TPM2 规范把字节摆进命令帧，PCR 的历史从此多了一笔，抹不掉了。

## 走不通的情形，两边对记录失败的态度分了岔

MCUboot 侧的第一种情形咱们摆出来，MEDIUM 或 HIGH 档下毛刺把某个 `fih_int` 的 `val` 或者 `msk` 改掉了一个，下一次的 `fih_int_decode` 或者 `FIH_SET` 就会触发 `fih_int_validate`（头文件第 192 到 198 行），校验的比对 `x.val != (x.msk ^ _fih_mask)` 一成立就进 `FIH_PANIC`，落进了 `fih_panic_loop` 的九条自跳转里（C 文件第 74 到 90 行），函数不再返回了，启动程序就停死了，攻击拿不到继续执行的机会，攻击要是只想跳过一次比较的话，`FIH_EQ` 与 `FIH_NOT_EQ` 的两遍比较（头文件第 216 到 218 行）也会把不一致翻出来，同样进了死循环。

新改的代码在 `FIH_CALL` 的目标函数里用了 `return` 而不用 `FIH_RET` 的话，或者毛刺跳过了函数体里的 `FIH_RET`，CFI 的计数器就没有递减，`FIH_CALL` 展开里的 `fih_cfi_validate`（C 文件第 42 到 47 行）发现保存值与全局计数器不等，`FIH_PANIC` 进了死循环，头文件第 52 到 54 行的注释把这个约束写给了开发者，咱们把它当成本篇的实用注脚，凡走 FIH 通道的函数，返回的出口统一放在 `FIH_RET` 上。

MCUboot 侧的第二种情形咱们摆出来，前面讲 `FIH_RET` 缺失的那段是 CFI 一侧的注脚，所以编号里没有它，这一路的毛刺改的是 `fih_rc`，把它改成了预期集合以外的值，`MCUBOOT_VALIDATE_PRIMARY_SLOT` 开着的时候 `loader.c` 的第 2178 到 2183 行做了三连的判断，`FIH_NOT_EQ(fih_rc, FIH_SUCCESS)`、`FIH_EQ(fih_rc, FIH_FAILURE)`、`FIH_EQ(fih_rc, FIH_NO_BOOTABLE_IMAGE)` 逐个地比对，第 2175 到 2177 行的注释原话是 “Check for all possible values is redundant in normal operation it is meant to prevent FI attack”，咱们从注释里读出了缘由，毛刺可能把成功值改成了别的哨兵值，普通的“不等于成功就当失败”在这里就不够用了，合法的失败值也得逐个比对到，任何非成功的值都归并成了 `FIH_FAILURE` 以后 `goto out`，主槽就不启动了。

MCUboot 的共享区写不进去是第三种，`MCUBOOT_MEASURED_BOOT` 开着而镜像的 TLV 区里缺 boot record 条目或者期望哈希条目（镜像不是用签名工具正常签的），或者 `MCUBOOT_SHARED_DATA_SIZE` 配小了容量不够，`boot_save_boot_status` 的三处返回点咱们对着数，数出来的落点是第 170 到 172 行、第 186 到 188 行、第 205 到 207 行，返回的都是 -1。容量的路径在 `boot_add_data_to_shared_area` 的第 109 到 111 行返回了 `SHARED_MEMORY_OVERFLOW`，`boot_add_shared_data`（`bootutil_loader.c` 第 275 到 281 行）打了 “Failed to add image data to shared area” 以后就上抛了，`context_boot_go` 做了 `FIH_SET(fih_rc, FIH_FAILURE)` 以后就跳出了（第 2205 到 2209 行与第 2719 到 2723 行），启动中止了，主槽就不跳了，MCUboot 这边与 U-Boot 侧的下一种情形正好是分岔点。

U-Boot 侧的另一路是 TPM 起不来或者度量失败，咱们也把路径摆出来，`CONFIG_MEASURED_BOOT` 开着而板上没有可用的 TPM（`tcg2_platform_get_tpm2` 找不到设备），TPM 自检不过，或者事件日志的余量不足（`tcg2_log_append_check` 返回 `-ENOBUFS`），`tcg2_measurement_init`（`tpm_tcg2.c` 第 621 到 649 行）或者四笔度量里的任何一笔返回了非零。`bootm_measure` 带着错返回了（`boot/bootm.c` 第 1143 到 1144 行、第 1151 到 1152 行与第 1159 到 1160 行），第 1247 行的调用不接返回值，错误就被丢了，启动照常地往下走（第 1250 行装载），PCR 少记了一笔或者全没记，事后核对缺了凭据，系统当天照常开了机。

芯片启用了 U-Boot 没编的算法是附带的一种，TPM 平台分配了某个算法 bank 而 U-Boot 没编对应的 `CONFIG_SHA*`（比如 SHA384），`tcg2_create_digest` 的 default 分支打了 “unsupported algorithm %x” 然后 continue 跳了过去（`tpm_tcg2.c` 第 154 到 157 行），该算法的摘要缺了但函数返回 0，查到底层的话 `tpm2_pcr_extend` 的 `tpm2_check_active_banks` 过不去（第 375 到 387 行），打了 “Cannot extend PCRs if all the TPM enabled algorithms are not supported”，`CONFIG_TPM_PCR_ALLOCATE` 开着就重分配 bank 并且返回了 `-EINVAL`，度量带着缺失的算法档继续，或者扩失败沿着上一段的路径被丢了，两种走法咱们数下来都不挡启动，不挡启动的形状到这就数齐了。

## 终点与交接

终点的状态咱们分开数，MCUboot 侧 `boot_go` 把整条启动决策包进了一个 `FIH_CALL`（`loader.c` 第 2756 到 2768 行），失败值沿 FIH 的通道回到了平台入口，记录侧 `boot_save_boot_status` 把 boot record 的 TLV 与镜像哈希写进了 `MCUBOOT_SHARED_DATA_BASE` 起的共享区（`boot_record.c` 第 232 到 235 行），bootutil 自己不再读它了，交给了运行期软件消费。

MCUboot 的验证与记录全程只写了一处外部状态，咱们把外部足迹清点一遍，就是共享区（`boot_record.c` 第 73、114、117 行的三次写），外加进程内的静态标志 `shared_memory_init_done`（第 49 与 76 行）与 `saved_bootinfo`（第 39 与 394 行），flash 是没动的，槽也是没动的，返回给平台的 `boot_rsp` 里填的三项 `br_flash_dev_id`、`br_image_off`、`br_hdr`（`loader.c` 第 137 到 139 行），三项都经过了两份比对的防护。

U-Boot 侧动了什么咱们也数清，TPM 的 PCR 8、9、1 被扩展了，扩进去就回不去了，往后就只能往上攒了，内存里的 TCG 事件日志被追加，0 到 7 号 PCR 在收尾的时候各多了一条分隔事件（`tpm_tcg2.c` 第 657 到 659 行），系统内存里的镜像本体没动，度量拿的就是搬运以前的原文。

咱们把本篇跟上一篇接起来，上一篇答的是内容是不是真的，本篇答了两件相邻的事，FIH 答的是检查本身有没有被跳过，记录答启动过程有没有留下查得到的凭据，三件事合起来才是完整的信任，验过、验的过程没被骗、验的结果有案可查。

证据的口径咱们照实报，本篇只看了源码，两边的构建都没有做过，QEMU 与真正的开发板上咱们没有观察过任何一次比较、哈希或者记录的写入，真实的毛刺攻击响应、TPM 硬件上的 PCR 值变化、共享区在运行期软件侧的消费，都没有运行的证据，有几件事咱们核不到，列成了清单。

- `MCUBOOT_SHARED_DATA_BASE` 与 `MCUBOOT_SHARED_DATA_SIZE` 是移植层的宏，Zephyr 是一个开源的实时操作系统，MCUboot 专为它写的那一层就跑在它上面，一侧的定义点咱们没采到，正文只写了移植层提供地址与大小，没给数值。
- PCR 编号 8、9、1 的分工背景归 TCG 的规范，源码里只有字面量与 `EV_*` 常量，咱们按 U-Boot 源码里的用法表述。
- `bootm_measure` 度量搬运以前的字节，这个次序是咱们从状态机推出来的，源码注释没有明说。
- `version_string` 的定义点咱们没采，正文只写了 U-Boot 的版本字符串。
- `cmd/booti.c` 咱们只核到了状态表的一行，booti 链的度量细节没有展开。
- 签名工具侧生成 boot record 的部分咱们只核到了文件存在，签名时填零的依据是 `boot_record.c` 第 219 到 222 行的注释。

MCUboot 侧的启动响应交回平台入口以后就是跳转，交接的约定与跳转归后面两篇，共享区里的凭据交给了运行期软件与验证服务，U-Boot 侧的 `bootm_run_states` 继续走装载与跳转，PCR 与事件日志留给了操作系统侧的远程证明，远程证明（attestation）咱们交代一句，它指拿 PCR 值向验证方证明启动了什么，跳转以前双方要摆好什么。

咱们把编六收在这里，五篇连起来答的是启动哪一份镜像，候选的来源、选择的归属、静态的检查、校验与签名，一路核到了共享区里的凭据与启动的记录。编七交给应用或操作系统接手的是交接这一段，头一篇查的是交接的约定，寄存器、执行权限、地址映射与内存归属都在查的清单里，往后的几篇一路走到第一个任务或者内核入口真的跑起来了，清理与缓存的收尾也排在编七里。
