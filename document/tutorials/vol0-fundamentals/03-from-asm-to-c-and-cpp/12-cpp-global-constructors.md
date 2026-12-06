---
title: "12 · 裸机 C++ 的全局对象何时构造，需要哪些运行时支持"
description: "从 RT-Thread 登记 `cplusplus_system_init` 的一行读起，走到 `main()` 被调的那一刻，看清构造函数靠哪张表和表由谁填，再对照 bootflint 缺了哪些运行时支持。"
chapter: 3
order: 12
platform: rt-thread
difficulty: intermediate
language: cpp
tags:
  - cpp
  - global-constructors
  - init-array
  - rt-thread
---

# 裸机 C++ 的全局对象何时构造，需要哪些运行时支持

本篇假设咱们会 C 的基本语法，命令行上的编译和链接咱们都跑过，C++ 会多少咱们不作要求，构造函数这类词咱们碰到的时候就地解释。两份工作副本咱们都要用，RT-Thread（一个开源的实时操作系统）的行号咱们对着提交 `b3e0697cd21d` 读，bootflint（咱们自己在写的启动程序）的行号咱们对着提交 `0e4010541b8c` 读，bootflint 的配置用默认的，目标是 QEMU 里的板子 `mps2-an385`。

咱们在[启动代码怎样复制 .data 和清零 .bss，何时能用全局变量](11-data-copy-and-bss-zero.md)的那一篇里，收在两个循环跑完然后 `bl main` 进 C 的地方，全局变量从那一刻起咱们就可以放心读写。C++ 这边其实多出了一步，类是可以给对象配构造函数的，对象诞生的时候它自动跑一遍，C++ 要求全局对象的构造在 `main` 以前完成，bootflint 的启动代码里没有对应的安排，上一篇的结尾把这个没答的问题留给了本篇。

本篇要走的路咱们交代清楚，起点咱们定在 RT-Thread 的提交 `b3e0697cd21d` 上，头一处代码是 `components/libc/cplusplus/cxx_crt_init.c` 第 111 行的一行登记，终点是 `src/components.c` 第 202 行的 `main()` 被调到，路上要经过登记用的宏，经过链接脚本给的边界符号，经过 newlib（给嵌入式用的 C 标准库实现）的移植层换上去的空函数，也经过 `operator new` 身后的几个编译选项，bootflint 那一侧咱们放到后半段对照。Blue Pill（一块用 STM32F103 芯片的小开发板）的默认配置没开 C++，这个事实咱们走到配置那一步再展开。

## 起点：`.data` 和 `.bss` 就绪，调度器已经开跑

动手以前咱们把手头的东西清点一遍。`.data` 已经复制到位了，`.bss` 已经清成 0 了，这是上一篇两个循环的成果，堆也建好了，建堆的那行在 `bsp/stm32/libraries/HAL_Drivers/drv_common.c` 第 211 行，后面的 `rt_malloc` 靠它。板级初始化是在 `rt_hw_board_init()` 里收的尾，调它的地方在 `src/components.c` 第 249 行，调度器由第 283 行的 `rt_system_scheduler_start()` 放开，从那一刻起代码就跑在调度器的安排下了。

这些条件凑齐了，构造函数倒是还没有人调，因为调它们的时机在 `main` 线程里，而那个线程要等调度器安排才轮得到。线程被调度器带起来的过程归讲实时操作系统（RTOS）接手的那一篇，本篇咱们只看构造函数在哪一步被调。

## 登记与遍历：函数地址怎么进表，谁来挨个调

登记的动作只有一行，位置在 RT-Thread 的 `components/libc/cplusplus/cxx_crt_init.c` 第 111 行，提交咱们对着 `b3e0697cd21d` 读，让它生效的配置是 `RT_USING_CPLUSPLUS` 加 `RT_USING_COMPONENTS_INIT`，后一个宏在 Blue Pill 的 `rtconfig.h` 第 123 行有定义。咱们把这一行贴出来。

```c
INIT_COMPONENT_EXPORT(cplusplus_system_init);
```

