# bootflint · 启动任何 OS 的玩具 bootloader · 发展大纲(草稿)

> 状态:建议,未立项,未圈选(2026-10-16)。本文由 9 路生态扫描加逐路对抗核查的调研底料综合而成,底料全文在 `bootflint-outline.research-digest.md`(同目录,含每条事实的出处),对话结束后 /tmp 会丢,需要留档就把 digest 一并收进仓库。厂商引导链一路的核查因材料超长未完成,该路事实只有单遍来源,引用处已标。
> 与规划总文档的关系:本文展开 `aels-planning.md` 第 8 节的 bootflint 条目,并解掉 8.4 里"与 A6 的关系"一项(A6 的五个节点全部并入第一档)。

---

## 1. 愿景与定位

**一句话愿景**:一个自己写的、故事化教学的玩具 bootloader,最终能在同一个启动菜单里拉起四类负载:裸机与 RTOS 镜像、自研内核(以 Cinux 为例)、嵌入式 Linux、经标准接口(Multiboot2/EFI)的现成引导器。

**"任何 OS"的诚实定义**(调研给出的边界):U-Boot 的 bootm 命令在 README 里预留了十七种 OS 名字,实际支持六种,因为预留一个名字容易,把入口约定做出来难。bootflint 说的"任何"就是上面四类,Windows、BSD、Haiku、Xen 不承诺,其中 FreeBSD loader、GRUB 可以作为 chainload 负载在 UEFI 章一句话带过,Haiku 和 Xen 静默排除,Xen 只在"bootloader 与 hypervisor 的关系"小节讲清它也是被引导的负载。

**定位宣言**:bootflint 不从加电第一条指令开始。BootROM、厂商 DDR 训练 blob、TF-A 的 BL31 都是动不了的地盘,bootflint 接手的位置是"厂商固件交棒之后的那一级",在 Cortex-M 上这个位置几乎等于复位向量本身,在应用处理器上等于 U-Boot proper 所占的 BL33 槽位。教材每章开头放一张引导链路图,标注"你在哪一格"。

**命名**:2026-10-16 已拍板定名 **bootflint**(boot 的词根加 flint 火石,开机打出的第一颗火星;弃用原 working name aboot,因为它与高通安卓生态的 bootloader 撞名)。aels-planning.md 第 8 节里的 aboot 条目指的就是本项目。

---

## 2. 世界地图:三条硬件世界线

| 线                  | bootloader 之前是什么                                                                                  | bootflint 的位置                             | 能替换什么                              | 动不了什么                                                  |
| ------------------- | ------------------------------------------------------------------------------------------------------ | -------------------------------------------- | --------------------------------------- | ----------------------------------------------------------- |
| Cortex-M(Blue Pill) | ST 出厂把一个 system bootloader 烧在系统存储器(AN2606),BOOT0/BOOT1 引脚选三块内存之一别名到 0x00000000 | 主 Flash 里的普通固件,和出厂 bootloader 平级 | 全部用户 Flash,可以真正从复位向量级做起 | BootROM/出厂 system bootloader 本身                         |
| 应用处理器(i.MX/RK) | BootROM → SPL → TF-A BL31 → U-Boot proper;RK 的 DDR 训练 blob 闭源且官方明确不打算开源                 | BL33 槽位,替换 U-Boot proper                 | U-Boot 槽位、BL31 可换上游 TF-A 开源版  | BootROM、DDR blob、开了 i.MX HAB 之后未签名的镜像根本起不来 |
| x86(QEMU/Cinux)     | 复位向量 0xFFFFFFF0 跑厂商固件,QEMU 默认 SeaBIOS,UEFI 路要另配 OVMF                                    | BIOS 路在引导扇区,UEFI 路是一个 EFI 应用     | 引导扇区或 EFI 应用                     | 固件层(SeaBIOS/OVMF)本身                                    |

*(此表来自 rom-chain 一路,该路未做对抗核查,来源为 ST AN2606、RM0008、TF-A 官方文档、Collabora RK3588 博客。)*

---

## 3. 发展大纲:四档

排序原则:兴趣驱动,第一档只有它能碰真正的开发板,也是组织既有资产(Blue Pill、ZerOS、micro-forge)最密的地方;x86 第二,因为 Cinux 现成;64 位第三;工业收口第四。每档内部按依赖排章。

### 第一档 · Cortex-M 的 IAP bootloader(串口升级器)

启动目标:裸机镜像、ZerOS。(Cortex-M 上没有"OS 启动协议",只有 Flash 分区、向量表、reset_handler 跳转。)

目标板:Blue Pill(F103C8T6,64K Flash / 20K RAM)是主线;QEMU mps2-an385(内存型代码区,写内存即生效)和 micro-forge 的 STM32F103 模型是测试床,"写到一半掉电"的剧情在模拟器里反复演。

