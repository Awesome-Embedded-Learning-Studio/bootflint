# bootflint 镜像格式 v0(草案,待评审)

> 状态:草案,未经用户评审(2026-10-17)。评审通过后本文件改名为 image-format.md,
> 成为固件侧 C 结构体与工具侧 Python 代码共同的对齐源,届时任何改动走版本号,不悄悄改。

## 0. 动机

bootloader 上电面对一个 Flash 槽,槽里是一串字节:可能是完整固件,可能是串口传一半
掉电留下的残缺,可能是擦完没写的 0xFF,也可能是被塞进来的任意数据。裸二进制没有
自我描述能力,对这四种情况无法区分。镜像格式让字节学会自报家门:

- magic 回答"是不是自家人"。
- SHA256 回答"完不完整"(发现传输丢包、Flash 坏块、写一半掉电)。
- 版本号回答"是新版还是旧版"(升级与回退判断的依据)。
- 签名回答"能不能信任"(挡住"换镜像同时重算哈希"的替换)。

格式必须先成文再实现,因为打包工具(主机上的 Python)和 bootloader(板上的 C)是
两个独立程序,隔着一次烧录达成一致,唯一可靠的办法是双方照同一份布局文档各写各的。
header 偏移是二进制的,一旦有镜像按本格式烧出,再改布局等于旧镜像全部作废,所以
字段表一次定全,扩展用 TLV 兜底,加新字段不改老格式。

## 1. 总布局

```
偏移 0        header(32 字节,固定)
偏移 32       payload(应用二进制,payload_size 字节)
偏移 32+N     TLV 区(2 字节总长 + 若干段:SHA256、Ed25519 签名)
```

三段式与 MCUboot 同构(概念对齐,字节级不兼容,见第 5 节)。

## 2. Header 字段表

多字节整数一律小端(本项目两个目标 mps2-an385 与 STM32F103 都是小端)。

| 偏移 | 宽度 | 字段        | 含义                                                                 |
|------|------|-------------|----------------------------------------------------------------------|
| 0x00 | 4    | magic       | ASCII "BFLT",即字节 42 46 4C 54。按原始字节比较,不做整数解释,规避字节序问题 |
| 0x04 | 1    | format_ver  | 格式本身的版本,当前为 1。布局变了这个才变,镜像内容更新不改它            |
| 0x05 | 1    | flags       | 位标志。bit0 = 测试镜像(仅供 confirm/revert 剧情使用)。当前工具固定写 0 |
| 0x06 | 2    | header_size | header 大小,当前 32。payload 从 header_size 处开始,给将来 header 加长留路 |
| 0x08 | 4    | ver_major   | 镜像语义化版本主号                                                     |
| 0x0C | 2    | ver_minor   | 镜像语义化版本次号                                                     |
| 0x0E | 2    | ver_patch   | 镜像语义化版本补丁号                                                   |
| 0x10 | 4    | payload_size| 镜像体字节数,不含 header 与 TLV 区                                    |
| 0x14 | 12   | 保留        | 必须填 0x00(见下)                                                    |

保留字段为什么是 0x00 而不是 0xFF:保留字节参与 SHA256(见第 3 节),值必须确定;
0x00 是 Flash 编程可以直接写出的值(0xFF 等于不写),工具侧还能断言保留区为 0 来
提前发现格式实现错误。

为什么没有入口地址和加载地址字段:Cortex-M 上镜像就地执行(XIP),加载地址就是槽
地址;跳转约定由 ARM 惯例承载,镜像第 0 字节起是向量表,第 0 字是 MSP 初值、第 1 字
是 reset handler,不进 header。entry 只在 RAM 加载式镜像里才需要,那是第三档的事,
届时用 TLV 扩展表达,不动本表。

## 3. TLV 区与两道校验

TLV(tag-length-value)是"类型加长度加内容"的排队扩展段。TLV 区开头 2 字节小端
存放 TLV 区总字节数(不含这 2 字节自身),其后各段紧排、不加对齐填充:

```
[tag: 1 字节][len: 2 字节小端][value: len 字节]
```

