---
title: "20 · U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备"
description: "跟着 device_probe 从预检查走到驱动 probe，数清十六步的次序、四个触发口与失败时的回滚。"
chapter: 4
order: 20
platform: u-boot
difficulty: intermediate
language: c
tags:
  - driver-model
  - probe
  - device-tree
  - u-boot
---

# U-Boot 驱动绑定与探测：选到驱动以后，何时真正初始化设备

本篇假设咱们会 C 的基本语法，也读过同一编前面的篇目，手边要有 U-Boot 提交 `40bafcab3bea` 的工作副本，板级配置取的还是 `configs/rock_defconfig`，板子与第 19 篇用的是同一块，Rockchip RK3188 的 Radxa Rock。上一篇咱们停在[板级代码和设备树：启动程序怎么知道板上有什么](19-board-code-and-device-tree.md)，设备都绑好了名字，寄存器层面的动作还是零。本篇只看了源码，构建笔者没有做，QEMU 与真正的开发板也没有跑过，下面的话全部来自读源码，行号全部对着咱们取的提交 `40bafcab3bea`。

本篇咱们把绑定留下的后半程走完，绑定建的是记录，探测做的才是初始化，寄存器的读写全发生在探测这一头。主路径集中在 `drivers/core/device.c` 第 485 到 621 行的 `device_probe`，整条链的十六步都装在同一个函数里，生效的配置是 `CONFIG_DM`，它是 `ARCH_ROCKCHIP` 选中的，来历咱们在第 19 篇核过。咱们顺着四个触发口进函数，十六步的次序挨个数完，失败的时候代码怎么把设备拆回去也看一遍，路走完了的时候，U-Boot 一侧的设备模型就完全可用了。

## 起点：树已经建好，设备都在等探测

绑定收了尾，树上每个使能的节点都有了 `struct udevice`，挂在各自的父设备与 uclass（同一类设备共用的类层）下面，驱动也对好了号。到这里咱们发现属性的内容还没有读进去，咱们也还没有把私有内存分出来，碰寄存器的动作更是一次都没发生，咱们看到的就停在名字对上号这一步，往下的活都还没动。根设备是唯一的例外，它的探测在 `dm_init` 里已经跑过（`drivers/core/root.c` 第 121 行），因为它的驱动定义里没有 `probe` 钩子（`drivers/core/root.c` 第 467 到 472 行），所以那次探测没有硬件动作，这个说法咱们到驱动 probe 与三道收尾那一小节里核。

配置的清单咱们也摆一摆，因为后面的每一步走不走，都要拿这里的开关来判。`CONFIG_CLK` 与 `CONFIG_PINCTRL` 在 `rock_defconfig` 里是显式选中的（第 49 行与第 55 行），所以时钟与引脚的旁路会真的跑，`PINCTRL_FULL` 又是默认开的（`drivers/pinctrl/Kconfig` 第 14 到 17 行），它依赖的 `PINCTRL` 与 `OF_CONTROL` 都开着，引脚的处理走 full 分支，按的是设备树（device tree）的完整接口。电源域、IOMMU（管理设备地址转换的系统级 MMU）与 DMA 约束的三个开关（`CONFIG_POWER_DOMAIN`、`CONFIG_IOMMU`、`CONFIG_DM_DMA`）都没有 default，defconfig 里找不到它们的名字，全树的 `select` 也没有一条落在 RK3188 的路径上，所以板子跑起来的时候这三步不存在，正文只在交代条件的时候带上它们。

## 四个触发口：自动探测、按需探测与控制台的补绑

笔者把能送设备进 `device_probe` 的入口数了一遍，数出来的结果是四个，咱们挨个看。根设备的探测在 `dm_init` 里已经发生，这是起点交代过的，剩下的口子按进函数的时机分两类，绑定后自动探的归 `dm_autoprobe`（`root.c` 第 324 到 333 行），被用到才探的归 `uclass_get_device_tail`（`drivers/core/uclass.c` 第 482 到 495 行），控制台串口另外有一条专门的路，`serial_check_stdout` 允许把没绑的设备当场补绑了再探（`drivers/serial/serial-uclass.c` 第 64 到 69 行）。自动探测的递归本体咱们贴出来，出处是 U-Boot 的提交 `40bafcab3bea`，在 `drivers/core/root.c` 的第 300 到 322 行，配置开着的是 `CONFIG_DM` 与 `CONFIG_OF_CONTROL`。