里程碑,按依赖排:

1. 镜像格式:自定义 header 加 TLV,magic、版本、SHA256 必选,签名只选 ECDSA P-256 或 Ed25519 一种;主机侧配一个 Python 签名工具。接口设计直接参考 MCUboot 的 imgtool 参数表(-H 头大小、-v 版本、-S 槽大小、--pad)。
2. Flash 地图:bootloader 区、双槽、槽尾 trailer 只放 copy_done 与 image_ok 两个标志。约束:双槽必须连续(Zephyr 侧文档明写 slots must be contiguous)。
3. 升级状态机第一步只做 overwrite-only:校验、从 secondary 拷到 primary、跳转,零状态机,MCUboot 六种策略里它最简。swap(槽交换)整章标进阶选学,只讲"每扇区写状态记录、断电后可续"的思想;不教 swap-using-scratch(官方不再推荐)和 swap-using-move(官方已弃用)。
4. confirm/revert 打卡语义:新镜像按 test 启动,应用自检通过写 image_ok,不写则下次启动回退。配一个故意写坏的镜像当教具。
5. 串口上传:参考 MCUboot console 编码(2 字节长度前缀 + CRC16 + base64)做简版帧;顺带把"裸二进制模式省 base64 但检测不到截断、只能靠输入超时丢半包"当权衡案例讲。
6. 链式启动 ZerOS。2026-10-16 拍板:上游 ZerOS 仓库不动,所有改造发生在 ZerOS 的长期个人 fork 上(fork 承载:链接脚本加可配置 FLASH 偏移、设 SCB->VTOR,注意打开 CMSIS 的 USER_VECT_TAB_ADDRESS 宏之外还得有人调 SystemInit 或在启动早期自己写 VTOR,基座只留了注释掉的钩子且 SystemInit 无调用方、跳转前关中断用 MSP)。ZerOS 启动代码零绝对地址依赖、向量表天然在镜像第 0 字节,fork 侧成本很低。
7. 崩溃遗言交接(同样落在 fork 上):ZerOS 的 fault_sink 现在只走 UART 打印加 WFI,约定一个 RAM 固定地址落 FaultReport,bootloader 复位后先读该区,比解析串口流可靠。
8. 对照章:MCUboot 概念对照(镜像格式、打卡语义对齐,不承诺协议兼容),ST 出厂 system bootloader 与 OpenBootloader 一句话带过。

**前置债务**:"启动 RTOS"里 FreeRTOS 那一半目前无实物,Tutorial_FreeRTOS 是纯 PC 模拟教程,全目录零 arm-none-eabi。要链 FreeRTOS 得先给教程线立一个 Blue Pill 板级包,这是独立的一项工作,不应写进 bootflint 的默认承诺。

### 第二档 · x86 BIOS 线(Cinux 在这)

启动目标:Cinux(走它自己的约定,不是 Multiboot2)、Multiboot2 合规内核(标准协议对照)、FreeDOS(彩蛋,链一个 FAT 分区里的 16 位内核只要几十行,教学效果好)。

模拟器:QEMU + SeaBIOS,完全复用 Cinux 现有的 KVM/gdbstub 调试链。

里程碑:

1. 512 字节引导扇区(0x7C00、0xAA55)到两阶段加载,osdev wiki 的 Babystep 系列是教科书路线。
2. 接管 Cinux:两条路线并写明取舍。省事路线是把 Cinux 自家的 mbr/stage2 原样放进镜像,bootflint 只做镜像拼装器和菜单,百行量级;接管路线是 bootflint 自己替代 stage2,读 LBA 32、解析 ImageHeader(magic 0x00114514,注意 load_paddr+mem_size 不得超 1GB 的 kHandoffDoorTop 硬限制)、ferry 式搬运到 0x200000、填 E820 和 framebuffer 进 BootInfo、建 2MB 大页恒等加高半映射、切长模式、rdi 传 BootInfo 跳 KernelEntry,千行上下、周级,教学价值更高。
3. Multiboot2 合规(头 0xE85250D6 放前 32KiB,交接 EAX=0x36D76289、EBX 是 boot information 指针),章末用"手工实现 vs GRUB 启动同一内核"做对照。措辞注意:Multiboot2 是 hobby 圈事实标准,Linux/BSD 工业界各走各的协议,不写"工业标准兼容"。
4. 彩蛋:链 FreeDOS。

教学素材直接复用 Cinux `document/journey/01-mbr` 到 `07-takeover`,两个项目在 mbr/e820/长模式这些桥段共用材料,省一轮重复写作。