宏的展开咱们到 `include/rtdef.h` 里看，贴出来的宏体在 GCC 分支的第 183 到 184 行，把变量送进段里的 `rt_section(x)` 出自 `include/rtcompiler.h` 第 16 到 17 行，展开后是 `__attribute__((section(x)))` 的样子，宏用的等级号来自 `INIT_COMPONENT_EXPORT` 在第 207 行给的 `"4"`。咱们把宏体贴出来。

```c
        #define INIT_EXPORT(fn, level)                                                       \
            rt_used const init_fn_t __rt_init_##fn rt_section(".rti_fn." level) = fn
```

宏体咱们念起来不难，函数地址被存成了一个 `const init_fn_t` 变量，变量名是用 `##` 拼出来的，段名的格式是 `.rti_fn.` 加等级号。这套机制按数字给要自动调的函数排序，数字的范围是从 `1` 到 `6`，排号越靠后的调得越晚，`cplusplus_system_init` 的等级 `4` 落在组件这一级上，等级宏的序列在 `rtdef.h` 第 192 到 211 行。RT-Thread 给这套按等级登记又按等级调用的机制起的名字是自动初始化，链接器把同名的段排在一起，运行时顺着排好的次序从一个等级走到另一个等级。分支咱们也交代两句。Blue Pill 的 `rtconfig.h` 没有定义 `RT_DEBUGING_AUTO_INIT`，所以走了贴出来的函数指针形式。要是定义了它，宏体就换成带函数名的结构体，多的那个函数名供打印用。没定义 `RT_USING_COMPONENTS_INIT` 的话，事情就更干脆了，`rtdef.h` 第 187 到 188 行的 `INIT_EXPORT` 展开成空，登记就什么都没留下。

登记只解决了地址放在哪，真正去调的函数就是登记那一行里的 `cplusplus_system_init`，位置还是 `cxx_crt_init.c` 的第 68 到 110 行，配置靠的还是 `RT_USING_CPLUSPLUS`，没开 `RT_USING_CPP_CRT_INIT` 的时候编进来的才是 `#ifndef` 包住的分支。函数开头声明两张表的边界符号，第 68 到 81 行的声明段咱们用话交代，不整块贴了，两张表各有各的起止符号，带 `__ctors` 前缀的一对包住构造函数，带 `__init_array` 前缀的一对包住初始化条目，四个符号的属性都是 `weak`，链接脚本没给的话它们的值就是 0，后面的判断靠这一点识别空表。叫法咱们在这里定下来，边界符号之间夹住的那段函数指针加上 `.init_array` 段本身，本篇的统一叫法是构造函数表。

循环咱们数出两段，头一段管第一张表的条目，第二段包在 `#ifndef` 的壳里，管的范围换成了第二张表。头一段从第 83 行的 `if` 跑到第 89 行的 `}`，第二段连同收尾的位置在它后面。两段的骨架是一样的，指针从头走到尾的每一步都在调位置上存的那个函数，第二段多了一个判断，地址落在头一张表范围内的条目跳过去，免得同一个构造函数被调了两回。第 91 到 110 行咱们整块贴出来。

```c
#ifndef RT_USING_CPP_CRT_INIT
    if (init_start && init_end)
    {
        for (p = init_start; (uintptr_t)p < (uintptr_t)init_end; p++)
        {
            /* Skip entries already called through the ctors range. */
            if (ctors_start && ctors_end &&
                (uintptr_t)p >= (uintptr_t)ctors_start &&
                (uintptr_t)p < (uintptr_t)ctors_end)
            {
                continue;
            }
            (*p)();
        }
    }
#endif
#endif

    return 0;
}
```

块里的循环咱们对着念，指针 `p` 的起点是 `init_start`，每一趟咱们都拿它跟 `init_end` 比一下，没到就把位置上的函数调一遍，`(*p)()` 干的就是这个活。里面的两个 `if` 咱们分开看。外层那个查 init_array 表的符号是不是 0。套在它里面的查 ctors 表的符号是不是 0，还要跳过 ctors 范围里已经调过的条目。咱们要是看到哪张表的符号是 0，跟它配对的 `if` 就整个进不去，两张表都空的话函数直接落到 `return 0` 收场，这一路是安静的。`continue` 跳过的条目正是地址落在第一张表范围里的那些，这样构造函数被调的次数就只有一次。ARM 编译器走的分支在第 51 到 67 行，那边符号的名字不一样，道理倒是相同的，本篇咱们不展开。