```c
static int dm_probe_devices(struct udevice *dev, bool pre_reloc_only)
{
	ofnode node = dev_ofnode(dev);
	struct udevice *child;
	int ret;

	if (pre_reloc_only &&
	    (!ofnode_valid(node) || !ofnode_pre_reloc(node)) &&
	    !(dev->driver->flags & DM_FLAG_PRE_RELOC))
		goto probe_children;

	if (dev_get_flags(dev) & DM_FLAG_PROBE_AFTER_BIND) {
		ret = device_probe(dev);
		if (ret)
			return ret;
	}

probe_children:
	list_for_each_entry(child, &dev->child_head, sibling_node)
		dm_probe_devices(child, pre_reloc_only);

	return 0;
}
```

咱们对着贴出的段念规则。`dm_probe_devices` 的递归从根开始，父设备总是轮在子设备的前面，探测的资格由 `DM_FLAG_PROBE_AFTER_BIND` 标志决定（第 311 行），绑定时被打上这个标志的设备在这里补探，其余的设备它一个都不动。预重定位的阶段还多一道 bootph 闸（第 306 到 309 行），没有 bootph 标记、驱动也没有 `DM_FLAG_PRE_RELOC` 标志的设备直接跳去探子设备，闸的细节第 19 篇展开过，咱们不再重复。探测失败的话函数当场返回负值（第 313 到 314 行），子设备也就不再往下走了，已经探过的兄弟设备不受影响。`dm_autoprobe` 的活只是调它一次，传进去的实参是 `!(gd->flags & GD_FLG_RELOC)`，预重定位的阶段传真，重定位以后传的是假，同一个函数管了两个阶段。

按需探测的入口咱们也贴出来，位置在 `drivers/core/uclass.c` 的第 482 到 495 行，配置开的是 `CONFIG_DM`。

```c
int uclass_get_device_tail(struct udevice *dev, int ret, struct udevice **devp)
{
	if (ret)
		return ret;

	assert(dev);
	ret = device_probe(dev);
	if (ret)
		return ret;

	*devp = dev;

	return 0;
}
```

设备找到了它就跟着探测，探测要是失败了，整个获取也就跟着失败了，调用方拿到的是负的错误码。`uclass_get_device` 家族的入口都收拢到这里，具体名字咱们点到两个，`uclass_get_device` 的入口收在第 504 行，按节点找设备的 `uclass_get_device_by_ofnode` 收在第 552 行，两个行号都是函数末尾返回的那一行。控制台的口子值得单说，`serial_check_stdout` 按 chosen 里的 `stdout-path` 找节点，板上写的字面是 `serial2:115200n8`，第 19 篇核对过了，节点还没绑的时候它在第 64 行当场补绑，绑好了马上在第 67 行补探，因为控制台等不起按需探测的时机，启动里的下一行日志就要用它。

## 进门的三步：预检查、事件通知与属性翻译

现在咱们进 `device_probe` 的本体，它住在 `drivers/core/device.c` 的第 485 到 621 行，贴出的这一段是进门的三步（第 485 到 505 行），配置开的是 `CONFIG_DM`，计数的口径咱们也摆在前面，免得读者对不上数：两道预检查合并算一步，每次通知、每段翻译与每层递归都让咱们单独算成一步。

头三步咱们数的是预检查、事件与属性翻译（第 490 到 503 行），第四步轮到的是父链递归（第 508 到 521 行）。

中间的第五步咱们认作激活标志（第 523 行），第六到第九步给了电源域、引脚状态、IOMMU 与 DMA 约束（第 525 到 564 行），第十与十一留给了两类 pre 钩子（第 566 到 574 行）。

剩下的时钟默认值（第 576 到 585 行）、驱动 probe（第 587 到 591 行）与最后三道收尾（第 593 到 606 行）在咱们这里凑齐了十二到十六步，失败的出口统一落在第 609 到 621 行的标签段。

