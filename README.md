# bootflint

一个自己写的、故事化教学的玩具 bootloader,目标是能在同一个启动菜单里拉起四类负载:
裸机与 RTOS 镜像、自研内核(以 Cinux 为例)、嵌入式 Linux、经标准接口(Multiboot2/EFI)的现成引导器。

名字里的 boot 是词根,flint 是火石——开机打出的第一颗火星。

## 现状

第一档(Cortex-M 串口 IAP)动工中。三件地基已就位:镜像格式 v1 定稿
([image-format.md](document/image-format.md))、主机侧工具 `bootflint` v0.1.0
(keygen/sign/dump,[tools/](tools/))、QEMU mps2-an385 测试床(CMake 构建,已点火)。
教程第一章成文([document/journey/01-reset-and-uart/](document/journey/01-reset-and-uart/)),
第二章(镜像格式)写作中。发展方向、四档里程碑、教学叙事设计见 [document/outline.md](document/outline.md),
调研底料(9 路生态扫描 + 逐路对抗核查,含出处)在 [document/research-digest.md](document/research-digest.md)。

## 第一档速览

v1 目标:STM32F103(Blue Pill)上的串口 IAP bootloader,链式启动 [ZerOS](https://github.com/Charliechen114514/ZerOS) 的长期个人 fork(上游不动)。
之后依次是 x86 BIOS 线(接管 Cinux)、64 位 DTB 世界(RISC-V 打头)、工业收口。
