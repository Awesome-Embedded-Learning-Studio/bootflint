cmake_minimum_required(VERSION 3.28)

# Features for dev
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The cross toolchain must be decided before project()
include(cmake/base/auto_select_toolchain.cmake)

# CXX is here for main.cpp. A target with C++ sources is linked by the g++ driver
project(bootflint
    VERSION 0.1.0
    LANGUAGES C CXX ASM)

# Compiler features that depend on neither the core nor the machine, one INTERFACE target per file.
# An INTERFACE target compiles nothing. It only carries the options that targets linking to it must use.
include(cmake/compiler_feature/compiler_feature.cmake)

# Pick the machine, mps2-an385 by default. Switch with -DBOOTFLINT_MACHINE=<machine>.
# A machine file brings its own core, so cmake/arch/ is never included directly here.
set(BOOTFLINT_MACHINE mps2-an385 CACHE STRING "bootflint runs on which machine")
include(cmake/machine/${BOOTFLINT_MACHINE}.cmake)
configure_file(cmake/platform.hpp.in generated/bootflint/platform.hpp @ONLY)

add_subdirectory(third_party/aex EXCLUDE_FROM_ALL)

function(add_bootflint_firmware name entry)
    add_executable(${name}.elf
        ${BOOTFLINT_ARCH_STARTUP}
        ${BOOTFLINT_ARCH_HANDOFF}
        "${BOOTFLINT_AEX_HOST_BINDINGS}"
        "${PROJECT_SOURCE_DIR}/src/base/format/entry.cpp"
        "${PROJECT_SOURCE_DIR}/src/base/format/entry_variadic.cpp"
        "${PROJECT_SOURCE_DIR}/src/base/format/radix.cpp"
        "${PROJECT_SOURCE_DIR}/src/image/manifest.cpp"
        "${PROJECT_SOURCE_DIR}/src/secure/checksum/crc32.cpp"
        "${entry}"
    )
    target_include_directories(${name}.elf PRIVATE "${PROJECT_SOURCE_DIR}/include" "${PROJECT_BINARY_DIR}/generated")
    target_link_libraries(${name}.elf PRIVATE
        aex::host
        bootflint::machine::${BOOTFLINT_MACHINE}
        bootflint::warnings
        bootflint::optimization
        bootflint::section_gc
        bootflint::language_standard
        bootflint::freestanding
    )
    target_link_options(${name}.elf PRIVATE
        -T "${BOOTFLINT_LINKER_SCRIPT}"
        -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/${name}.map
    )
    set_property(TARGET ${name}.elf APPEND PROPERTY LINK_DEPENDS "${BOOTFLINT_LINKER_SCRIPT}")
endfunction()

add_bootflint_firmware(bootflint src/boot/main.cpp)
target_sources(bootflint.elf PRIVATE src/boot/diagnostics.cpp src/boot/recovery.cpp src/protocol/frame.cpp)
target_include_directories(bootflint.elf PRIVATE "${PROJECT_SOURCE_DIR}/src")

add_custom_target(tidy
    COMMAND python3 "${PROJECT_SOURCE_DIR}/scripts/clang_tidy.py" "${CMAKE_BINARY_DIR}"
    VERBATIM
)

