#pragma once

#include "settings.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace bootflint::protocol {
enum class Command : std::uint8_t { kInfo = 1, kBegin, kWrite, kEnd, kBoot, kAbort, kEnter };
enum class Status : std::uint8_t {
    kOk,
    kBadFrame,
    kBadCrc,
    kUnsupported,
    kBadState,
    kBadSequence,
    kBadOffset,
    kBadSize,
    kBadManifest,
    kStorageError,
    kInvalidImage,
};

struct Request {
    Command command;
    std::uint16_t sequence;
    std::span<const std::byte> payload;
    Status status;
};

class Decoder {
public:
    using Buffer = std::byte[kHeader + kMaxPayload + kTrailer];
    explicit Decoder(Buffer& buffer);
    // Payload storage is borrowed until the next input byte.
    [[nodiscard]] std::optional<Request> push(std::byte byte);

private:
    [[nodiscard]] std::optional<Request> parse() const;
    Buffer& buffer_;
    std::size_t used_{};
    bool started_{};
    bool escaped_{};
    bool overflow_{};
};

struct Response {
    Status status;
    std::uint32_t next_offset;
    std::uint32_t capacity;
    std::uint32_t erase_size;
};

[[nodiscard]] std::span<const std::byte> encode(const Request& request, Response response,
                                                std::span<std::byte, kMaxReply> output);
} // namespace bootflint::protocol
