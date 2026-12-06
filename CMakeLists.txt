cmake_minimum_required(VERSION 3.20)

# 交叉工具链必须在 project() 之前定下来
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake
      CACHE FILEPATH "bootflint cross toolchain")
endif()

project(bootflint C ASM)

add_executable(bootflint.elf
  src/startup.S
  src/uart.c
  src/main.c
)

target_include_directories(bootflint.elf PRIVATE include)

target_compile_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -std=c17 -O2 -g3
  -Wall -Wextra -ffreestanding
  -ffunction-sections -fdata-sections
)

target_link_options(bootflint.elf PRIVATE
  -mcpu=cortex-m3 -mthumb -nostdlib
  -T ${CMAKE_CURRENT_SOURCE_DIR}/src/linker.ld
  -Wl,--gc-sections
  -Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map
)

# 裸二进制:objcopy 从 ELF 抽出纯字节,烧写与签名用的就是它
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/bootflint.bin
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:bootflint.elf>
          ${CMAKE_BINARY_DIR}/bootflint.bin
  DEPENDS bootflint.elf
)
add_custom_target(binary ALL DEPENDS ${CMAKE_BINARY_DIR}/bootflint.bin)

# 体积报告跟着默认构建一起出
add_custom_command(TARGET binary POST_BUILD
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:bootflint.elf>
)

# 一条命令点火:cmake --build build --target run
add_custom_target(run
  COMMAND qemu-system-arm -M mps2-an385 -cpu cortex-m3 -nographic
           -kernel $<TARGET_FILE:bootflint.elf>
  DEPENDS bootflint.elf
)

# 冒烟自检:cmake --build build --target check
# 固件停在死循环里不会自己退出,所以判定不看 QEMU 的退出码,只看串口里有没有那一行。
add_custom_target(check
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/scripts/qemu-smoke.sh $<TARGET_FILE:bootflint.elf>
  DEPENDS bootflint.elf
)
