---
title: bootflint 旅程
description: "从复位向量到四类负载:亲手写一个 bootloader 的跟跑教程,照真实的开发顺序走。"
---

# bootflint 旅程

欢迎来到 bootflint 的跟跑教程。这里教您亲手写一个 bootloader,从 Cortex-M 的串口升级器起步,一路走到同一个启动菜单里拉起四类负载。每一章都遵守同一条约定:跟着做完,您手上就多出一个能运行、能观察的东西。

## 您在哪一格

每章开头都会出现这张引导链路图,标出本章站的位置:

```text
复位硬件 → bootflint(咱们写的)→ 应用镜像
```

## 路线

- [第一章 · 复位之后,您手里有什么](01-reset-and-uart/01-why.md) —— 内存地图、复位硬件、启动代码、UART,收工时 QEMU 里打出第一行字。
- 第二章 · 镜像格式(写作中)—— 给固件造一个信封:magic、版本、SHA256、Ed25519 签名,再亲手把一个镜像打包出来反开看。

再往后,按依赖排:Flash 双槽与槽尾标志、overwrite-only 升级、confirm/revert 打卡、串口上传、链式启动 ZerOS、崩溃遗言交接、MCUboot 对照。
