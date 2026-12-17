#include "bootflint/secure/checksum/crc32.hpp"
#include <cstddef>
#include <cstdint>
#include <span>

namespace bootflint::secure {
std::uint32_t crc32(std::span<const std::byte> bytes) noexcept {
    Crc32 checksum;
    checksum.update(bytes);
    return checksum.value();
}

[[gnu::noinline]] void Crc32::update(std::span<const std::byte> bytes) noexcept {
    for (const auto kByte : bytes) {
        state_ ^= std::to_integer<std::uint32_t>(kByte);
        for (unsigned bit = 0; bit < 8U; ++bit) {
            state_ = (state_ >> 1U) ^ ((state_ & 1U) != 0U ? 0xedb88320U : 0U);
        }
    }
}

std::uint32_t Crc32::value() const noexcept {
    return ~state_;
}
} // namespace bootflint::secure