### 第三档 · 64 位 DTB 世界(RISC-V 打头,ARM64 次之)

启动目标:Linux 内核(最小子集)、xv6 类 S 模式负载。目标模拟器:QEMU virt(riscv64 起步,自带 OpenSBI fw_dynamic,xv6 是完整参照教材,gdb 逐层断点现成)。

里程碑:

1. `-bios none` 的 M 模式裸机:UART 加 hart 启动。要点破仿真捷径:QEMU virt 没有真实 Boot ROM,复位向量只有 6 条指令。
2. S 模式负载:对接默认 OpenSBI,a0=hartid、a1=DTB,解析 QEMU 生成的设备树(可 dumpdtb 导出核对)。
3. DTB/FDT 构造器,单独立章。它是所有非 x86 架构交接的公共心脏,复用度最高。先讲动机再讲机制:内核上电时不认识硬件,需要 bootloader 递一份说明书,由此自然引出设备树,再讲 ARM32 从 machine ID 演进到 DT-only 填 ~0 的历史。
4. 最小启动 Linux:装好 RAM、关 MMU、2MB 对齐放镜像(校验偏移 0x38 的 ARM\x64 或 0x30 的 RISCV 魔数,magic 字段自 v0.2 起废弃、判定改用 version 字段,bootloader 校验时要知道 magic2)、传 DTB、跳转,几百行。
5. 选学:bootflint 自己长一个最小 SBI,至少实现 HSM 的 hart_start(SBI v2.0 起 HSM 是强制扩展)。这是 RISC-V 线独有的教学增量。
6. ARM64 收尾:一张寄存器差异表(x0=DTB,其余清零)加 initrd 放置约束(1GB 对齐、最大 32GB 窗口、须覆盖内核)。

### 第四档 · 工业收口:一个 bootflint,四类负载

同一菜单下启动 ZerOS、Cinux、FreeDOS、Linux,外加 chainload U-Boot、GRUB、FreeBSD loader。

里程碑:

1. UEFI 路线:gnu-efi 起步(比 EDK2 轻),走标准 PE/COFF 路线,不碰已废弃的 EFI handover 协议(内核 6.2 起 CONFIG_EFI_HANDOVER_PROTOCOL 可整体关掉,这正是走标准路线的论据)。环境准备必须写 OVMF 的获取,QEMU 默认不带。
2. 启动发现:bootstd 式扫描器(bootdev/bootmeth/bootflow 三概念),逐介质找启动配置,不重走 distro_bootcmd 的 500 行宏老路。
3. Linux 细节收口:x86 的 boot_params 零页必填字段(type_of_loader、cmd_line_ptr、vid_mode=0xFFFF)、initrd 窗口约束。
4. 生态对照两章:MCUboot(芯片级镜像完整性与防变砖)与 RAUC/Mender(嵌入式 Linux 的分区编排与车队管理)是两层,分开承诺。

---

## 4. 参照系与空位

- **玩具内核专用 bootloader**(Limine、BOOTBOOT、rust-osdev bootloader crate)全是"替你把内核加载好"的工程件,没有一个把自己写成教程。bootflint 不在功能上跟它们比,占它们空着的位置:教你写,而不是替你加载。
- **故事化跟跑范式**已被 phil-opp 博客系列和 cfenollosa os-tutorial 验证(编号小章、每章可跑、仓库按章组织),但两者 bootloader 段都只有几章就退场,cfenollosa 项目已声明弃维护。bootflint 的机会是把 bootloader 当主角写满整个系列。
- **中文空位**:从零写 MBR/Loader 已被《操作系统真象还原》《一个 64 位操作系统的设计与实现》(付费书)和田宇的 UEFI 电子书占住;U-Boot 教程全是配置搬运式(野火、百问网 33 集),讲"怎么配"不讲"为什么";STM32 侧全是应用视角 IAP。真空位是:(a)跨架构一条线的中文故事化跟跑(从 STM32 IAP 到 U-Boot 概念到 x86 启动,讲清 bootloader 到底是什么),没有任何项目串起过这条线;(b)给配置搬运式教程补"为什么"。另有 cfenollosa 的民间中文翻译生态(ruiers/os-tutorial-cn),评估空位时要算进去。
- **无板可玩**:U-Boot sandbox 证明 bootloader 不碰硬件能跑且上游一等公民(QEMU 官方支持跑 U-Boot),但无人把它做成教学产品。配合组织已有的 micro-forge(可长出 FLASH 擦写加掉电模型,掉电剧情只有模拟器能反复演),这是三个差异点里唯一查无先例的一个。

---

## 5. 教学叙事设计