```c
int device_probe(struct udevice *dev)
{
	const struct driver *drv;
	int ret;

	if (!dev)
		return -EINVAL;

	if (dev_get_flags(dev) & DM_FLAG_ACTIVATED)
		return 0;

	ret = device_notify(dev, EVT_DM_PRE_PROBE);
	if (ret)
		return ret;

	drv = dev->driver;
	assert(drv);

	ret = device_of_to_plat(dev);
	if (ret)
		goto fail;
```

两道预检查咱们挨个认，空指针的检查挡住传错的调用（第 490 到 491 行），激活标志的检查挡住重入（第 493 到 494 行），标志在位的设备再探一遍也是直接返回 0，所以探测是幂等的，同一个设备探了两遍，效果跟探一遍是一样的，这个性质咱们记下。过了检查，第 496 行的 `device_notify` 把 `EVT_DM_PRE_PROBE` 事件发了出去，这一步在 U-Boot proper（完整构建的 U-Boot 本体）阶段发的不是返回 0 的桩，凭据咱们放到收尾的小节里讲。接着第 503 行的 `device_of_to_plat` 把设备树属性翻译成平台数据，也就是驱动自己要用的配置值，翻译的细节值得单开一段，咱们在后面细看。

属性翻译的本体 `device_of_to_plat` 住在同一个文件的第 389 到 442 行。函数开头就带了一道幂等闸，`DM_FLAG_PLATDATA_VALID` 标志置了位就不再翻译，这个标志在 `include/dm/device.h` 的第 69 行，占的位是 12。绑定的阶段只记了节点归哪个驱动，属性的内容到这里才读，设备树改了一处，下一回的探测跟着生效，重新绑定是不必的。父设备的翻译它递归补齐（第 406 到 419 行），回来了还要再查一次标志，防重入的考虑与 `device_probe` 同款。翻译落在驱动的 `of_to_plat` 钩子上（第 425 到 432 行），前提是驱动定义了钩子，而且构建带了 `OF_PLATDATA` 或者设备带着有效的 ofnode（设备树节点在代码里的句柄），讲启动介质那一篇见过的 `rockchip_dwmmc_of_to_plat` 就是这类钩子的实例。翻译成功了就置标志收工，失败了走 `device_free` 回滚，属性翻译的失败出口与探测的标签段是两套，咱们到回滚的小节再对一遍。

三类私有内存的分配跟着翻译走，`device_alloc_priv` 的开头咱们贴出来，位置在 `drivers/core/device.c` 的第 347 到 371 行，配置开的是 `CONFIG_DM`。

```c
static int device_alloc_priv(struct udevice *dev)
{
	const struct driver *drv;
	void *ptr;
	int size;

	drv = dev->driver;
	assert(drv);

	/* Allocate private data if requested and not reentered */
	if (drv->priv_auto && !dev_get_priv(dev)) {
		ptr = alloc_priv(drv->priv_auto, drv->flags);
		if (!ptr)
			return -ENOMEM;
		dev_set_priv(dev, ptr);
	}

	/* Allocate private data if requested and not reentered */
	size = dev->uclass->uc_drv->per_device_auto;
	if (size && !dev_get_uclass_priv(dev)) {
		ptr = alloc_priv(size, dev->uclass->uc_drv->flags);
		if (!ptr)
			return -ENOMEM;
		dev_set_uclass_priv(dev, ptr);
	}
```

三类内存的规则咱们对着这段看，驱动私有数据按 `priv_auto` 给的大小分，uclass 私有的按 `per_device_auto` 分，父设备的数据按父驱动或者父 uclass 的 `per_child_auto` 分，贴出的段覆盖了头两类，第三类在函数的后半（第 373 到 386 行），写法相同咱们不重复贴了。每类都带一个已经分了就不重分的检查，所以重复探测到这里是安全的。底层的 `alloc_priv` 分两种路，标了 `DM_FLAG_ALLOC_PRIV_DMA` 的按 DMA 对齐分配，分完了立刻刷缓存，函数里那段长注释一步步讲了为什么，零字节留在缓存里会污染后来的 DMA 数据，普通的走 `calloc`。内存是跟着探测走的，失败了就释放，设备退回绑定态的时候身上是干净的。

## 中段的次序：父链、激活标志、引脚与 DMA 约束

