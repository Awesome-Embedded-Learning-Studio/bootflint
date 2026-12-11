cmake_minimum_required(VERSION 3.20)

# Features for dev
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The cross toolchain must be decided before project()
include(cmake/base/auto_select_toolchain.cmake)

# CXX is here for main.cpp. A target with C++ sources is linked by the g++ driver
project(bootflint
    VERSION 0.1.0
    LANGUAGES C CXX ASM)

# Compiler features that depend on neither the core nor the machine, one INTERFACE target per file.
# An INTERFACE target compiles nothing. It only carries the options that targets linking to it must use.
include(cmake/compiler_feature/compiler_feature.cmake)

# Pick the machine, mps2-an385 by default. Switch with -DBOOTFLINT_MACHINE=<machine>.
# A machine file brings its own core, so cmake/arch/ is never included directly here.
set(BOOTFLINT_MACHINE mps2-an385 CACHE STRING "bootflint runs on which machine")
include(cmake/machine/${BOOTFLINT_MACHINE}.cmake)

# Source list. The startup code belongs to the core, and cmake/arch/ reports where it is
add_executable(bootflint.elf
    ${BOOTFLINT_ARCH_STARTUP}
    src/arch/arm-cortex-m3/main.cpp
)

target_include_directories(bootflint.elf PRIVATE include)

# This target links the machine and the features it uses
target_link_libraries(bootflint.elf PRIVATE
    bootflint::machine::${BOOTFLINT_MACHINE}
    bootflint::warnings
    bootflint::optimization
    bootflint::section_gc
    bootflint::language_standard
    bootflint::freestanding
)

# The map file records the result of this very link, so it stays here
target_link_options(bootflint.elf PRIVATE -Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map)

# Raw binary: objcopy pulls the bare bytes out of the ELF. Flashing and signing use this one.
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/bootflint.bin
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:bootflint.elf>
    ${CMAKE_BINARY_DIR}/bootflint.bin
    DEPENDS bootflint.elf
)
add_custom_target(binary ALL DEPENDS ${CMAKE_BINARY_DIR}/bootflint.bin)

# The size report rides along with the default build
add_custom_command(TARGET binary POST_BUILD
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:bootflint.elf>
)

# The machine arguments come from cmake/machine/
add_custom_target(run
    COMMAND qemu-system-arm ${BOOTFLINT_QEMU_MACHINE_ARGS} -nographic
    -kernel $<TARGET_FILE:bootflint.elf>
    DEPENDS bootflint.elf
)
