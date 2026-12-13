#pragma once

#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/storage.hpp"
#include "bootflint/image/crc32.hpp"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace bootflint::image {
// BFLT, format version, firmware version, byte count, payload CRC, manifest CRC.
inline constexpr std::size_t kManifestSize = 24;
struct ImageInfo {
    std::uint32_t version;
    std::uint32_t size;
    std::uint32_t crc32;
};

namespace detail {
constexpr std::uint32_t read_le32(const std::byte* data) noexcept {
    return std::to_integer<std::uint32_t>(data[0]) |
           (std::to_integer<std::uint32_t>(data[1]) << 8U) |
           (std::to_integer<std::uint32_t>(data[2]) << 16U) |
           (std::to_integer<std::uint32_t>(data[3]) << 24U);
}
} // namespace detail

[[nodiscard]] inline std::expected<ImageInfo, std::string_view>
decode_manifest(std::span<const std::byte, kManifestSize> data) {
    using detail::read_le32;
    const auto kMagic = read_le32(data.data());
    if (kMagic == 0 || kMagic == UINT32_MAX) {
        return std::unexpected("Missing image metadata\r\n");
    }
    if (kMagic != 0x544c4642U) {
        return std::unexpected("Invalid image magic\r\n");
    }
    Crc32 checksum;
    checksum.update(data.first(20));
    if (checksum.value() != read_le32(data.data() + 20)) {
        return std::unexpected("Metadata CRC mismatch\r\n");
    }
    if (read_le32(data.data() + 4) != 1U) {
        return std::unexpected("Unsupported image format\r\n");
    }
    return ImageInfo{
        .version = read_le32(data.data() + 8),
        .size = read_le32(data.data() + 12),
        .crc32 = read_le32(data.data() + 16),
    };
}

template <driver::model::ReadableStorage Payload, driver::model::ReadableStorage Metadata>
[[nodiscard]] std::expected<ImageInfo, std::string_view> verify(Payload& payload,
                                                                Metadata& metadata) {
    std::byte header[kManifestSize];
    if (!metadata.read(0, header)) {
        return std::unexpected("Cannot read image metadata\r\n");
    }
    const auto kInfo = decode_manifest(header);
    if (!kInfo) {
        return std::unexpected(kInfo.error());
    }
    if (kInfo->size == 0 || kInfo->size > payload.size()) {
        return std::unexpected("Invalid image size\r\n");
    }
    Crc32 checksum;
    std::byte buffer[256];
    for (base::types::address_t offset = 0; offset < kInfo->size;) {
        const auto kRemaining = kInfo->size - offset;
        const auto kCount = kRemaining < sizeof(buffer) ? kRemaining : sizeof(buffer);
        const auto kChunk = std::span{buffer}.first(kCount);
        if (!payload.read(offset, kChunk)) {
            return std::unexpected("Cannot read application\r\n");
        }
        checksum.update(kChunk);
        offset += kCount;
    }
    if (checksum.value() != kInfo->crc32) {
        return std::unexpected("Application CRC mismatch\r\n");
    }
    return kInfo;
}
} // namespace bootflint::image