## 链接脚本给表划边界

表的边界符号咱们到链接脚本里找，链接脚本是告诉链接器哪段代码放哪个地址的文件。Blue Pill 的脚本在 `bsp/stm32/stm32f103-blue-pill/board/linker_scripts/link.lds` 里，收表的那几行在第 45 到 61 行，它们不受任何宏的控制，`KEEP` 收不到东西的时候也不报错，配置这一栏咱们写无。咱们把第 45 到 61 行贴出来。

```ld
        /* section information for initial. */
        . = ALIGN(4);
        __rt_init_start = .;
        KEEP(*(SORT(.rti_fn*)))
        __rt_init_end = .;

        . = ALIGN(4);

        PROVIDE(__ctors_start__ = .);
        KEEP (*(SORT(.init_array.*)))
        KEEP (*(.init_array))
        PROVIDE(__ctors_end__ = .);

        . = ALIGN(4);

        _etext = .;
    } > ROM = 0
```

脚本的动作咱们对着念，`SORT(.rti_fn*)` 把名字带 `.rti_fn` 前缀的段按名字排序连着放，登记的等级次序就这样在 ROM 里排好了队，走这个区间的循环要到 `rt_components_init()` 里才露面。跟着的两行 `KEEP` 把 `.init_array.*` 和 `.init_array` 收进来，`__ctors_start__` 的位置在收进来以前，`__ctors_end__` 的位置在收进来以后，遍历用的第一张表拿的就是这一对符号。这些内容都放在了 ROM 里，构造函数表就不用复制了，`.data` 那套搬运的活跟它无关。

没有的东西咱们也数了一遍，`__init_array_start` 和 `__init_array_end` 这一对符号在脚本里是找不到的，`.fini_array` 与 `.preinit_array` 的段名没有，`.ctors` 的段名也没有，所以在这个脚本下第二张表的符号是 0，第二段循环咱们就知道跑不起来了，构造函数的调用全落在第一张表上。链接器对没人引用的段本来有裁掉它的自由，`KEEP` 的作用就是把表保住，这里两处都加了，表就稳稳地留在了镜像里。

## 调用点在 `main` 线程里，C 运行时的老路被换成空壳

表排好了，剩下的问题是运行时谁去走它。答案在 `main` 线程的入口函数里，咱们读 RT-Thread 的 `src/components.c` 第 185 到 204 行，提交还是咱们对过的 `b3e0697cd21d`，让它生效的宏是 `RT_USING_USER_MAIN` 加 `RT_USING_COMPONENTS_INIT`，两个宏在 Blue Pill 的 `rtconfig.h` 第 123 和 124 行都有定义。咱们把整个函数贴出来。

```c
static void main_thread_entry(void *parameter)
{
    extern int main(void);
    RT_UNUSED(parameter);

#ifdef RT_USING_COMPONENTS_INIT
    /* RT-Thread components initialization */
    rt_components_init();
#endif /* RT_USING_COMPONENTS_INIT */

    /* invoke system main function */
#ifdef __ARMCC_VERSION
    {
        extern int $Super$$main(void);
        $Super$$main(); /* for ARMCC. */
    }
#elif defined(__ICCARM__) || defined(__GNUC__) || defined(__TASKING__) || defined(__TI_COMPILER_VERSION__)
    main();
#endif /* __ARMCC_VERSION */
}
```

函数体咱们读出两条路，`RT_USING_COMPONENTS_INIT` 定义了就调 `rt_components_init()`，调完了才轮到 `main()`，没定义的路就直奔 `main()` 了。GCC 分支落到第 202 行的 `main();`，ARM 编译器走的 `$Super$$main` 是它自己的跳转写法，本篇咱们不展开。构造函数就在 `rt_components_init()` 的那一遍里被调，`main()` 被调到的那一刻，全局对象已经是构造完的状态了。`rt_components_init()` 的循环咱们再看一眼，`RT_DEBUGING_AUTO_INIT` 没定义时的样子在 `src/components.c` 的第 128 到 135 行，咱们贴出来。

