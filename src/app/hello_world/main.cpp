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
#include <cstdint>

extern "C" void app_main() {
    auto* const kdata = reinterpret_cast<volatile std::uint32_t*>(0x40004000U);
    auto* const kstate = reinterpret_cast<volatile std::uint32_t*>(0x40004004U);
    auto* const kctrl = reinterpret_cast<volatile std::uint32_t*>(0x40004008U);

    *kctrl = 1U;
    for (const char* p = "From APP: hello world!\r\n"; *p != '\0'; ++p) {
        while ((*kstate & 1U) != 0U) {
        }
        *kdata = static_cast<std::uint8_t>(*p);
    }

    for (;;) {
    }
}