父链的递归写在第 508 到 521 行，咱们念到的注释写着父设备都得探过，子设备几乎总要经父设备的寄存器或者总线碰硬件，所以整条父链都得活着。递归回来了还有一次标志复查（第 519 到 520 行），咱们看到的例子是注释举的 PCI 桥，父设备探测的过程中可能顺带把当前设备也探了，不查就会把已激活的设备再初始化一遍。父链过了，第 523 行的 `dev_or_flags(dev, DM_FLAG_ACTIVATED)` 把激活标志置上，咱们要注意这一步排在所有硬件动作以前，位置是刻意的，后面引脚处理顺带探出的设备靠它防重入，函数里第 539 到 546 行的长注释解释了这个场景。

标志以后的几步咱们按板子配置的实情取舍着讲。电源域的调用点在第 525 到 531 行，条件带了编译期的 `CONFIG_IS_ENABLED(POWER_DOMAIN)` 守卫，板子的配置没选中它，整段就不编译了，运行期就没有这一步了，真正开了的板型上，`dev_power_domain_on` 按设备树里 `power-domains` 属性的个数逐个上电，电源域（SoC 上可以独立上断电的区域）的概念咱们带一句就够。引脚的调用点在第 548 到 553 行，带父设备又不是引脚类设备的，探测到这里应用名为 `default` 的引脚状态，状态是设备树里 `pinctrl-0` 与 `pinctrl-names` 描述的一组配置，板子上 `CONFIG_PINCTRL=y` 是开着的，所以这一步真的会跑，返回值不是 `-ENOSYS` 的话才记调试日志，而且失败了也继续往下探，源码注释开头写明了 `continue regardless of the result`。IOMMU 的调用点（第 555 到 560 行）与电源域同款带编译守卫，板子的配置里也没开它，调用就不存在了，引脚与时钟的调用点倒是没带守卫，靠头文件里的桩空转，两种写法咱们记着区别。接着的第 562 到 585 行咱们贴出来，文件还是刚才读的那个 `drivers/core/device.c`，配置开着的是 `CONFIG_DM` 与 `CONFIG_CLK`。

```c
	ret = device_get_dma_constraints(dev);
	if (ret)
		goto fail;

	ret = uclass_pre_probe_device(dev);
	if (ret)
		goto fail;

	if (dev->parent && dev->parent->driver->child_pre_probe) {
		ret = dev->parent->driver->child_pre_probe(dev);
		if (ret)
			goto fail;
	}

	/* Only handle devices that have a valid ofnode */
	if (dev_has_ofnode(dev)) {
		/*
		 * Process 'assigned-{clocks/clock-parents/clock-rates}'
		 * properties
		 */
		ret = clk_set_defaults(dev, CLK_DEFAULTS_PRE);
		if (ret)
			goto fail;
	}
```

贴出的这段咱们接着数。`device_get_dma_constraints` 读父总线节点的 `dma-ranges`，它的第一行就查 `CONFIG_IS_ENABLED(DM_DMA)`，开关在板子上是关的，函数等于直接就返回 0 了。`uclass_pre_probe_device` 跑的钩子有两类，设备所属 uclass 的 `pre_probe`，父设备所属 uclass 的 `child_pre_probe`，它们的本体在 `drivers/core/uclass.c` 的第 763 到 785 行，咱们在驱动 probe 与三道收尾那一小节里细看。驱动级的 `child_pre_probe`（第 570 到 574 行）与 uclass 级的同名钩子是两条线，驱动级的看父驱动的字段，uclass 级的看父设备所属类的驱动字段。时钟默认值要过 ofnode 的门槛（第 577 行），设备得带着有效的 ofnode 才处理 `assigned-clocks` 三件套，也就是设备树里预定好的时钟接法与频率（`assigned-clocks`、`assigned-clock-parents`、`assigned-clock-rates`）。更要紧的门槛在 `clk_set_defaults` 的开头（`drivers/clk/clk-uclass.c` 第 396 到 398 行），不是 SPL（U-Boot 分两级的板子上，被启动 ROM 带起来的那一小份，它再去带完整的 U-Boot）构建而且还没重定位的时候它直接返回 0，注释明说是为了避免设两遍，也就是说预重定位阶段的探测不设时钟，`assigned-clocks` 真正的设置要等重定位以后，咱们引用它的时候都带着这个条件。

## 驱动 probe 与三道收尾

