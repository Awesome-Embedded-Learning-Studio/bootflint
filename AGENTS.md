# bootflint — Agent 通用入口

> 本文件是入库的公开入口,写给在本仓库工作的 Agent 工具与协作者。
> 维护者的 AI 协作规范与文字加工链由其私有工具链提供,不在仓库内分发。

## 本仓档案

- 语言/标准:C 与 C++ 双轨 + ARM 汇编(GNU as),交叉编译 arm-none-eabi,目标为裸机(freestanding,无 libc)

## 公开协作约定

- 提交前构建与测试全绿;不覆盖他人未提交改动。
- 语言/平台行为断言先写最小复现验证,不凭记忆,不编造输出。
- 机械格式交给工具:clang-format 与本仓 .clang-format/.clang-tidy 基线。
- 命名:类型 CamelCase、函数/变量 lower_case、宏 UPPER_CASE、全局 g_ 前缀。
