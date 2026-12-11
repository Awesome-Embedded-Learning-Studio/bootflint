# Section-level dead code elimination. The two halves only work together:
# the compiler puts every function and every variable into its own small section,
# and the linker drops the sections nobody references.
add_library(bootflint_section_gc INTERFACE)
add_library(bootflint::section_gc ALIAS bootflint_section_gc)

target_compile_options(bootflint_section_gc INTERFACE -ffunction-sections -fdata-sections)
target_link_options(bootflint_section_gc INTERFACE -Wl,--gc-sections)
