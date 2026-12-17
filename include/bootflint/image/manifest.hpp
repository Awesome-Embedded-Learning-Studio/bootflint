#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace bootflint::image {
// BFLT, format version, firmware version, byte count, payload CRC, manifest CRC.
class Manifest {
public:
    static constexpr std::size_t kEncodedSize = 24;
    enum class Error : std::uint8_t {
        kInvalidLength,
        kMissing,
        kInvalidMagic,
        kInvalidChecksum,
        kUnsupportedFormat,
        kInvalidSize,
    };

    [[nodiscard]] static std::expected<Manifest, Error>
    parse(std::span<const std::byte> data) noexcept;
    [[nodiscard]] std::uint32_t version() const noexcept;
    [[nodiscard]] std::uint32_t size() const noexcept;
    [[nodiscard]] std::uint32_t crc32() const noexcept;

private:
    Manifest(std::uint32_t version, std::uint32_t size, std::uint32_t crc32) noexcept;

    std::uint32_t version_;
    std::uint32_t size_;
    std::uint32_t crc32_;
};
} // namespace bootflint::image