```c
#else
    volatile const init_fn_t *fn_ptr;

    for (fn_ptr = &__rt_init_rti_board_end; fn_ptr < &__rt_init_rti_end; fn_ptr++)
    {
        (*fn_ptr)();
    }
#endif /* RT_DEBUGING_AUTO_INIT */
```

循环的两端咱们对上了，起点符号 `__rt_init_rti_board_end` 定在等级 `1` 的 `.end` 段上，终点符号 `__rt_init_rti_end` 定在等级 `6` 的 `.end` 段上，指针走的每一格都调一个函数，`cplusplus_system_init` 的等级 `4` 正好落在这个区间里。等级 `1` 及以前的函数另有安排，调它们的活落在 `rt_components_board_init()` 身上，调用的时机在 `rt_hw_board_init()` 里，出处是 `bsp/stm32/libraries/HAL_Drivers/drv_common.c` 的第 249 到 252 行，板级初始化与构造函数的次序就这样定了。循环的写法不读返回值，登记的函数返回了什么它都不看。

C 运行时（编译工具链自带的一小段代码）里本来有一个进 `main` 以前调构造函数的函数 `__libc_init_array`，`operator new` 之类的函数也算在 C 运行时名下，RT-Thread 把 `__libc_init_array` 换成了空函数，位置在 `components/libc/compilers/newlib/syscalls.c` 的第 89 到 93 行，咱们贴出来。

```c
void __libc_init_array(void)
{
    /* we not use __libc init_aray to initialize C++ objects */
    /* __libc_init_array is ARM code, not Thumb; it will cause a hardfault. */
}
```

空函数顶掉库里的真身，原理咱们说一句，链接器遇到同名符号的时候会挑咱们这边的定义用，库里的原来那个就不进镜像了，笔者在实验里看到真身住在 `libc.a` 的 `libc_a-init.o` 里。就算哪个启动文件调了它，它碰到的也不会是构造函数表，构造这一步整个让给了前面遍历的那个函数。注释给的理由是 ARM 态的代码跑在这个位置会触发 hardfault，理由的真伪笔者没有核，能转述的只有注释的字面。这个目录编进构建的条件在 `components/libc/compilers/newlib/SConscript` 的第 10 到 19 行，检测到 newlib 而且没开 `RT_USING_EXTERNAL_LIBC` 的时候整个目录编入，Blue Pill 的 `rtconfig.h` 里没有 `RT_USING_NEWLIBC` 和 `RT_USING_LIBC` 的定义，靠构建时的检测加进来，这一步笔者没有核到。

## 运行时支持：`operator new` 接到堆上，异常用选项关掉

构造完的对象在运行期还得有东西可用，`new` 表达式背后真正分内存的函数叫 `operator new`，RT-Thread 把它接到了自己的堆上，咱们读 `components/libc/cplusplus/cxx_crt.cpp` 的第 14 到 17 行，生效的配置还是 `RT_USING_CPLUSPLUS`。咱们贴出来。

```cpp
void *operator new(size_t size)
{
    return rt_malloc(size);
}
```

剩下的三个运算符版本在第 19 到 32 行做了同样的转交，`rt_malloc` 和 `rt_free` 是 RT-Thread 堆的进和出两个口，开堆的宏是 `RT_USING_HEAP`，Blue Pill 的 `rtconfig.h` 第 103 行有它的定义，宏没开的话 `rt_malloc` 要的内存就没人给。纯虚函数（只声明没有实现的虚函数）被调到的时候，第 34 到 37 行的 `__cxa_pure_virtual` 负责接住它，那一行只打一条非法调用的提示。编译选项咱们到 `SConscript` 里看，这个目录怎么编的答案在它身上，位置是 `components/libc/cplusplus/SConscript` 的第 7 到 14 行，它是 Python 写的构建脚本，咱们贴出来。

