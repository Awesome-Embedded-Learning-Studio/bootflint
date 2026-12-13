# Language standards, one per language. The assembly step does not take -std.
add_library(bootflint_language_standard INTERFACE)
add_library(bootflint::language_standard ALIAS bootflint_language_standard)

target_compile_options(bootflint_language_standard INTERFACE
    "$<$<COMPILE_LANGUAGE:C>:-std=c17>"
    "$<$<COMPILE_LANGUAGE:CXX>:-std=c++23>"
)