- 章节结构用"手工实现,再换标准协议对照":自己写的两阶段加载器跑通后,再用 GRUB 引导同一个内核,保留动手乐趣也见到工业做法。
- 最大叙事断点在第一档到第二档:Cortex-M 的直觉是"镜像躺在 Flash 里就地执行",x86 一上来全是相反的东西(搬进 RAM、实模式段寄存器、512 字节、A20/GDT)。铺垫:先用 Cinux ferry 的例子立"加载式执行 vs 就地执行"一个概念,再借 journey/01-05 的材料让读者只学 x86 多出来的部分。
- 第二断点在二到三档:交接约定从几个寄存器膨胀成特权级加设备树加固件层。铺垫:先讲"内核不认识硬件,需要一份说明书"的动机引出 DTB;特权级从 OpenSBI 当"预装好的 M 模式管家"起步,先在 S 模式跑通,再选学自己做最小 SBI。

## 6. 不承诺清单

1. "任何 OS"限定为四类负载,Windows/BSD 只进 UEFI 章的一句话。
2. Cortex-M 永远不承诺 Linux(M3 无 MMU、20K RAM,物理不可能),Linux 从第三档的 64 位模拟板开始。
3. 不承诺 MCUboot 全量语义:只承诺打卡回滚加 overwrite-only,槽交换是选学,不承诺协议兼容、不承诺密码学后端矩阵、不承诺镜像加密与回滚保护计数器。
4. "启动任何 RTOS"在 FreeRTOS 板级包存在之前不写。
5. 应用处理器线上明确"我们不动 BootROM、DDR blob、BL31"。

## 7. 与组织仓库的咬合

| 仓库              | bootflint 从它拿什么                                  | bootflint 给它什么                                 |
| ----------------- | ----------------------------------------------------- | -------------------------------------------------- |
| ST-Forge          | Blue Pill 工程骨架、烧录流程、样板环境                | 课程路线图 P0-P7 里长出 bootloader 实验章,顺带复活 |
| micro-forge       | FLASH 擦写加掉电状态机模型(无板试验场,掉电剧情反复演) | 第一个重量级消费者                                 |
| ZerOS             | 第一档的 RTOS 客户,链接脚本偏移加 VTOR 两个小改造     | 崩溃遗言交接接口、OTA 叙事                         |
| Cinux             | 第二档主角,journey/01-07 现成教学素材                 | 镜像拼装器、标准协议对照对象                       |
| Tutorial_FreeRTOS | (前置)需要一个 Blue Pill 板级包才可被链式启动         | 真板化的下一步理由                                 |
| 文档站            | roadmap 入口                                          | 新作品页                                           |

## 8. 待拍板

1. ~~命名~~ 已拍板(2026-10-16):定名 **bootflint**(用户提的 boot+flint 组合,搜索无同名项目)。当时的发散清单(留档):
   - **bootlace**(助手首选):boot 这个词本身就来自"拽着自己的靴带把自己拉起来"的自举典故,bootloader 教程第一章正好要讲"启动为什么叫 boot",名字自带开场白;和组织小写单词系命名(visor、qview、bareline)同风格;五档通用;搜索干净。
   - **baton**(接力棒):bootloader 每次开机做的就是把控制权这根棒子交给下一棒,与第一档教学主轴一字不差;短、好念。
   - **flint**(火石):开机打出的第一颗火星,玩具感和酷感最足;风险:曾有 ChromeOS 分支叫 Flint OS,搜索偶有混淆。
   - **anyboot**:愿景直书"任何 boot";缺点是像通用词、品牌感弱,启用前需查重。
   - **downbeat**(第一拍):乐队开演的第一个重拍,所有声部由它对齐,教学隐喻可贯穿四档;缺点是和 boot 零词根关联,不看介绍猜不到是干嘛的。
2. ~~第一档是否绑定 ZerOS 改造~~ 已拍板(2026-10-16):上游 ZerOS 不动,改造全部落在长期个人 fork 上。
3. FreeRTOS 板级包立不立项(不立项就把"启动 RTOS"的范围收窄为 ZerOS fork)。
4. ~~v1 目标板~~ 已拍板(2026-10-16):STM32F103(Blue Pill),ST-Forge 联动随之成立。
5. 四档的档位划分本身认不认,x86 是否独立成档(批评员建议独立,理由是心智模型切换)。

## 9. 底料说明

九路扫描:mcuboot、uboot、x86-boot、linux-protocols、riscv、teaching-landscape、cinux-local(本地读 Cinux 源码)、zeros-local(本地读 ZerOS 与 Tutorial_FreeRTOS 源码)、rom-chain。前八路经过对抗核查(verified/corrections/rejected 全记录在 digest),rom-chain 一路核查超长未完成,引用时已标注。调研共 19 个 agent、83.5 万 token、318 次工具调用。
