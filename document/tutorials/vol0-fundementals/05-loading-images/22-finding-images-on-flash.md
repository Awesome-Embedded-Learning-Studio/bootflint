---
title: "22 · 裸 Flash 怎么找镜像：固定地址、分区和存放镜像的槽位"
description: "跟着 MCUboot 的 flash area 表走一遍查表路，库只认编号，sim 在运行期建表，Zephyr 从设备树展开静态数组，对照 U-Boot 写死的偏移与介质上的分区表。"
chapter: 5
order: 22
platform: mcuboot
difficulty: advanced
language: c
tags:
  - mcuboot
  - flash-map
  - partition
  - u-boot
---

# 裸 Flash 怎么找镜像：固定地址、分区和存放镜像的槽位

本篇是编五的头一篇，接的是编四收束的地方。上一篇咱们停在[哪些设备由自己初始化，哪些可以沿用固件提供的读写服务](../04-hardware-and-driver-init/21-own-drivers-or-firmware-services.md)的那一篇里，那一篇给编四收了尾，留下的问题是镜像摆在介质的什么位置。咱们就从这一问题起，本篇假设咱们会 C 的基本语法，也读过编四里的篇目，手边要有 MCUboot（一个开源的启动程序库，管固件镜像的校验、选择和换版）与 U-Boot 的工作副本，bootflint（咱们自己在写的启动程序）的代码不参与。本篇只读了源码，构建咱们没有做，QEMU 与真正的开发板上也没有观察过，下面的行号全部对着咱们取的提交。

本篇读的是 MCUboot，移植层是它底下要配的那一半，咱们取的提交是 `e78d55046bc3`。主线走的是它的 sim 移植，sim 是配套的测试环境，表这个概念在那里有一份最完整的现成实现，库侧的引用取 `boot/bootutil/`，sim 侧的引用取 `sim/`。Zephyr v4.4.2（一个开源的实时操作系统，MCUboot 专为它写的那一层跑在它上面）那一侧的表实现，咱们借它存储子系统里的三份文件，来讲设备树的分区怎么变成表，设备树（device tree）是描述板上有什么硬件的那棵数据结构。对照的腿是 U-Boot，咱们取的提交是 `40bafcab3bea`，取的是它写死偏移的宏与 `disk/part.c`。起点是库里头一回要表的地方，终点落在 `flash_area_open` 查到表项、交出指针的那一行，沿路的顺序按依赖排，表项的字段在前头，建表与查表的事跟在后面，设备树的展开再往后，对照面放在收尾的位置。

## 起点：库里只有编号，表由移植层给

咱们进门前把词对齐。头一个词说的是表，表是一张编号到位置的对照，一边摆的是区域编号，另一边摆的是芯片、偏移、长度组成的位置，库拿编号换的是位置。固定地址是构建期写死的数字，启动的时候照读。分区说的是给一段介质起名字、定边界，它的来源有两种，一种的出处是固件，另一种的出处是介质上自带的数据。槽位是 MCUboot 在分区之上按用途起的编号，每份镜像配的是两个槽，现役的一份叫主槽，备用的一份叫副槽，换版算法再配一块名叫 scratch 的中转区。固定地址、分区、槽位这三层落到结构体上就是 `struct flash_area` 的三个字段，`fa_device_id` 记的是哪块芯片，`fa_off` 记的是这段从设备起点数起第几字节，`fa_size` 记的是长度，编号 `fa_id` 是库查表的唯一依据。

库里头一回要表的地方在 `boot/bootutil/src/bootutil_loader.c` 的第 322 行，咱们要找的函数是 `boot_open_all_flash_areas`，它拿镜像号加槽号的坐标，换出了区域编号，第 323 行调 `flash_area_open` 去查了表。库在编号这一步见到的只是个 8 位整数，编号怎么换算成表项的问题，库里是不管的，全交给了移植层。分工写在了 `docs/PORTING.md` 里，第 81 到 83 行说结构的实现随平台定，唯一的限制是编号必须唯一绑定到设备、偏移和长度，第 90 行又给了实现样子的示例。所以 MCUboot 仓库里没有一张统一的表，本篇走的是两份现成实现，sim 的表在运行期建，Zephyr 的表在编译期展开成静态数组。

## 表项里记的是哪几个数

