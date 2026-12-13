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
    auto* const kData = reinterpret_cast<volatile std::uint32_t*>(0x40004000U);
    auto* const kState = reinterpret_cast<volatile std::uint32_t*>(0x40004004U);
    auto* const kControl = reinterpret_cast<volatile std::uint32_t*>(0x40004008U);

#ifdef HELLO_WORLD_V2
    static constexpr char kGreeting[] = "From APP V2: hello again!\r\n";
#else
    static constexpr char kGreeting[] = "From APP: hello world!\r\n";
#endif
    *kControl = 1U;
    for (const char* cursor = kGreeting; *cursor != '\0'; ++cursor) {
        while ((*kState & 1U) != 0U) {
        }
        *kData = static_cast<std::uint8_t>(*cursor);
    }

    for (;;) {
    }
}
