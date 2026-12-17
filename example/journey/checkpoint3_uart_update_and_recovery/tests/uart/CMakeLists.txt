function(uart_probe name cpu driver)
    add_executable(${name} ${name}.cpp
        ${PROJECT_SOURCE_DIR}/src/arch/arm-cortex-m3/bootstrap.s
        ${PROJECT_SOURCE_DIR}/src/driver/uart/${driver}.cpp)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/include)
    target_link_libraries(${name} PRIVATE aex::host bootflint::freestanding bootflint::warnings
        bootflint::language_standard bootflint::optimization bootflint::section_gc)
    target_compile_options(${name} PRIVATE -mcpu=${cpu} -mthumb)
    target_link_options(${name} PRIVATE -mcpu=${cpu} -mthumb -T ${CMAKE_CURRENT_SOURCE_DIR}/probe.ld)
    set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/probe.ld)
endfunction()

uart_probe(uart_cmsdk cortex-m3 uart)
uart_probe(uart_easydma cortex-m4 nrf52840_uarte)
add_custom_target(test_uart
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/run.py $<TARGET_FILE:uart_cmsdk> $<TARGET_FILE:uart_easydma>
    DEPENDS uart_cmsdk uart_easydma VERBATIM)
