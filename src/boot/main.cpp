/**
 * @file main.cpp
 * @author CharlieChen114514 (725610365@qq.com)
 * @brief Boot the selected application or report why validation failed.
 * @version 0.1
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 *
 */
#include "bootflint/base/macro/help.h"
#include "bootflint/base/utils/string_helper.hpp"
#include "bootflint/driver/model/byte_stream.hpp"
#include "bootflint/platform.hpp"
#include "diagnostics.hpp"
#include "recovery.hpp"
#include <cstddef>
#include <span>

// Called by the bootloader startup assembly.
NO_MANGLING void boot_strap_main() {
    constexpr const char kHelloWorld[] = "hello bootflint\r\n";
    const bootflint::platform::Machine kMachine;
    bootflint::driver::model::BootConsole auto& uart = bootflint::platform::Machine::console();

    const std::span<const std::byte, bootflint::base::string::fetch_length_of_string(kHelloWorld)>
        kDataView{std::as_bytes(std::span{kHelloWorld})};

    const bootflint::platform::Loader kLoader{kMachine.memory_layout()};
    const auto kResult =
        kLoader.validate(kMachine.application_partition(), kMachine.metadata_partition());
    // Announce readiness after validation so a large image cannot shrink the host's window.
    uart.send(kDataView);
    if (!kResult) {
        uart.send(bootflint::boot::validation_message(kResult.error()));
        uart.send("\r\n");
    }
    if (!kResult || bootflint::boot::update_requested()) {
        bootflint::boot::receive_update(kMachine);
    }
    uart.prepare_handoff();
    kLoader.boot();
}
