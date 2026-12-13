cmake_minimum_required(VERSION 3.28)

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
configure_file(cmake/platform.hpp.in generated/bootflint/platform.hpp @ONLY)

add_subdirectory(third_party/aex EXCLUDE_FROM_ALL)

add_executable(bootflint.elf
    ${BOOTFLINT_ARCH_STARTUP}
    ${BOOTFLINT_ARCH_HANDOFF}
    "${BOOTFLINT_AEX_HOST_BINDINGS}"
    src/base/format/entry.cpp
    src/base/format/entry_variadic.cpp
    src/base/format/radix.cpp
    src/boot/main.cpp
    src/driver/uart/uart.cpp
)

target_include_directories(bootflint.elf PRIVATE include "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(bootflint.elf PRIVATE
    aex::host
    bootflint::machine::${BOOTFLINT_MACHINE}
    bootflint::warnings
    bootflint::optimization
    bootflint::section_gc
    bootflint::language_standard
    bootflint::freestanding
)

target_link_options(bootflint.elf PRIVATE
    -T "${BOOTFLINT_LINKER_SCRIPT}"
    -Wl,-Map,${CMAKE_BINARY_DIR}/bootflint.map
)
set_property(TARGET bootflint.elf APPEND PROPERTY LINK_DEPENDS "${BOOTFLINT_LINKER_SCRIPT}")

add_subdirectory(src/app/hello_world)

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

# Load the application at its ELF addresses without setting the CPU entry point.
add_custom_target(run
    COMMAND qemu-system-arm ${BOOTFLINT_QEMU_MACHINE_ARGS} -nographic
            -kernel $<TARGET_FILE:bootflint.elf>
            -device "loader,file=$<TARGET_FILE:app.elf>"
    DEPENDS bootflint.elf app.elf
    VERBATIM
)
