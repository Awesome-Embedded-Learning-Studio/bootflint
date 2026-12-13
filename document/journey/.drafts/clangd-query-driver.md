---
title: "草稿 · 编辑器里的 clangd 找不到交叉工具链的头文件"
description: "草稿。VS Code 的 clangd 报 'cstdint' file not found，真构建不报。原因是 clangd 默认不运行交叉编译器去问头文件路径，修法是 --query-driver。"
draft: true
---

# 草稿：clangd 报 `'cstdint' file not found`

> 状态：草稿，2026-12-11 记，没走过文字加工，也没定并进哪一页。
> 当时的环境：VS Code（远程），clangd 插件 0.6.0，插件自带的 clangd 22.1.0，`arm-none-eabi-gcc` 16.2.0。

## 现象

`main.cpp` 里写着 `#include <cstdint>`，编辑器把它标红，提示是 `'cstdint' file not found`。后面还跟着一串连带出来的错：`use of undeclared identifier 'std'`，`auto` 推不出类型，一共 12 个。

同一个文件用 CMake 构建不报这一句。

## 原因

`CMakeLists.txt` 开头的 `set(CMAKE_EXPORT_COMPILE_COMMANDS ON)` 会生成 `build/compile_commands.json`，里面记着每个文件该用哪个编译器、带哪些开关。clangd 读到这个文件，知道该用 `/usr/bin/arm-none-eabi-g++`。

clangd 默认只拿这条命令里的开关，不去运行命令里的编译器，所以问不到交叉工具链自己的头文件目录。`<cstdint>` 在 `/usr/arm-none-eabi/include/c++/16.2.0`，clangd 按它自己的默认路径找不到。

真构建不报，是因为真构建就是 `arm-none-eabi-g++` 在跑，它当然知道自己的头文件在哪。

## 证据

照编辑器的方式让 clangd 打开这个文件，不加参数：

```bash
clangd --check=src/arch/arm-cortex-m3/main.cpp --compile-commands-dir=build
```

```text
E[...] [pp_file_not_found] Line 12: 'cstdint' file not found
I[...] All checks completed, 12 errors
```

加上 `--query-driver` 以后再跑一次：

```text
I[...] System includes extractor: successfully executed /usr/sbin/arm-none-eabi-g++
I[...] All checks completed, 1 errors
```

剩下的那 1 个是代码自己的错，跟 clangd 没关系。

## 修法

`.vscode/settings.json` 里加一条。`.vscode/` 已经在 `.gitignore` 里，这个文件不进提交。

```json
"clangd.arguments": [
    "--query-driver=/usr/bin/arm-none-eabi-*,/usr/sbin/arm-none-eabi-*"
]
```

- 这个参数是一份白名单，意思是允许 clangd 运行匹配上的编译器，去问头文件路径。只写这一套工具链，不要写成 `*`。
- 两个目录都写上。`compile_commands.json` 里记的是 `/usr/bin/` 那一份，终端里先找到的是 `/usr/sbin/` 那一份，它们是同一个程序。
- 启动参数只在 clangd 启动的时候读，改完要在命令面板里跑一次 `clangd: Restart language server`。

## 以后并进正文时要做的

- 定它放在哪，是并进“点火”那一页的排障部分，还是单独成一页。
- 路径、行号、版本号按那时的工程重新核一遍。
- 非 VS Code 的编辑器怎么配没有验证过，不写。
