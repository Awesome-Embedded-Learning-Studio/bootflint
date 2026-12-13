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
#include "bootflint/driver/uart/uart.hpp"
#include "bootflint/platform.hpp"
#include <cstddef>
#include <span>

// Called by the bootloader startup assembly.
NO_MANGLING void boot_strap_main() {
    constexpr const char kHelloWorld[] = "hello bootflint\r\n";
    bootflint::driver::uart::EarlyUart& uart = bootflint::driver::uart::EarlyUart::instance();

    std::span<const std::byte, bootflint::base::string::fetch_length_of_string(kHelloWorld)>
        data_view{std::as_bytes(std::span{kHelloWorld})};

    uart.send(data_view);

    const bootflint::platform::Machine kmachine;
    const bootflint::platform::Loader kloader{kmachine.memory_layout()};
    const auto kresult = kloader.validate();
    if (kresult) {
        kloader.boot();
    }
    uart.send(kresult.error());

    // Stay in the bootloader until serial recovery is available.
    for (;;) {
    }
}