表项的类型叫 `struct flash_area`，flash area 咱们译作闪存区域，说的就是表里的一项，一段介质上带起点、长度、编号的区域。声明在 MCUboot 的 `sim/mcuboot-sys/csupport/storage/flash_map.h` 第 53 到 76 行，头文件是 sim 移植自带的接口声明，Mynewt 是一种嵌入式的实时操作系统，声明从它的 flash_map 移植了过来。咱们把原文贴出来。

```c
struct flash_area {
    /**
     * This flash area's ID; unique in the system.
     */
    uint8_t fa_id;

    /**
     * ID of the flash device this area is a part of.
     */
    uint8_t fa_device_id;

    uint16_t pad16;

    /**
     * This area's offset, relative to the beginning of its flash
     * device's storage.
     */
    uint32_t fa_off;

    /**
     * This area's size, in bytes.
     */
    uint32_t fa_size;
};
```

五个字段咱们挨个认。`fa_id` 是全系统唯一的编号，注释写的 `unique in the system` 就是这个意思。`fa_device_id` 标的是这块区域在哪块芯片上，多芯片的系统靠它区分。`fa_off` 记的是偏移，注释专门说了是相对设备起点的偏移，这一点到了对照 U-Boot 的时候还要用。`fa_size` 记的是长度。`pad16` 是个不扛信息的对齐填充。

表整张放在哪里的问题，同文件开头的注释列了三种摆法（第 27 到 43 行），一种是放在文件系统里的文件里，一种是编译进了代码，一种是出厂时烧在 flash 的固定位置。裸 Flash 走的是第二种或第三种，表跟固件是一起定死的，sim 的数字写在测试代码里，Zephyr 的表从设备树展开进固件。注释还提醒了表要跟链接脚本、下载脚本对得上，咱们照实转述在这，出处就是文件开头的这段注释。

咱们补看一个结构，同一个头里还装着一份 `struct flash_sector` 的定义（第 85 到 95 行），它描述的是区域内部的擦除单元，它的两个字段是偏移加长度，注释加了括号说明偏移相对的是区域起点而不是设备起点。库拿它管的是槽位内部的擦除边界，扇区表怎么查的细节本篇不展开，字段的语义记在这里就够了。结构的约束 PORTING.md 也写了，实现的样子随平台定，Zephyr 移植的库代码经一组访问函数碰字段（`boot/zephyr/include/flash_map_backend/flash_map_backend.h` 第 60 到 102 行），结构本体长什么样的问题，由平台说了算。

## sim 的表：测试代码在运行期建出来

sim 是 MCUboot 配套的测试环境，用 Rust 写的，表是测试代码在运行期构建的，再按 C 的布局交给库。建表的本体是 `AreaDesc::add_image`，在 MCUboot 的 `sim/mcuboot-sys/src/area.rs` 第 35 到 91 行，咱们把函数开头连同注释贴出来（第 35 到 52 行）。

```rust
    /// Add a slot to the image.  The slot must align with erasable units in the flash device.
    /// Panics if the description is not valid.  There are also bootloader assumptions that the
    /// slots are PRIMARY_SLOT, SECONDARY_SLOT, and SCRATCH in that order.
    pub fn add_image(&mut self, base: usize, len: usize, id: FlashId, dev_id: u8) {
        let nid = id as usize;
        let orig_base = base;
        let orig_len = len;
        let mut base = base;
        let mut len = len;

        while nid > self.areas.len() {
            self.areas.push(vec![]);
            self.whole.push(Default::default());
        }

        if nid != self.areas.len() {
            panic!("Flash areas not added in order");
        }
```

咱们把函数收的四个参数摆一遍，摆出来的是槽位起点、长度、用途名、芯片号。编号的硬检查在第 50 到 52 行，表项必须从 0 号起连续地编号，跳了号就 `panic`，测试当场就崩掉了。用途名用的是 `FlashId` 枚举（第 231 到 242 行），六个值编了号，`BootLoader` 占的是 0 号，第 0 号镜像的主槽 `Image0` 是 1 号、副槽 `Image1` 是 2 号，scratch 排在 3 号的位置，第 1 号镜像的两个槽 `Image2`、`Image3` 排的是 4 号和 5 号，库里 `fa_id` 的取值就是这一串。

