# Machine layer: the things that only change when the machine changes.
# QEMU calls this machine mps2-an385 and its core is a Cortex-M3, so pull in the core layer first.
include(${CMAKE_CURRENT_LIST_DIR}/../arch/arm-cortex-m3.cmake)

add_library(bootflint_machine_mps2_an385 INTERFACE)
add_library(bootflint::machine::mps2-an385 ALIAS bootflint_machine_mps2_an385)

# Targets linked to this machine inherit the core options through this dependency
target_link_libraries(bootflint_machine_mps2_an385 INTERFACE bootflint::arch::arm-cortex-m3)
target_link_options(bootflint_machine_mps2_an385 INTERFACE
    -T ${PROJECT_SOURCE_DIR}/src/machine/mps2-an385/linker.ld)

# Arguments needed to run this machine under QEMU
set(BOOTFLINT_QEMU_MACHINE_ARGS -M mps2-an385 -cpu ${BOOTFLINT_ARCH_CPU})
