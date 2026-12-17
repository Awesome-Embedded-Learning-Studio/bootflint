#pragma once

#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/storage.hpp"
#include "bootflint/image/manifest.hpp"
#include "bootflint/secure/checksum/crc32.hpp"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <variant>

namespace bootflint::image {
enum class ImageError : std::uint8_t {
    kMetadataRead,
    kExceedsCapacity,
    kPayloadRead,
    kPayloadChecksum,
};
using VerifyError = std::variant<Manifest::Error, ImageError>;

template <driver::model::ReadableStorage Payload, driver::model::ReadableStorage Metadata>
[[nodiscard]] std::expected<Manifest, VerifyError> verify(Payload& payload, Metadata& metadata) {
    std::byte header[Manifest::kEncodedSize];
    if (!metadata.read(0, header)) {
        return std::unexpected(ImageError::kMetadataRead);
    }
    const auto kManifest = Manifest::parse(header);
    if (!kManifest) {
        return std::unexpected(kManifest.error());
    }
    const auto kSize = kManifest->size();
    if (kSize > payload.size()) {
        return std::unexpected(ImageError::kExceedsCapacity);
    }
    secure::Crc32 checksum;
    std::byte buffer[256];
    for (base::types::address_t offset = 0; offset < kSize;) {
        const auto kRemaining = kSize - offset;
        const auto kCount = kRemaining < sizeof(buffer) ? kRemaining : sizeof(buffer);
        const auto kChunk = std::span{buffer}.first(kCount);
        if (!payload.read(offset, kChunk)) {
            return std::unexpected(ImageError::kPayloadRead);
        }
        checksum.update(kChunk);
        offset += kCount;
    }
    if (checksum.value() != kManifest->crc32()) {
        return std::unexpected(ImageError::kPayloadChecksum);
    }
    return *kManifest;
}
} // namespace bootflint::image
