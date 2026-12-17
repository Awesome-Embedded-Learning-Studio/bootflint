# Machine layer: the things that only change when the machine changes.
# QEMU calls this machine mps2-an385 and its core is a Cortex-M3, so pull in the core layer first.
include(${CMAKE_CURRENT_LIST_DIR}/../arch/arm-cortex-m3.cmake)

set(BOOTFLINT_MACHINE_HEADER bootflint/machine/mps2-an385/mps2-an385.hpp)
set(BOOTFLINT_MACHINE_TYPE bootflint::machine::MPS2_AN385)

add_library(bootflint_machine_mps2_an385 INTERFACE)
add_library(bootflint::machine::mps2-an385 ALIAS bootflint_machine_mps2_an385)

# Targets linked to this machine inherit the core options through this dependency
target_link_libraries(bootflint_machine_mps2_an385 INTERFACE bootflint::arch::arm-cortex-m3)
target_sources(bootflint_machine_mps2_an385 INTERFACE
    "${PROJECT_SOURCE_DIR}/src/machine/mps2-an385/mps2-an385.cpp"
    "${PROJECT_SOURCE_DIR}/src/driver/uart/uart.cpp"
    "${PROJECT_SOURCE_DIR}/src/driver/flash/ram_flash.cpp")
set(BOOTFLINT_APP_BASE 0x00010000)
set(BOOTFLINT_METADATA_BASE 0x003ff000)
target_link_options(bootflint_machine_mps2_an385 INTERFACE
    "-Wl,--defsym,kbootflint_app_end=${BOOTFLINT_METADATA_BASE}")
set(BOOTFLINT_LINKER_SCRIPT "${PROJECT_SOURCE_DIR}/src/machine/mps2-an385/linker.ld")

set(BOOTFLINT_AEX_HOST_BINDINGS "${PROJECT_SOURCE_DIR}/src/bindings/aex/mps2-an385/host_bindings.cpp")

# Arguments needed to run this machine under QEMU
set(BOOTFLINT_QEMU_MACHINE_ARGS -M mps2-an385 -cpu ${BOOTFLINT_ARCH_CPU})