十六步里驱动自己的 `probe` 钩子排在第 587 到 591 行，寄存器层面的写就在这里发生，随后的第 587 到 608 行咱们贴出来，配置开的是 `CONFIG_DM`。

```c
	if (drv->probe) {
		ret = drv->probe(dev);
		if (ret)
			goto fail;
	}

	ret = uclass_post_probe_device(dev);
	if (ret)
		goto fail_uclass;

	if (dev->parent && device_get_uclass_id(dev) == UCLASS_PINCTRL) {
		ret = pinctrl_select_state(dev, "default");
		if (ret && ret != -ENOSYS)
			log_debug("Device '%s' failed to configure default pinctrl: %d (%s)\n",
				  dev->name, ret, errno_str(ret));
	}

	ret = device_notify(dev, EVT_DM_POST_PROBE);
	if (ret)
		goto fail_event;

	return 0;
```

钩子返回非零的话探测就 `goto fail`，失败以后怎么拆咱们放到回滚的小节里讲。RK3188 的例子咱们接着举，MMC 主机驱动 `rockchip_rk3288_dw_mshc` 的 `.probe` 字段指向 `rockchip_dwmmc_probe`（`drivers/mmc/rockchip_dw_mmc.c` 第 185 行），函数内部读了哪些寄存器笔者没核到，所以写到钩子存在为止。uclass 的 `post_probe`（第 593 行）在驱动 `probe` 之后跑，引脚设备自己的 `default` 状态在这里补（第 597 到 602 行），条件与中段的那次互补，这次只要引脚类的设备，最后的第 604 行发出 `EVT_DM_POST_PROBE` 事件，`return 0` 以前咱们数得出的收尾有三道，任何一道失败都会把探了一半的设备拆回去。

uclass 的四个钩子咱们摆在一起看。`uclass_pre_probe_device`（`drivers/core/uclass.c` 第 763 到 785 行）与 `uclass_post_probe_device`（第 787 到 809 行）合起来给了四个插手的位置，设备自己 uclass 的 `pre_probe` 与 `post_probe`，父设备 uclass 的 `child_pre_probe` 与 `child_post_probe`，pre 的次序是自己类在前、父类在后，post 的次序倒过来，钩子的字段在 `UCLASS_DRIVER` 定义里填。时钟类填的 `post_probe` 落在 `clk_uclass_post_probe` 上（`drivers/clk/clk-uclass.c` 第 850 到 861 行），它把 `assigned-clocks` 的补设挪到了提供者探完以后，PRE 阶段（就是贴出段里传的 `CLK_DEFAULTS_PRE`）碰上时钟提供者给自己设默认的时候是跳过的（第 345 到 350 行），注释里写的理由是提供时钟的时钟控制器设备此刻还没探完，两段合起来是重定位门槛之外的另一层安排。

根设备的驱动定义咱们在起点提过，它的定义里没有 `.probe` 字段，所以第 587 行的检查对它直接跳过，它整次探测剩下的只有属性翻译与两条事件通知。

两次事件通知的真假咱们也要交代，因为 `DM_EVENT` 在 U-Boot proper 阶段是开着的。链路咱们一环一环核过，`ARCH_ROCKCHIP` 选中的 `CPU_V7A` 让 `SYS_CPU` 默认成了 `"armv7"`，于是 EFI 加载器的依赖满足了、默认也打开了，`lib/efi_loader/Kconfig` 第 24 行的 `select DM_EVENT` 把事件系统带了进来，所以探测前后两处通知走进了真函数 `event_notify`（`common/event.c` 第 137 行起）。这一环是核实的。这一版配置的 EFI 加载器把事件系统带开，生成配置笔者没有构建核对，所以写成了推定，放进结尾的待验证里。监听的人咱们也找了，全树对 `EVT_DM_PRE_PROBE` 与 `EVT_DM_POST_PROBE` 两个事件的监听只有 EFI 块设备驱动的动态注册（`lib/efi_driver/efi_block_device.c` 第 205 到 215 行）与两处不适用 RK3188 的注册，静态表的命中是零，没人接的话就是空转，等 EFI 子系统起来了以后，探测后的通知才会喂给那个钩子，这半句是从调用时序推的，咱们同样把它放进待验证。

