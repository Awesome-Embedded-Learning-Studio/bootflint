#include "bootflint/image/manifest.hpp"
#include "bootflint/base/utils/byte_cursor.hpp"
#include "bootflint/secure/checksum/crc32.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace bootflint::image {
namespace {
constexpr std::string_view kMagic = "BFLT";
constexpr std::uint32_t kFormatVersion = 1;
static_assert(Manifest::kEncodedSize == kMagic.size() + (5 * sizeof(std::uint32_t)));

bool is_missing(std::span<const std::byte, kMagic.size()> magic) noexcept {
    const auto kFill = magic.front();
    if (kFill != std::byte{0} && kFill != std::byte{0xff}) {
        return false;
    }
    return std::ranges::all_of(magic, [kFill](std::byte byte) { return byte == kFill; });
}
} // namespace

std::expected<Manifest, Manifest::Error> Manifest::parse(std::span<const std::byte> data) noexcept {
    if (data.size() != kEncodedSize) {
        return std::unexpected(Error::kInvalidLength);
    }
    const auto kIdentifier = data.first<kMagic.size()>();
    if (is_missing(kIdentifier)) {
        return std::unexpected(Error::kMissing);
    }
    if (!std::ranges::equal(kIdentifier, std::as_bytes(std::span{kMagic}))) {
        return std::unexpected(Error::kInvalidMagic);
    }

    base::ByteReader reader{data.subspan(kMagic.size())};
    std::uint32_t format{};
    std::uint32_t version{};
    std::uint32_t size{};
    std::uint32_t payload_crc{};
    std::uint32_t checksum{};
    if (!reader.read(format, version, size, payload_crc, checksum)) {
        return std::unexpected(Error::kInvalidLength);
    }
    if (secure::crc32(data.first(kEncodedSize - sizeof(checksum))) != checksum) {
        return std::unexpected(Error::kInvalidChecksum);
    }
    if (format != kFormatVersion) {
        return std::unexpected(Error::kUnsupportedFormat);
    }
    if (size == 0) {
        return std::unexpected(Error::kInvalidSize);
    }
    return Manifest{version, size, payload_crc};
}

Manifest::Manifest(std::uint32_t version, std::uint32_t size, std::uint32_t crc32) noexcept
    : version_(version), size_(size), crc32_(crc32) {}

std::uint32_t Manifest::version() const noexcept {
    return version_;
}
std::uint32_t Manifest::size() const noexcept {
    return size_;
}
std::uint32_t Manifest::crc32() const noexcept {
    return crc32_;
}
} // namespace bootflint::image
