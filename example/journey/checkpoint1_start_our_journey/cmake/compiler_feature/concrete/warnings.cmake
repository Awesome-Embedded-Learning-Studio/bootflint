# Warnings: turn on -Wall and -Wextra
add_library(bootflint_warnings INTERFACE)
add_library(bootflint::warnings ALIAS bootflint_warnings)

target_compile_options(bootflint_warnings INTERFACE -Wall -Wextra)