SPL 的骨架咱们也照实记。这一级里 `SPL_OF_REAL` 是关的，因为板子上开着 `CONFIG_SPL_OF_PLATDATA`（设备树在编译期展开成 C 结构的机制），而 `dts/Kconfig` 第 53 行把 `SPL_OF_REAL` 的选中条件挂在了非 `SPL_OF_PLATDATA` 上。于是 `dev_has_ofnode` 在 SPL 里恒是假的（`include/dm/device.h` 第 289 到 293 行），探测链里的引脚与时钟两条旁路整个空转，`SPL_DM_EVENT` 的选中也是查不到的，事件通知的桩直接返回 0，真正会跑的只剩 uclass 的钩子与驱动的 `probe`。骨架就剩这些了。宏展开的结果笔者没有构建产物核对，咱们把它也放进结尾的待验证清单。

## 失败回滚：两条出口，一个标签段

失败的走向咱们对着标签段读，第 609 到 621 行咱们贴出来，文件还是读了一路的 `drivers/core/device.c`，配置开着的是 `CONFIG_DM`，`device_remove` 有真身的时候还要配上 `CONFIG_DM_DEVICE_REMOVE`。

```c
fail_event:
fail_uclass:
	if (device_remove(dev, DM_REMOVE_NORMAL)) {
		dm_warn("%s: Device '%s' failed to remove on error path\n",
			__func__, dev->name);
	}
fail:
	dev_bic_flags(dev, DM_FLAG_ACTIVATED);

	device_free(dev);

	return ret;
}
```

从 `uclass_post_probe_device` 及其以后失败的要多走一步 `device_remove`，咱们看到它把已经跑过的驱动 `remove`、子设备的清理、电源域的关闭都做了一遍（板子的电源域没编进去，运行的时候到不了），本体在 `drivers/core/device-remove.c` 的第 198 到 284 行，remove 自己再失败的话得到的只是一条警告，回滚的其余部分接着走。从更早的地方失败的，直接就落在了 `fail` 标签，标签里的 `dev_bic_flags` 把激活标志抹掉，`device_free` 把探测期间分的三类内存放掉，还顺带清了 `DM_FLAG_PLATDATA_VALID`（`drivers/core/device-remove.c` 的第 132 到 157 行，`device_free` 的实现），设备回到的状态是已绑定加数据作废，原始的错误码 `ret` 原样交回调用方。贴出的段里 `fail_event` 与 `fail_uclass` 两个标签叠在一起，走的是同一条重回滚的路，挂着激活标志返回错误的写法在这里是不存在的。

## 走不通的四种情形

头一种是最常见的，驱动自己的 `probe` 返回了负值。咱们拿板子上的 MMC 举例子，`mmc` 命令取设备的时候，取的路径落在了 `uclass_get_device_tail`（`drivers/core/uclass.c` 第 488 行），它探的设备是 MMC 主机驱动 `rockchip_rk3288_dw_mshc`，`.probe` 字段指向的函数在 `drivers/mmc/rockchip_dw_mmc.c` 第 185 行。钩子返回负值的话同样 `goto fail`，咱们看到它直落第 615 行的 `fail` 标签，中间的 `fail_event` 与 `fail_uclass` 两个标签咱们都不会路过，`device_remove` 也没有跑的机会，走到的这一段只清掉激活标志、`device_free` 归还三类内存就收场，错误码原样地上抛。结果咱们摆出来，调用方拿到的是负值，命令层看到的只是获取失败，设备回到了绑定态，下一次再取的时候会重新探测。控制台这边倒是另一番情形，早探完的串口已经稳了，`device-remove.c` 第 265 行还把当前串口设备豁免了断电。

第二种的情形轻一些，父设备的探测失败，子设备跟着断在了半路。咱们看到的次序是子设备在第 509 行递归探父，父设备返回了负值，子设备自己也 `goto fail` 了，可是它的激活标志还没置过，`device_remove` 的激活检查直接返回 0，回滚就只剩 `device_free` 了，放掉属性翻译阶段分出的三类内存，抹掉了 `DM_FLAG_PLATDATA_VALID`。子设备退回了干净的绑定态，咱们记下它的去向，它要等父设备下次探成了之后再试，父设备自己则走全套的重回滚，因为它已经置了标志。属性翻译在父链递归以前就做完了（第 503 行排在第 509 行以前），链上每个设备按自己的进度拆，统一的回滚事务是没有的。