循环的部分咱们转述。循环对着的是这块芯片的扇区表，扫到起点以前的扇区就跳了过去，凑够了长度就停（第 57 到 62 行），起点没落在扇区边界上的话，第 63 到 65 行的检查当场 `panic`，报的是 `Image does not start on a sector boundary`。每个贴着边界的扇区建成一项表项，起点与长度逐扇区地累加（第 67 到 76 行），长度要是扫完了还有剩，第 79 到 81 行的 `panic` 报的是 `Image goes past end of device`。同一槽位另外还存了一份整体项，用的是原始起点与总长，切开的明细跟整体项并存。

这个约束的道理咱们说一遍，槽位贴着擦除单元的边界来圈，因为擦除是按扇区做的，镜像的头要是横在两个扇区的中间，擦这一槽就免不了伤到镜像自己。这一层约束在表生成的时候就查了，不留给启动的时候，sim 用 `panic` 把写错布局的测试当场拦下了。

具体的数字咱们拿一块布局来看，在 MCUboot 的 `sim/src/image.rs` 第 683 到 697 行，`make_device` 函数里的 `K64f` 分支。一块 512 千字节的芯片，扇区是 4096 字节的，一共给了 128 个，主槽的起点是 `0x020000`，长给了 `0x020000`，副槽的起点是 `0x040000`，长同样给了 `0x020000`，scratch 的起点是 `0x060000`，长只给了 `0x001000`，恰好一个扇区的大小。`0x000000` 到 `0x020000` 的 128 千字节空着没进表，真实的布局里这一段常是启动程序自己的位置，sim 里没有真的启动程序，表里也就没有那一项了。这些十六进制数就是固定地址最直白的样子，真实的项目里同样的数字写在设备树的分区节点或板级头文件里，sim 把它们摆在了测试代码里，摆的位置不同，性质是一样的，构建期就定死了，启动的时候照读。`make_device` 按 `DeviceName` 枚举一支一支地写死，这样的布局有十来种，选哪个由测试的参数定。

## 查表的两端：编号换回一个指针

Rust 建好的表落到 C 的 `struct area` 与 `struct area_desc` 一对结构里，在 MCUboot 的 `sim/mcuboot-sys/csupport/run.c` 第 243 到 253 行，`struct area_desc` 里装了 16 个表项，每项一份整体项加一份切开的明细数组加一个编号。表的注入点在 `invoke_boot_go` 的第 271 行，进门前 `sim_set_flash_areas(adesc)` 把表挂上了全局指针，退出了再清掉，同一次 `boot_go` 期间表是全局唯一的。查表的动作咱们贴出来（第 379 到 397 行）。

```c
int flash_area_open(uint8_t id, const struct flash_area **area)
{
    uint32_t i;
    struct area_desc *flash_areas;

    flash_areas = sim_get_flash_areas();
    for (i = 0; i < flash_areas->num_slots; i++) {
        if (flash_areas->slots[i].id == id)
            break;
    }
    if (i == flash_areas->num_slots) {
        printf("Unsupported area\n");
        abort();
    }

    /* Unsure if this is right, just returning the first area. */
    *area = &flash_areas->slots[i].whole;
    return 0;
}
```

咱们跟着扫表的动作走一遍，`flash_area_open` 拿编号线性地扫表（第 385 到 388 行），扫到就返回整体项的地址（第 395 行），扫完了没命中，打印 `Unsupported area` 之后就 `abort()` 了（第 389 到 392 行），进程当场就终止了。第 394 行的注释是作者自己标注的含糊处，返回的是整体项而不是切开的明细，扇区明细走别的函数去取。sim 是个测试的环境，选 `abort` 而不是返回错误码，因为编号不存在就意味着测试代码自己写错了布局。

主线到这一步就到了终点，后头剩的是支线与收束，`flash_area_open` 返回的是 `const struct flash_area *`，`fa_off` 就是槽位在设备上的偏移，库拿到了指针以后，往后的读写都拿相对偏移当基准，表本身到这一步就退场了。Zephyr 一侧同一个动作在它的 `subsys/storage/flash_map/flash_map.c` 第 46 行，也是查到就返回表项的指针，读的动作咱们转述一句，读的是 `flash_read(fa->fa_dev, fa->fa_off + off, ...)`（第 63 行），偏移从头到尾都是相对设备的。

