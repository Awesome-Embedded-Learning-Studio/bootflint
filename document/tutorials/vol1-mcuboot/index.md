---
title: "MCUboot 源码册"
description: "MCUboot 源码册的入口。九编 59 篇，从文档地图读到测试与对照，各篇的行号都对着提交 e78d55046bc3。"
---

# MCUboot 源码册

本册读的是 MCUboot，它是一个开源的启动程序库，管固件镜像的校验、选择和换版。全册九编 59 篇，各篇写的行号都对着提交 `e78d55046bc3`。咱们从文档地图和仓库地形起步，读到镜像格式、flash 分区与槽位、启动决策和校验，再往后的三编是交换与恢复、其他升级模式、串口恢复与移植，最后一编看测试和对照。

手边要备的东西[第一篇](01-reading-basics/01-01.md)里交代过：一份克隆好的 MCUboot 工作副本，加一个能跑 `grep` 和 `sed` 的终端。工作副本是浅克隆的，只拉了最近的历史。咱们按编顺着读是一条线，从下表挑某一编单独看也行。

<!-- gen:index:start -->
## 编一 读法基础（`01-reading-basics/`）

| 篇 | 标题 |
|----|------|
| 01 | [文档地图：三层结构和一个过期声明](01-reading-basics/01-01.md) |
| 02 | [仓库地形：从 boot_go 到端口跳转](01-reading-basics/01-02.md) |
| 03 | [构建配置矩阵：六种升级模式怎么互斥](01-reading-basics/01-03.md) |
| 04 | [能力位：运行期怎么问它会什么](01-reading-basics/01-04.md) |
| 05 | [imgtool 第一眼：镜像那一侧的格式约定](01-reading-basics/01-05.md) |
| 06 | [sim 怎么跑：掉电试验场](01-reading-basics/01-06.md) |

## 编二 镜像格式（`02-image-format/`）

| 篇 | 标题 |
|----|------|
| 07 | [header 那 32 字节](02-image-format/02-01.md) |
| 08 | [版本与依赖](02-image-format/02-02.md) |
| 09 | [TLV 容器与迭代器](02-image-format/02-03.md) |
| 10 | [TLV 类型表：哪些是验证输入，哪些是升级控制](02-image-format/02-04.md) |
| 11 | [protected TLV 与哈希边界](02-image-format/02-05.md) |
| 12 | [trailer 的字段顺序与生长方向](02-image-format/02-06.md) |
| 13 | [magic 与写入顺序](02-image-format/02-07.md) |

## 编三 flash 分区与槽位（`03-flash-map-and-slots/`）

| 篇 | 标题 |
|----|------|
| 14 | [flash_area：不是一个块设备](03-flash-map-and-slots/03-01.md) |
| 15 | [四个固定 ID 与多镜像编号](03-flash-map-and-slots/03-02.md) |
| 16 | [port 侧三个映射函数](03-flash-map-and-slots/03-03.md) |
| 17 | [扇区表与逻辑扇区](03-flash-map-and-slots/03-04.md) |
| 18 | [槽兼容性检查](03-flash-map-and-slots/03-05.md) |
| 19 | [应用最大尺寸由谁定](03-flash-map-and-slots/03-06.md) |

## 编四 启动决策（`04-boot-decision/`）

| 篇 | 标题 |
|----|------|
| 20 | [swap type 的六种取值](04-boot-decision/04-01.md) |
| 21 | [判定表：有序表和匹配顺序](04-boot-decision/04-02.md) |
| 22 | [续跑判定：状态区在哪个槽](04-boot-decision/04-03.md) |
| 23 | [决策总装：boot_prepare_image_for_update](04-boot-decision/04-04.md) |
| 24 | [互相复核：boot_review_image_swap_types](04-boot-decision/04-05.md) |
| 25 | [安全计数器与降级](04-boot-decision/04-06.md) |
| 26 | [多镜像与依赖](04-boot-decision/04-07.md) |

## 编五 镜像校验（`05-validation/`）

| 篇 | 标题 |
|----|------|
| 27 | [哈希的边界](05-validation/05-01.md) |
| 28 | [摘要与签名](05-validation/05-02.md) |
| 29 | [keyhash 与公钥匹配](05-validation/05-03.md) |
| 30 | [TLV 允许清单](05-validation/05-04.md) |
| 31 | [crypto 后端的分层](05-validation/05-05.md) |
| 32 | [安全计数器 TLV](05-validation/05-06.md) |
| 33 | [度量启动与共享区](05-validation/05-07.md) |

## 编六 交换与恢复（`06-swap-and-recovery/`）

| 篇 | 标题 |
|----|------|
| 34 | [scratch 交换的三次状态写](06-swap-and-recovery/06-01.md) |
| 35 | [状态区本身占多大](06-swap-and-recovery/06-02.md) |
| 36 | [扇区级续跑](06-swap-and-recovery/06-03.md) |
| 37 | [move 交换：先整体上移一格](06-swap-and-recovery/06-04.md) |
| 38 | [offset 交换：窗口放在低位](06-swap-and-recovery/06-05.md) |
| 39 | [复位恢复：状态区在哪](06-swap-and-recovery/06-06.md) |
| 40 | [写失败与掉电的分界](06-swap-and-recovery/06-07.md) |

## 编七 其他升级模式（`07-other-upgrade-modes/`）

| 篇 | 标题 |
|----|------|
| 41 | [overwrite：只往前盖](07-other-upgrade-modes/07-01.md) |
| 42 | [direct-xip：谁新就跳谁](07-other-upgrade-modes/07-02.md) |
| 43 | [direct-xip 的回滚](07-other-upgrade-modes/07-03.md) |
| 44 | [ram-load：搬到内存里再跑](07-other-upgrade-modes/07-04.md) |
| 45 | [single slot 与 firmware loader](07-other-upgrade-modes/07-05.md) |
| 46 | [模式选择的代价](07-other-upgrade-modes/07-06.md) |

## 编八 串口恢复与移植（`08-serial-recovery-and-porting/`）

| 篇 | 标题 |
|----|------|
| 47 | [SMP 服务端支持哪几条命令](08-serial-recovery-and-porting/08-01.md) |
| 48 | [两种传输编码](08-serial-recovery-and-porting/08-02.md) |
| 49 | [上传落点与渐进擦除](08-serial-recovery-and-porting/08-03.md) |
| 50 | [进入救援模式的时机](08-serial-recovery-and-porting/08-04.md) |
| 51 | [移植层：port 要实现什么](08-serial-recovery-and-porting/08-05.md) |
| 52 | [看门狗与时钟](08-serial-recovery-and-porting/08-06.md) |
| 53 | [一个完整 port 的 main](08-serial-recovery-and-porting/08-07.md) |

## 编九 测试与对照（`09-testing-and-comparison/`）

| 篇 | 标题 |
|----|------|
| 54 | [掉电怎么被模拟](09-testing-and-comparison/09-01.md) |
| 55 | [一次性上电要跑哪些现场](09-testing-and-comparison/09-02.md) |
| 56 | [单元测试与矩阵执行器](09-testing-and-comparison/09-03.md) |
| 57 | [故障注入加固](09-testing-and-comparison/09-04.md) |
| 58 | [Zephyr 手工测试计划](09-testing-and-comparison/09-05.md) |
| 59 | [对照怎么落到代码上](09-testing-and-comparison/09-06.md) |
<!-- gen:index:end -->
