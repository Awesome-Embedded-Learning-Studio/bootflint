#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace bootflint::secure {
// CRC-32/ISO-HDLC, compatible with zlib.crc32.
[[nodiscard]] std::uint32_t crc32(std::span<const std::byte> bytes) noexcept;

class Crc32 {
public:
    void update(std::span<const std::byte> bytes) noexcept;
    [[nodiscard]] std::uint32_t value() const noexcept;

private:
    std::uint32_t state_ = 0xffffffffU;
};
} // namespace bootflint::secure