tag 分配(1 字节够用,教学版从简):

| tag  | value 长度 | 含义            |
|------|-----------|-----------------|
| 0x01 | 32        | SHA256 摘要     |
| 0x02 | 64        | Ed25519 签名    |
| 0x03-| —         | 保留,未定义 tag 必须跳过 |

两道校验的分工与覆盖范围,这是本格式的关键决定:

- SHA256 的输入 = header 全部 32 字节 + payload。
- Ed25519 签名的输入 = header + payload + TLV 区开头 2 字节 + SHA256 段全文,
  即镜像开头到 SHA256 段结束的连续字节。

分工:哈希挡"传输与存储损坏"(串口丢字节、Flash 坏块、掉电残缺),验它最快,
bootloader 第一道先验它、不过直接拒;签名挡"恶意替换",攻击者可以换镜像并重算
哈希,但拿不到私钥就造不出合法签名。先验哈希再验签名,顺序不能反,坏镜像在
最便宜的那道就被拦下。

bootloader 侧完整校验流程(第一档 overwrite-only 用):

1. 读 header,比对 magic。
2. 按 payload_size 算 header + payload 的 SHA256,与 TLV 0x01 比对。
3. 对"开头到 SHA256 段结束"的字节验 Ed25519 签名,与 TLV 0x02 比对。
4. 读版本号,与升级决策(比对 primary 槽版本,由里程碑 2-4 的逻辑消费)。
5. 跳转:按 ARM 惯例取镜像第 0 字为 MSP 初值、第 1 字为 reset handler。

## 4. 版本化与 bootloader 自身

镜像版本写入 header 三字段,版本比较规则:逐段比 major、minor、patch,先比出的
大者为新。bootloader 自身按同一格式打包、走同一工具签名,应用与升级器共用一套
格式与工具链。bootloader 的 OTA 自升级(三方搬运方案)是选学章,不进第一档默认
承诺,详见 chatlog 2026-10-17 讨论。

## 5. 与 MCUboot 的概念对照

本格式概念对齐 MCUboot,字节级不兼容,不做协议兼容承诺:

| 本格式                | MCUboot 对应物                  |
|-----------------------|---------------------------------|
| magic "BFLT"          | IMAGE_MAGIC(0x96f3b83d)       |
| header_size           | imgtool -H 参数                 |
| ver_major/minor/patch | 镜像版本三段                    |
| TLV 区                | MCUboot TLV(2 字节 tag + 2 字节长度)|
| SHA256 段             | TLV_HASH                        |
| Ed25519 段            | TLV_SIG_ED25519                 |
| flags bit0 测试镜像   | IMAGE_F_NON_BOOTABLE            |
| 槽尾 image_ok 打卡    | trailer image_ok(里程碑 4 实现) |

## 6. 工具接口预告(tools/ 里程碑 1 实现)

- `bootflint keygen -t ed25519 -o key.pem`:生成 Ed25519 私钥,公钥从私钥导出。
- `bootflint sign --key key.pem -v 1.0.0 -H 32 -S 65536 [--pad] in.bin -o out.bin`:
  打 header、算哈希、签名、按槽大小 -S 补齐 0xFF(--pad)。参数表照 MCUboot
  imgtool 惯例。
- `bootflint dump out.bin`:反解镜像为人读字段表,调试与教学共用。

依赖与工程:pyproject.toml + uv,签名算法用 cryptography 库的 Ed25519 实现。

## 7. 待评审清单

1. magic 取 "BFLT" 是否认可。
2. header 32 字节与字段表是否认可,保留字段填 0 的约定是否认可。
3. TLV 开头 2 字节总长的边界方案是否认可(MCUboot 用 header 内字段表 TLV 长度,
   本方案少占 header 4 字节,代价是 bootloader 必须先读 TLV 区头)。
4. 签名覆盖"到 SHA256 段为止"的范围是否认可。
5. flags bit0 借用为测试镜像标志,还是把测试标志完全交给槽尾 trailer(里程碑 4),
   当前草案两者都留了位,评审时二选一。
