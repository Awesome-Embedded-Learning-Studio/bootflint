#include "diagnostics.hpp"
#include "bootflint/image/manifest.hpp"
#include "bootflint/image/verify.hpp"
#include "bootflint/platform.hpp"
#include <string_view>
#include <variant>

namespace bootflint::boot {
namespace {
std::string_view message(image::Manifest::Error error) {
    using Error = image::Manifest::Error;
    switch (error) {
    case Error::kInvalidLength:
        return "Invalid metadata size";
    case Error::kMissing:
        return "Missing image metadata";
    case Error::kInvalidMagic:
        return "Invalid image magic";
    case Error::kInvalidChecksum:
        return "Metadata CRC mismatch";
    case Error::kUnsupportedFormat:
        return "Unsupported image format";
    case Error::kInvalidSize:
        return "Invalid image size";
    }
    return "Unknown manifest error";
}

std::string_view message(image::ImageError error) {
    using Error = image::ImageError;
    switch (error) {
    case Error::kMetadataRead:
        return "Cannot read image metadata";
    case Error::kExceedsCapacity:
        return "Invalid image size";
    case Error::kPayloadRead:
        return "Cannot read application";
    case Error::kPayloadChecksum:
        return "Application CRC mismatch";
    }
    return "Unknown image error";
}

std::string_view message(std::string_view text) {
    return text;
}

std::string_view message(const image::VerifyError& error) {
    return std::visit([](auto reason) { return message(reason); }, error);
}
} // namespace

std::string_view validation_message(const platform::Loader::ValidationError& error) {
    return std::visit([](const auto& cause) { return message(cause); }, error);
}
} // namespace bootflint::boot
