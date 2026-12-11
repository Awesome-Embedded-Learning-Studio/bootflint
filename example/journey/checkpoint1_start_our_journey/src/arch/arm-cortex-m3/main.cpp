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
#include <cstdint>

// Jumped from the bootstrap, specified no name mangling as
NO_MANGLING void boot_strap_main() {

    auto* const kData = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x00);
    auto* const kstate = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x04);
    auto* const kctrl = reinterpret_cast<volatile std::uint32_t*>(0x40004000U + 0x08);

    *kctrl = 0x1U; // enable the transmitter

    for (const char* p = "hello world\r\n"; *p != '\0'; ++p) {
        while ((*kstate & 0x1U) != 0U) {
            // transmit buffer is full, keep polling
        }
        *kData = static_cast<std::uint8_t>(*p);
    }

    while (true) {
        ;
    }
}
