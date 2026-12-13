# Freestanding: no standard library and no OS underneath.
# Local statics must be initialized without concurrent access during boot.
add_library(bootflint_freestanding INTERFACE)
add_library(bootflint::freestanding ALIAS bootflint_freestanding)

target_compile_options(bootflint_freestanding INTERFACE
    -ffreestanding
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-fno-unwind-tables;-fno-threadsafe-statics>"
)
target_link_options(bootflint_freestanding INTERFACE -nostdlib)