咱们再数第三种，它卡在了时钟上。U-Boot proper 已经重定位了，重定位的门槛放行了，设备带着有效的 ofnode，设备树里 `assigned-clocks` 指向的时钟获取或设置出了错，比如 `assigned-clock-rates` 引用了不存在的时钟，`clk_set_defaults` 在第 582 行返回了负值，接着第 584 行就 `goto fail` 了。此刻驱动 `probe` 是没轮到的，但是引脚已经配过了、激活标志已经置位了，所以走的是与头一种同款的重回滚，设备拆回了绑定态，错误原样地往上抛。同一份设备树在预重定位的阶段是安全的，因为门槛把时钟默认值整个拦在了外面。

第四种挂在了启动序列上。带 `DM_FLAG_PROBE_AFTER_BIND` 标志的设备自动探测失败了（`root.c` 第 311 到 315 行），或者更上游的绑定出了错，`dm_probe_devices` 当场返回了负值，`dm_autoprobe` 包了一层日志再上抛。预重定位的路径上 `initf_dm` 把失败接住了再返回，重定位的路径上 `initr_dm` 直接 `return dm_autoprobe()`，`include/initcall.h` 第 15 到 22 行的 `INITCALL` 宏打印 `initcall xxx() failed` 然后调 `hang()`，启动停在了初始化序列里，控制台上有失败的那一行。咱们认得出它与第 19 篇的绑定失败是同一条上抛链，探测只是多了一层 `dm_autoprobe` 的包装。

## 终点与交接

走到终点的时候，接到的东西咱们从起点数起，全部设备是已绑定未探测的状态，根设备是咱们知道的例外，它已经被探过一次了（`root.c` 第 121 行），带 `DM_FLAG_PROBE_AFTER_BIND` 标志的设备等 `dm_autoprobe`，其余的设备等第一次使用，设备树、驱动表与 uclass 表都是第 19 篇交代过的形态。

本篇改了什么，咱们也逐样摆出来，属性翻译把设备树的内容搬进了平台数据并置上了 `DM_FLAG_PLATDATA_VALID`（`device.c` 第 435 行），三类私有内存分到了位（第 347 到 386 行）。引脚的 `default` 状态也配了（第 548 到 553 行）。

时钟默认值在重定位以后设了（第 582 行），驱动 `probe` 跑完了（第 588 行），寄存器层面的初始化在这里发生，咱们数得出的具体动作到驱动为止，再往下做什么看每个驱动，板子的配置下电源域、IOMMU 与 DMA 约束三步在运行期不存在。

给下一段留下的状态咱们也数了，U-Boot 侧的设备模型完全可用，命令与启动流程按需探测剩余的设备，控制台串口已经在用了，它的位置记在 `gd->cur_serial_dev` 里，回滚的代码还把它的断电豁免了。失败的设备退回了干净的绑定态，树还在咱们建的树里，名字也留在了里面，等下一次调用的时候重新探。

清单里是笔者没能核到的地方，咱们可以自己顺着查：

- `DM_EVENT` 的最终选中是 Kconfig 关系核出来的（EFI 加载器默认打开并 `select DM_EVENT`），生成配置没有构建产物核对。
- SPL 阶段引脚与时钟旁路空转的判定，依据是 `SPL_OF_REAL` 关闭与 `dev_has_ofnode` 恒假的关系，展开后的编译产物没核对。
- 早期自动探测时动态监听表还是空的判定，是从 EFI 子系统的常规初始化时序推的，启动序列的全局顺序没逐项核。
- 静态监听表命中为零、`PINCTRL_FULL` 走 full 分支、`DEVRES`（U-Boot 的设备资源管理，探测失败时自动释放）的选中链，都是源码与 Kconfig 关系的判定，链接产物没核对。

探测做完了，U-Boot 一侧的设备就齐了，可是别的启动程序（bootloader）不见得都自己动手。下一篇咱们读的是[哪些设备由自己初始化，哪些可以沿用固件提供的读写服务](21-own-drivers-or-firmware-services.md)的那一篇里，GRUB 接手的时候固件已经把磁盘服务备好了，它要决定自己驱动磁盘还是调用固件的服务，与本篇绑定和探测分开、用到才初始化的分法正好构成对照。