库那一头咱们贴出来，出处是 MCUboot 的 `boot/bootutil/src/bootutil_loader.c` 第 321 到 330 行，函数由 `boot/bootutil/src/loader.c` 第 1971 行调了进来，外层的镜像迭代咱们转述，内层的槽循环在贴出的段里。

```c
        for (slot = 0; slot < BOOT_NUM_SLOTS; slot++) {
            fa_id = flash_area_id_from_multi_image_slot(image_index, slot);
            rc = flash_area_open(fa_id, &BOOT_IMG_AREA(state, slot));
            ASSERT(rc == 0);

            if (rc != 0) {
                BOOT_LOG_ERR("Failed to open flash area ID %d (image %d slot %zu): %d",
                             fa_id, image_index, slot, rc);
                goto out;
            }
        }
```

咱们数内层的循环，它的每个组合走两步，第 322 行的映射函数把镜像号加槽号换成了区域编号，第 323 行 `flash_area_open` 拿编号查了表，成功的指针直接写进 `BOOT_IMG_AREA(state, slot)`。失败的话跳到函数尾部的 `out` 标号，已经开过的区域全部关掉再返回非零，关区域的调用在第 345 到 347 行，返回的 `return rc` 在第 349 行，半开的状态不会留下来。

咱们把映射函数的来历交代了，它每个移植都自带了一份，Zephyr 版在 MCUboot 的 `boot/zephyr/flash_map_extended.c` 第 129 行，sim 版在 `run.c` 的第 367 行，库里两边都不假设编号的具体数字。scratch 的区域要开了 `MCUBOOT_SWAP_USING_SCRATCH` 才补开（第 334 到 336 行），整个函数在单镜像的配置下不编译，第 304 行的条件编译把它连同收尾一起包住了，定义了 `MCUBOOT_SINGLE_APPLICATION_SLOT` 或 `MCUBOOT_SINGLE_APPLICATION_SLOT_RAM_LOAD` 的时候走的是另外的开区域方式。

## Zephyr 的表：设备树在编译期展开成静态数组

MCUboot 的 Zephyr 移植不自己建表，用的是 Zephyr 存储子系统的表，出处换成 Zephyr v4.4.2 的 `subsys/storage/flash_map/flash_map_default.c` 第 57 到 68 行。设备树的交代放在了开头，这里补的是分区的边界写在它的节点里。数组本体咱们贴出来。

```c
/* We iterate over all compatible 'fixed-partitions' nodes and
 * use DT_FOREACH_CHILD to iterate over all the partitions for that
 * 'fixed-partitions' node.  This way we build a global partition map
 */
const struct flash_area default_flash_map[] = {
	DT_FOREACH_STATUS_OKAY(zephyr_mapped_partition, MAPPED_AREA_FOREACH)
	DT_FOREACH_STATUS_OKAY(fixed_partitions, FOREACH_PARTITION)
	DT_FOREACH_STATUS_OKAY(fixed_subpartitions, FOREACH_PARTITION)
};

const int flash_map_entries = ARRAY_SIZE(default_flash_map);
const struct flash_area *flash_map = default_flash_map;
```

咱们对着展开的结果念。数组里的每一项由 `DT_FOREACH_STATUS_OKAY` 配上处理宏展开出来，来源是设备树里每个使能的 `fixed-partitions` 节点的子节点。表项宏填的字段是编号、偏移、设备、长度（第 30 到 34 行），设备那一栏在 Zephyr 的结构里叫 `fa_dev`，跟 sim 的 `fa_device_id` 名字不同。展开的结果是个普通的静态数组，数组多长由设备树里分区的个数决定，编译期就定死了。分区的 `reg` 属性是槽位固定地址的源头，设备树的源文件咱们的工作副本里没有，节点长什么样咱们核不到，机制就照宏与分区名来讲了。

咱们把同位置的动作也看了，它在 `subsys/storage/flash_map/flash_map.c` 的第 29 到 49 行，按编号在数组里线性地查（第 37 行），查不到返回的是 `-ENOENT`（第 39 行），设备没就绪返回的是 `-ENODEV`（第 42 到 44 行），查到返回的是指针（第 46 行）。跟 sim 的 `abort` 摆在一起看就清楚了，错误码交回了调用方，库才有了收拾现场的机会，这个差别在走不通的情形里还要用到。

