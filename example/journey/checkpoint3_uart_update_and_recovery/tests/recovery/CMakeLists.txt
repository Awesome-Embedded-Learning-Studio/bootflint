if(NOT BOOTFLINT_MACHINE STREQUAL "mps2-an385")
    return()
endif()

# Only the recovery test needs GDB. The production ELF has no fault-injection hooks.
add_custom_target(test_recovery
    COMMAND python3 -m tests.recovery.run $<TARGET_FILE:bootflint.elf>
            "${BOOTFLINT_APP_BIN}" "${CMAKE_BINARY_DIR}/app_v2.bin"
            ${BOOTFLINT_APP_BASE} ${BOOTFLINT_METADATA_BASE} ${BOOTFLINT_QEMU_MACHINE_ARGS}
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    DEPENDS bootflint.elf app_binary app_v2_binary
    VERBATIM
)
