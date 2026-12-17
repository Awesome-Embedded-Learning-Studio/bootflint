if(NOT BOOTFLINT_MACHINE STREQUAL "mps2-an385")
    return()
endif()

add_bootflint_firmware(storage_probe main.cpp)
add_custom_target(test_storage
    COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
            "$<TARGET_FILE:storage_probe.elf>" "${BOOTFLINT_APP_BIN}" "${BOOTFLINT_APP_META}"
            ${BOOTFLINT_QEMU_MACHINE_ARGS}
    DEPENDS storage_probe.elf app_image
    VERBATIM
)