编号的链路咱们接着看。Zephyr 的头 `include/zephyr/storage/flash_map.h` 第 370 到 380 行有 `PARTITION_ID` 这个宏，它把分区的节点标签换成了分区 ID，ID 是构建系统给每个分区节点算出的整数，具体数值依赖设备树的生成物，咱们的工作副本里没有构建产物，数值咱们核不到，咱们照实记成待验证。MCUboot 的 `boot/zephyr/include/sysflash/sysflash.h` 第 78 到 89 行拿这批 ID 拼出静态数组，咱们贴出原文。

```c
static inline uint32_t __flash_area_ids_for_slot(int img, int slot)
{
    static const int all_slots[] = {
        FOR_EACH_NONEMPTY_TERM(PARTITION_ID, (,), ALL_AVAILABLE_SLOTS)
    };

    if (img < 0 || img >= MCUBOOT_IMAGE_NUMBER || slot < 0 || slot > 1) {
        return -EINVAL; /* flash_area_open will fail on that */
    }

    return all_slots[img * 2 + slot];
};
```

咱们把下标的规律数一遍。下标公式是咱们要记的 `img * 2 + slot`，0 号镜像的主槽占的是下标 0、副槽占的是下标 1，后面的照这个规律排，这个排布正是配对宏写死的顺序。配对在 `sysflash.h` 的第 22 到 30 行，`slot0_partition` 配 `slot1_partition` 是第 0 号镜像的两个槽，一路排到第 7 号镜像的 `slot14_partition` 与 `slot15_partition`，八对宏撑起了从镜像槽号到分区名的完整映射。边界检查把镜像号超界、槽号不是 0 或 1 的请求挡成了 `-EINVAL`（第 84 到 86 行），注释里作者自己写了后果，照注释的说法 `flash_area_open` 就会在那上头失败。

对外的宏把库里的名字接到这套机制上，主槽的宏是 `FLASH_AREA_IMAGE_PRIMARY(x)`，副槽的宏是 `FLASH_AREA_IMAGE_SECONDARY(x)`（第 101 到 102 行），scratch 的宏只在没有 move 与 offset 两种换版算法的时候才定义，条件的出处是第 104 到 106 行。单槽配置走的是另一支，主槽副槽都指到了 `slot0_partition`（第 112 到 113 行），表里就没有第二个槽了。白话咱们收一句，分区名由板上的设备树给出，编号由构建系统算了出来，槽号由协议定了下来，三层各管各的，库要的是第 0 号镜像的备用槽，这一层翻译成查 `slot1_partition` 的 ID，再拿这个 ID 去表里换了偏移。

## 对照的一路：U-Boot 把位置写进构建配置

对照面咱们走到 U-Boot，它分两级的板子上有一小份叫 SPL 的程序，被芯片里改不了的启动 ROM 带起来，再去带完整的 U-Boot 本体，本篇只看它从介质取下一级的位置。U-Boot 的传统做法没有表，下一级镜像的位置是一个配置常数，NOR 一路的出处是 `common/spl/spl_nor.c` 第 23 到 26 行，生效的配置是 `CONFIG_SPL_NOR_SUPPORT`。咱们贴出原文。

```c
unsigned long __weak spl_nor_get_uboot_base(void)
{
	return CFG_SYS_UBOOT_BASE;
}
```

NOR 是一种内存映射的介质，读的时候直接按总线地址取，SPL 装载下一级用的位置就是 `CFG_SYS_UBOOT_BASE` 给的，装载的尾段在第 106 到 109 行，`spl_load` 从 `spl_nor_get_uboot_base()` 给的位置读起。这个宏由各板的配置头文件定义，咱们核到一例，某块板的配置头文件里写的是 0x130000 减 0x40（`include/configs/uniphier.h` 第 163 行），本册常用的 RK3188 板不走 NOR 路，这个例咱们只当样子看。开了 `CONFIG_SPL_OS_BOOT` 的话还有一条岔路，试的是直接装载内核（第 87 到 99 行），不成的话再回落到装载 U-Boot。

SPI NOR 是不能按地址映射的，靠的是命令指定偏移，`common/spl/spl_spi.c` 第 37 到 40 行的函数返回的就是 flash 内的偏移，生效的配置是 `CONFIG_SYS_SPI_U_BOOT_OFFS` 加 `CONFIG_SPL_SPI_LOAD`。咱们贴出原文。

