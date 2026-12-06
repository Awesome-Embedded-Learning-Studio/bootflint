# bootflint 交叉编译工具链:arm-none-eabi-gcc,目标 Cortex-M3。
# 不用 -D 指定,CMakeLists.txt 会在 project() 之前自动指到本文件。

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m3)

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_SIZE arm-none-eabi-size)

# 裸机目标没有能在这台电脑上运行的产物,
# 不让 CMake 在配置期试着编译并运行一段探测程序
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