```python
src     = ['cxx_crt_init.c', 'cxx_crt.cpp']
CPPPATH = [cwd]
CXXFLAGS = ''

if rtconfig.PLATFORM in GetGCCLikePLATFORM() and not GetDepend('RT_USING_CPP_EXCEPTIONS'):
    CXXFLAGS += ' -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -Wl,--gc-sections' # reduce resource consumptions

group = DefineGroup('CPP', src, depend=['RT_USING_CPLUSPLUS'], CPPPATH=CPPPATH, CXXFLAGS=CXXFLAGS)
```

`if` 的判断咱们念明白，平台在 GCC 这类编译器的名单里而且没开 `RT_USING_CPP_EXCEPTIONS` 的时候，`-fno-exceptions` 和 `-fno-rtti` 就进了编译命令，异常和运行时类型信息的代码不编进来，再按段裁剪掉没被引用的部分。`RT_USING_CPP_EXCEPTIONS` 的开关在 `Kconfig` 的第 32 到 34 行，默认是关着的。这两样的运行时代码是一大堆，占的空间不小，裸机上多数时候是用不上它们的，这里用编译选项把它们关掉了，省的空间就留给了别的部分。全局对象的静态析构在这一套支持里是没有的，全局对象的析构函数要等对象销毁时才跑，裸机上往往等不到销毁的时机，笔者拿 `grep` 在 `cxx_crt_init.c` 和 `cxx_crt.cpp` 两个文件里找 `atexit`，它是 C 库里登记退出回调用的函数，找到的匹配是零个，静态析构的这一头就没有实现。

## 对照 bootflint：编译器生成了什么，启动代码缺了什么

表里的条目是编译器填的，咱们拿一个小实验看，实验是笔者在写本篇的时候做的，产物都放在了 `/tmp/vol0-12/` 下，用 `arm-none-eabi-g++` 编译一个带全局对象的 `ctor.cpp`，编译的时候指定了 Cortex-M3 这个目标，源码咱们贴出来。

```cpp
// /tmp/vol0-12/ctor.cpp: 一个带构造函数的类,一个全局对象
class Led {
public:
    Led() : state_(1) {}          // 构造函数:把成员置 1
    int state() const { return state_; }
private:
    int state_;
};

Led g_led;                        // 全局对象
int g_zero;                       // 对照:没有构造函数的全局变量

extern "C" void cpp_entry(void) { }          // 备用入口,空的
int main() { return g_led.state() - 1; }     // 构造函数跑过则返回 0
```

类 `Led` 的构造函数把成员置成 1，`g_led` 是咱们放的全局对象，`main` 读它的成员然后减 1，构造函数跑过的话返回值就是 0。编译和链接的返回码都是 0，`nm` 看 `ctor.o` 的未定义符号，列表是空的，这个 `.o` 的外部依赖是零个，`readelf -S` 里出现了一个 4 字节的 `.init_array` 段，里面装的东西正好是一个函数指针。

编译器干的活咱们按顺序数，`g_led` 被放进了 `.bss`，`nm` 的符号表里它是 `B g_led`，成员的初值 1 没有进镜像，构造函数被包进一个自动生成的函数里，名字就落在了 `_GLOBAL__sub_I_g_led` 上，编译器给这个对象生成了一个这样的函数，名字里带着对象的名字，反汇编里它的内容就是把 1 存到 `g_led` 的地址上，它的地址被放进了 `.init_array`，表里的一个条目就这样填上了。填表的人咱们查明了，是编译器自己干的，链接脚本和遍历的循环各管各的一段。

本机的 `clang`（版本 `23.1.5`）给了不一样的答案，咱们把同样的源码和选项喂给它，它认为 `g_led` 的初值在编译期就能算出来，镜像里直接带上了初值，符号表里的标记是 `D g_led`，产物里没有 `.init_array` 段的影子，`_GLOBAL__sub_I_` 开头的符号也没有。两个词咱们在这里定下来，构造函数要在运行时跑一遍才算完的初始化叫动态初始化，编译期能算出初值的叫静态初始化，GCC 对这个类选了动态，clang 选了静态，这一点只是笔者本机的观察，clang 的普遍行为咱们没有证据。

