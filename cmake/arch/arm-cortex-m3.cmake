# Core layer: the things that only change when the CPU core changes.
# Included by the machine files under cmake/machine/, never directly by the root CMakeLists.txt

set(BOOTFLINT_ARCH_CPU cortex-m3)
set(BOOTFLINT_LOADER_HEADER bootflint/loader/arch/cortex_m3/loader.hpp)
set(BOOTFLINT_LOADER_TYPE bootflint::loader::cortex_m3::Loader)

add_library(bootflint_arch_arm_cortex_m3 INTERFACE)
add_library(bootflint::arch::arm-cortex-m3 ALIAS bootflint_arch_arm_cortex_m3)

# Select the CPU. Compiling and linking must agree on the same core.
target_compile_options(bootflint_arch_arm_cortex_m3 INTERFACE -mcpu=${BOOTFLINT_ARCH_CPU} -mthumb)
target_link_options(bootflint_arch_arm_cortex_m3 INTERFACE -mcpu=${BOOTFLINT_ARCH_CPU} -mthumb)

# The startup code that belongs to this layer. The root CMakeLists.txt takes it from here.
set(BOOTFLINT_ARCH_STARTUP ${PROJECT_SOURCE_DIR}/src/arch/arm-cortex-m3/bootstrap.s)
set(BOOTFLINT_ARCH_HANDOFF ${PROJECT_SOURCE_DIR}/src/arch/arm-cortex-m3/handoff.s)