```c
unsigned int __weak spl_spi_get_uboot_offs(struct spi_flash *flash)
{
	return CONFIG_SYS_SPI_U_BOOT_OFFS;
}
```

偏移的数值进了构建菜单，在 `common/spl/Kconfig` 的第 1607 到 1614 行，sunxi 平台的默认是 0x8000，其余的默认是 0x0，同类的常数还有 NAND 与 OneNAND 各一份，宏名给了 `CONFIG_SYS_NAND_U_BOOT_OFFS` 与 `CONFIG_SYS_ONENAND_U_BOOT_OFFS`。口径咱们点明，MCUboot 表里的 `fa_off` 是相对设备起点的偏移，U-Boot 这一路的 `CFG_SYS_UBOOT_BASE` 是映射后的总线地址，`CONFIG_SYS_SPI_U_BOOT_OFFS` 量的是 flash 内偏移，两边量的不是同一种东西，换算成绝对地址是后一步的事。两处的函数都是弱符号，板级可以覆盖成自己的数值或逻辑，`SPL_LOAD_IMAGE_METHOD`（第 109 行）把 NOR 路注册成 `BOOT_DEVICE_NOR` 的装载方式，SPL 按启动介质挑好了方法。咱们把两边的摆法对照了一下，这一路的位置放在了构建配置里，表是没有的，改了布局就要重编固件，换来的是最少的代码与最快的启动，代价是没有运行期调整的余地。

## 对照的另一路：分区表在介质上

另一路咱们看 U-Boot 的分区表，它与 MCUboot 的表不是同类物。数据是摆在介质上的，MBR 与 GPT 都是介质上自带的数据，前者是传统 PC 的分区格式，后者是它的后继，固件里带的是解析器。每个分区驱动的声明用的是 `U_BOOT_PART_TYPE`（`include/part.h` 第 532 到 534 行），链接器把全树的这类项收进了驱动表，收拢的机制讲在[板级代码和设备树：启动程序怎么知道板上有什么](../04-hardware-and-driver-init/19-board-code-and-device-tree.md)的那一篇里，登记设备驱动用的是同一个。配置的开关是 `CONFIG_PARTITIONS` 加各分区类型，编进了固件的才进表。

介质类型未知的时候，分胜负靠的是探测，本体落在了 `part_driver_lookup_type` 这个函数上，出处是 U-Boot 的 `disk/part.c` 第 50 到 73 行，咱们贴出前半（第 50 到 66 行）。

```c
struct part_driver *part_driver_lookup_type(struct blk_desc *desc)
{
	struct part_driver *drv =
		ll_entry_start(struct part_driver, part_driver);
	const int n_ents = ll_entry_count(struct part_driver, part_driver);
	struct part_driver *entry;

	if (desc->part_type == PART_TYPE_UNKNOWN) {
		for (entry = drv; entry != drv + n_ents; entry++) {
			int ret;

			ret = entry->test(desc);
			if (!ret) {
				desc->part_type = entry->part_type;
				return entry;
			}
		}
```

贴出的段咱们对着念。逐个调驱动的 `test`（第 61 行），探中了就把类型记下（第 63 行），类型已知的时候直接按类型取（第 67 到 69 行）。EFI 分区驱动的表项在 `disk/part_efi.c` 第 1248 到 1255 行，`test` 填的是 `part_test_efi`，它读的是 0 号块里的 MBR，验的是保护性 MBR，验不过的话就返回失败，GPT 头的特征签名要等到解析分区的时候才查（`part_efi.c` 第 98 行）。

查到驱动以后 `part_get_info`（第 371 到 375 行）把第 N 个分区的起点扇区、长度、名字填进了 `struct disk_partition`，它委托给按类型分发的函数，那一段咱们只核到委托关系，没有做逐行的展开，照实记下了。这一步输出的是“第几个分区从第几个扇区开始”，和 MCUboot 表项里 `fa_off` 回答的其实是同一个问题，两边的差别在于数据的来源，固件里的分区表与介质上的分区表，咱们在本篇把两种来源都见到了。

## 走不通的四种情形

咱们摆的头一种情形是编号不在表里。触发的样子是布局没配 scratch，代码却开了 `MCUBOOT_SWAP_USING_SCRATCH`，库照常去开 scratch 的区域，`flash_area_open` 线性地扫完没有命中（`run.c` 第 385 到 388 行），打印 `Unsupported area` 之后就 `abort()` 了（第 390 到 391 行），进程当场就终止了。测试环境里这是布局与配置不一致的硬信号，库没有从错误里恢复的机会，真实的移植层不会选 `abort`，Zephyr 的同位置返回的是 `-ENOENT`（`flash_map.c` 第 38 到 39 行），错误就交给了调用方处理。