咱们回到 bootflint 这边，它这一侧的现状拿三个文件说清，头一个文件是 [src/startup.S](../../../../src/startup.S) 里的启动代码，它是比 `main` 开跑得还早的那一小段。清 `.bss` 的循环到第 36 行结束，第 37 行的 `bl main` 接在这一步后面，第 29 到 39 行咱们贴出来。

```asm
2:  /* 清零 .bss(_sbss.._ebss),C 标准要求未初始化全局变量读出为 0 */
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:  cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:  bl main
    /* main 不该返回。真返回了就停在这里,免得 CPU 继续执行后面的无关内容 */
    b .
```

循环跑完就直接进 `main` 了，中间没有任何调表的安排，这一眼咱们就看得出来。链接脚本 [src/linker.ld](../../../../src/linker.ld) 的第 19 到 26 行只有 `.text` 的收拢，咱们贴出来。

```ld
  .text :
  {
    KEEP(*(.vectors))
    *(.text*)
    *(.rodata*)
    . = ALIGN(4);
    _etext = .;
  } > FLASH
```

缺的东西咱们对了一遍，`.init_array` 的行在脚本里没有，`.fini_array` 加 `.ctors` 加 `.preinit_array` 也找不到它们的行，`__init_array_start` 一类的符号一个都没有。`CMakeLists.txt` 第 9 行的 `project(bootflint C ASM)` 只声明了 C 和汇编，源文件列表里的成员有 `startup.S` 和 `uart.c` 加 `main.c`。C++ 的轨还没有铺，本篇不能把 bootflint 写成已经支持 C++ 的样子，它要补的就是咱们前面走的这一套。

## 走不通的时候

头一种走不通的情况出在配置上，配置里少了 `RT_USING_CPLUSPLUS` 的定义，`components/libc/cplusplus/SConscript` 第 14 行的 `DefineGroup` 依赖不满足，两个源文件就不进构建了，`.rti_fn.4` 里就没有 `cplusplus_system_init` 的登记了，`rt_components_init()` 的循环路过那个位置时什么也不调，带构造函数的全局对象到 `main()` 被调都没有构造。链接脚本的那两行 `KEEP` 收不到东西，链接是不报错的。Blue Pill 的默认配置正是这个样子，在它的 `rtconfig.h` 里拿 `grep -n CPLUSPLUS` 去查，查到的匹配是零个，这一点是咱们从源码推出来的，Blue Pill 笔者没有构建过。

另一种走不通的情况落在 bootflint 身上，笔者把实验的 `ctor.o` 拿它现在的 `src/linker.ld` 链了一遍，`readelf -S` 显示 `.init_array` 成了孤儿段，孤儿段的意思是链接脚本没给它安排去处，地址是链接器自己挑的，挑中的位置在 `20000000`，紧挨着大小为 0 的 `.data`。`readelf -l` 里它在第二个 `LOAD` 的范围里，装载地址 `0x0000001c` 紧挨着 `_etext` 的值，它的大小是 4 字节，Flash 里有一份等着复制的镜像。

可是 `src/startup.S` 的复制循环只认 `_sdata` 到 `_edata`，`nm` 显示的两个符号都是 `20000000`，循环是一趟都不进的，构造函数的地址没有搬的份。清零循环的起点 `_sbss` 在 `20000004`，清零循环倒是会把 `g_led` 住的位置写成 0，启动代码的指令里没有一条去调 `_GLOBAL__sub_I_g_led`，`main` 读到的值是 0，减了 1 返回，设计里要的 0 出不来。这一点笔者是从反汇编读出的，QEMU 里没有跑的痕迹，`CMakeLists.txt` 第 28 行的 `-Wl,--gc-sections` 实验里没有加，加了以后没被 `KEEP` 的 `.init_array` 会不会被裁掉，笔者没有验证。

