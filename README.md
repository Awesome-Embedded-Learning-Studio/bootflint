# bootflint

一个自己写的、故事化教学的玩具 bootloader,目标是能在同一个启动菜单里拉起四类负载:
裸机与 RTOS 镜像、自研内核(以 Cinux 为例)、嵌入式 Linux、经标准接口(Multiboot2/EFI)的现成引导器。

名字里的 boot 是词根,flint 是火石——开机打出的第一颗火星。

## 现状

立项筹备中,还没有代码。发展方向、四档里程碑、教学叙事设计见 [document/outline.md](document/outline.md),
调研底料(9 路生态扫描 + 逐路对抗核查,含出处)在 [document/research-digest.md](document/research-digest.md)。

## 第一档速览

v1 目标:STM32F103(Blue Pill)上的串口 IAP bootloader,链式启动 [ZerOS](https://github.com/Charliechen114514/ZerOS) 的长期个人 fork(上游不动)。
之后依次是 x86 BIOS 线(接管 Cinux)、64 位 DTB 世界(RISC-V 打头)、工业收口。