咱们看的第二种情形出在槽位起点上。起点落在了扇区中间，比如扇区是 4 千字节的而起点写成了 0x020100，`area.rs` 第 63 到 65 行的边界检查成立，报出来的是 `Image does not start on a sector boundary`，表就建不起来了，测试在构建布局的阶段就崩了，到不了库的代码。对应的真实后果是擦除按扇区做，镜像头横在扇区中间的槽位没法独立地擦写，换版算法就会破坏镜像的本体。

咱们数到第三种情形，是长度越过了设备尾。起点加长度超过了总容量，比如 128 个 4 千字节扇区的芯片上请求 0x020000 起长 0x1F0000，扇区扫完了长度还有剩，`area.rs` 第 79 到 81 行报出来的是 `Image goes past end of device`。真实硬件上对应的问题是分区表写着超出芯片容量的区域，读写就落在了设备边界外，驱动层就报错了。

咱们看的第四种情形落在 Zephyr 的一侧，编号是查不到的。设备树里缺了分区节点，比如只有 `slot0_partition`、没有 `slot1_partition` 的时候，映射函数照样算出了 ID，表里却没有对应的项，`flash_area_open` 返回的是 `-ENOENT`（第 38 到 39 行）。回到 `bootutil_loader.c` 的第 323 行，返回值是非零的，调试构建里第 324 行的断言触发，第 326 到 330 行的日志打了出来，把镜像号、槽号、编号都带上了，能直接定位到设备树缺的那个分区。

收尾的动作咱们也记了，第 345 到 347 行把已经打开了的区域全部关掉，函数返回的是非零值，启动流程在开区域这一步就停住了，半开的状态没有留下来。

## 终点：表交出偏移以后退场

终点咱们分开数。接到的是一组抽象的坐标，说的是第几号镜像配第几号槽，坐标到介质位置的换算全靠移植层注入的表，sim 的表在进门前挂上了全局指针，Zephyr 的表是链接进去的静态数组，芯片本身的设备对象也是移植层给的，库这一边不碰驱动的任何细节。改了的只有内存，每槽多了一份表项指针，开了 scratch 的配置再多一份，flash 介质本身的一个字节都没有动过，表全程是只读的。失败的时候指针全部收回，开过的每一处都关到了位。

咱们把留给下一段的东西数出来，留下的是基准偏移。往后的读写都拿 `fa_off` 这个偏移当基准，镜像头读的位置从 `fa_off` 起算，槽尾的元数据按 `fa_off` 加 `fa_size` 往回算，擦除与复制都是按相对偏移进行的。跳转用的绝对地址怎么换算是另一条路，本篇走的路只到表给出偏移为止。对照的腿上，`part_get_info` 报出了分区位置以后，文件系统探测就接了手，那已经是下一篇的事了。

证据咱们照实报，本篇只读了源码，构建是咱们没有做的，QEMU 与真正的开发板上也没有观察过。有几件事咱们核不到，列成了下面的清单：

- 设备树生成出来的分区 ID 是什么整数值，咱们核不到，它依赖构建产物，工作副本里没有构建产物。
- `CFG_SYS_UBOOT_BASE` 在具体板上的取值只核了一块板的头文件，RK3188 那块板是不走 NOR 路的。
- sim 的 K64f 数字是测试自定的布局，跟真实芯片的手册数据没有对过。
- `spl_load` 读到无效镜像头时的行为只核到了调用点，里面的分支没有展开。
- 分区信息的委托链只核到了委托关系，中间的类型分发没有逐行看。
- SPL 由启动 ROM 带起与 MBR、GPT 的沿革是通用背景，本篇的源码里没有核。

编五的路从本篇开了头，表把偏移交了出来，镜像怎么从设备、分区走到文件系统里的，下一篇就接了手。下一篇是[从磁盘块到文件：设备、分区和文件系统分别做什么](23-from-disk-blocks-to-files.md)，U-Boot 的 `load` 命令沿着块设备、分区、文件系统探测一路走到读文件，咱们在那里见。