RT-Thread 这边还有一种静悄悄的走法咱们也记下来，某个 GCC 移植开了 `RT_USING_CPP_CRT_INIT`，它的启动代码却没有真正走到 `.init_array`。这时 `cxx_crt_init.c` 里第 75 到 80 行与第 91 到 106 行的两段 `#ifndef` 被预处理掉，第 75 到 80 行的声明也没有了，剩下能走的只有第一张表的路。链接脚本要是也没给 `__ctors_start__` 与 `__ctors_end__` 的定义，两个 `weak` 符号的值就是 0，第 83 行的 `if` 不进，函数直接落到了 `return 0` 上，一个构造函数的调用都没有发生，也没有报错的影子。`Kconfig` 第 15 行写的嘱咐是不要手动改这个通常由 BSP（板级支持包，一块板子的移植代码）设置的选项，防的就是这个局面。

咱们数到最后一处，`RT_USING_COMPONENTS_INIT` 缺定义的话，消失的会是登记和调用两头，`rtdef.h` 第 187 到 188 行的 `INIT_EXPORT` 展开成空，地址没有了存进去的地方，`components.c` 第 190 到 193 行的 `rt_components_init()` 调用被 `#ifdef` 掉，`main_thread_entry` 的路就直通 `main()` 了。Blue Pill 的 `rtconfig.h` 第 123 行有这个宏，默认配置是不会触发的。

## 终点与交接

终点咱们清点一遍，`rt_components_init()` 进门时手头有的东西都在前面备齐了，板级初始化做完了，堆建好了，调度器放开了，`.data` 复制了，`.bss` 清零了，构造函数表放的位置是 ROM，复制就不用了，出处是 Blue Pill 的 `link.lds` 第 53 到 56 行。

咱们看 `cplusplus_system_init` 跑完之后的状态，改了的只有一处，`__ctors_start__` 到 `__ctors_end__` 之间每个函数被调了一遍，对象身上的状态从只有初值镜像或全零，变成了构造函数跑过的样子，它返回的 0 没有人读。留给下一段的东西咱们也数一数，`src/components.c` 第 202 行的 `main()` 被调到时对象已经可用，`new` 和 `delete` 的堆是可用的，异常和 RTTI 的开关是关着的，关的依据就在 `SConscript` 第 12 行，静态析构是没有实现的部分。

## 证据与没核到的事

证据的话咱们照实交代，本篇只看了源码，RT-Thread 和 bootflint 的构建都没有发生过，QEMU 和真正的开发板上都没有跑的痕迹，实验的产物只是编译器与 binutils（汇编器、链接器这一套二进制工具）的报告，`ctor.elf` 的执行记录是零。RT-Thread 的工作副本是浅克隆，克隆的时候只拷了单个提交，子模块（仓库里引用的别的仓库）也没有拉。

- C++ 要求全局对象在 `main` 以前构造完，出处是 C++ 标准对全局对象初始化的要求，本篇没有引条款号。
- `__libc_init_array` 在 newlib 源码里遍历哪些段，笔者没有读 newlib 的源码，只从 `nm` 的输出看到它在 `libc_a-init.o` 里。
- `syscalls.c` 注释里 ARM 态会触发 hardfault 的理由，出处只有注释本身，笔者没有核。
- `-Wl,--gc-sections` 对没被 `KEEP` 的 `.init_array` 段的作用，笔者没有做实验验证，bootflint 的链接命令里用了它。
- STM32F103 的 GCC 启动文件不在这个工作副本里，子模块没有拉，`Reset_Handler` 到 `rtthread_startup` 之间有没有调 `__libc_init_array`，没有核到。
- Blue Pill 的 `rtconfig.h` 没有 `RT_USING_NEWLIBC` 和 `RT_USING_LIBC`，`syscalls.c` 编没编进镜像靠构建时的检测，笔者没有核到。
- clang 把 `g_led` 放进 `.data` 是本机的观察，不是 clang 的普遍行为，GCC 与 clang 的差异只到这两个编译器为止。

本篇咱们把构造函数从登记走到了调用，bootflint 的缺口也摆在了眼前。下一篇要接外部内存就绪以后的搬运，答案咱们放在[外部内存就绪以后，栈、全局数据和程序本身什么时候要搬](13-relocation-after-ram-ready.md)的那一篇里，到时候咱们接着走。
