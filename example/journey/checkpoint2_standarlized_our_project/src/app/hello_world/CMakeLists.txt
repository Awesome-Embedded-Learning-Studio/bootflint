cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_SYSTEM_NAME Generic)
    set(CMAKE_SYSTEM_PROCESSOR cortex-m3)
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    set(CMAKE_CXX_COMPILER arm-none-eabi-g++)
    set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
    project(hello_world_firmware LANGUAGES CXX ASM)
endif()

find_program(APP_OBJCOPY arm-none-eabi-objcopy REQUIRED)
set(app_linker_script "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld")
set(app_binary "${CMAKE_BINARY_DIR}/app.bin")

add_executable(app.elf startup.s main.cpp)
target_compile_features(app.elf PRIVATE cxx_std_17)
target_compile_options(app.elf PRIVATE
    -mcpu=cortex-m3 -mthumb -ffreestanding -O2 -Wall -Wextra
    "$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-fno-unwind-tables>"
)
target_link_options(app.elf PRIVATE
    -mcpu=cortex-m3 -mthumb -nostdlib -T "${app_linker_script}"
)
set_target_properties(app.elf PROPERTIES
    LINK_DEPENDS "${app_linker_script}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

add_custom_command(
    OUTPUT "${app_binary}"
    COMMAND "${APP_OBJCOPY}" -O binary $<TARGET_FILE:app.elf> "${app_binary}"
    DEPENDS app.elf
    VERBATIM
)
add_custom_target(app_binary ALL DEPENDS "${app_binary}")
