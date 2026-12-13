# Optimize at -O2 and keep the most detailed debug information
add_library(bootflint_optimization INTERFACE)
add_library(bootflint::optimization ALIAS bootflint_optimization)

target_compile_options(bootflint_optimization INTERFACE -O2 -g3)
