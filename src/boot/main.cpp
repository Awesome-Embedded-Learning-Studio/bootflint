/**
 * @file main.cpp
 * @author CharlieChen114514 (725610365@qq.com)
 * @brief KChipMain of the Cortex M3
 * @version 0.1
 * @date 2026-12-11
 *
 * @copyright Copyright (c) 2026
 *
 */
#include "bootflint/base/macro/help.h"
#include "bootflint/driver/uart/uart.hpp"
#include <cstddef>
#include <cstdint>
#include <span>

extern "C" {
extern const std::uint32_t kbootflint_app_base[];
[[noreturn]] void bootflint_enter_app(const std::uint32_t* vectors);
}

constexpr auto fetch_length_of_string(const char* k_target) {
    std::size_t size = 0;
    while (*k_target != '\0') {
        size++;
        k_target++;
    }

    return size;
}

// Called by the bootloader startup assembly.
NO_MANGLING void boot_strap_main() {
    constexpr const char kHelloWorld[] = "hello bootflint\r\n";
    bootflint::driver::uart::EarlyUart uart;

    std::span<const std::byte, fetch_length_of_string(kHelloWorld) + 1> data_view{
        std::as_bytes(std::span{kHelloWorld})};

    uart.send(data_view);
    bootflint_enter_app(kbootflint_app_base);
}