add_subdirectory(src/app/hello_world)
set(BOOTFLINT_FIRMWARE_VERSION 1 CACHE STRING "Application version stored in the image manifest")
math(EXPR BOOTFLINT_APP_CAPACITY "${BOOTFLINT_METADATA_BASE} - ${BOOTFLINT_APP_BASE}")
set(BOOTFLINT_APP_BIN "${CMAKE_BINARY_DIR}/app.bin")
set(BOOTFLINT_APP_META "${CMAKE_BINARY_DIR}/app.meta")
add_custom_target(app_image ALL
    COMMAND python3 "${PROJECT_SOURCE_DIR}/tools/bootflint/pack_image.py"
            "${BOOTFLINT_APP_BIN}" "${BOOTFLINT_APP_META}"
            --version "${BOOTFLINT_FIRMWARE_VERSION}" --capacity "${BOOTFLINT_APP_CAPACITY}"
    DEPENDS app_binary
    BYPRODUCTS "${BOOTFLINT_APP_META}"
    VERBATIM
)
add_subdirectory(tests/uart EXCLUDE_FROM_ALL)
add_subdirectory(tests/storage EXCLUDE_FROM_ALL)
add_subdirectory(tests/recovery EXCLUDE_FROM_ALL)
# Start an empty slot and print the PTY path for the host uploader.
add_custom_target(run_recovery
    COMMAND qemu-system-arm ${BOOTFLINT_QEMU_MACHINE_ARGS} -display none -monitor stdio
            -serial pty -kernel $<TARGET_FILE:bootflint.elf>
    DEPENDS bootflint.elf
    USES_TERMINAL
    VERBATIM
)
add_custom_target(test_update
    COMMAND python3 "${PROJECT_SOURCE_DIR}/tests/uploader/update.py" $<TARGET_FILE:bootflint.elf>
            "${BOOTFLINT_APP_BIN}" "${CMAKE_BINARY_DIR}/app_v2.bin" ${BOOTFLINT_QEMU_MACHINE_ARGS}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    DEPENDS bootflint.elf app_binary app_v2_binary
    VERBATIM
)
add_custom_target(test_uploader
    COMMAND python3 "${PROJECT_SOURCE_DIR}/tests/uploader/run.py" $<TARGET_FILE:bootflint.elf>
            "${BOOTFLINT_APP_BIN}" "${BOOTFLINT_APP_META}" ${BOOTFLINT_QEMU_MACHINE_ARGS}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    DEPENDS bootflint.elf app_image
    VERBATIM
)
add_custom_target(test_protocol
    COMMAND python3 "${PROJECT_SOURCE_DIR}/tests/protocol/run.py" $<TARGET_FILE:bootflint.elf>
            "${BOOTFLINT_APP_BIN}" "${BOOTFLINT_APP_META}" ${BOOTFLINT_APP_BASE}
            ${BOOTFLINT_METADATA_BASE} ${BOOTFLINT_QEMU_MACHINE_ARGS}
    DEPENDS bootflint.elf app_image
    VERBATIM
)
add_custom_target(test_image
    COMMAND python3 "${PROJECT_SOURCE_DIR}/tests/image/run.py" $<TARGET_FILE:bootflint.elf>
            "${BOOTFLINT_APP_BIN}" "${BOOTFLINT_APP_META}" "${BOOTFLINT_FIRMWARE_VERSION}"
            ${BOOTFLINT_APP_BASE} ${BOOTFLINT_METADATA_BASE} ${BOOTFLINT_QEMU_MACHINE_ARGS}
    DEPENDS bootflint.elf app_image
    VERBATIM
)

# Raw binary: objcopy pulls the bare bytes out of the ELF. Flashing and signing use this one.
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/bootflint.bin
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:bootflint.elf>
    ${CMAKE_BINARY_DIR}/bootflint.bin
    DEPENDS bootflint.elf
)
add_custom_target(binary ALL DEPENDS ${CMAKE_BINARY_DIR}/bootflint.bin)

# The size report rides along with the default build
add_custom_command(TARGET binary POST_BUILD
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:bootflint.elf>
)

# Load the same bytes that were checksummed, including the initial values of .data.
add_custom_target(run
    COMMAND qemu-system-arm ${BOOTFLINT_QEMU_MACHINE_ARGS} -nographic
            -kernel $<TARGET_FILE:bootflint.elf>
            -device "loader,file=${BOOTFLINT_APP_BIN},addr=${BOOTFLINT_APP_BASE},force-raw=on"
            -device "loader,file=${BOOTFLINT_APP_META},addr=${BOOTFLINT_METADATA_BASE},force-raw=on"
    DEPENDS bootflint.elf app_image
    VERBATIM
)
