# Freestanding: no standard library and no OS underneath.
# The last three switches are the usual bare-metal C++ setup: no exceptions, no RTTI, no unwind tables.
add_library(bootflint_freestanding INTERFACE)
add_library(bootflint::freestanding ALIAS bootflint_freestanding)

target_compile_options(bootflint_freestanding INTERFACE
    -ffreestanding
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-fno-unwind-tables>"
)
target_link_options(bootflint_freestanding INTERFACE -nostdlib)
