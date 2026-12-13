#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace bootflint::protocol {
inline constexpr std::size_t kMaxChunk = 256;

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
    using Buffer = std::byte[6 + 4 + kMaxChunk + 4];
    explicit Decoder(Buffer& buffer);
    // Payload storage is borrowed until the next input byte.
    [[nodiscard]] std::optional<Request> push(std::byte byte);

private:
    [[nodiscard]] Request parse() const;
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

[[nodiscard]] std::uint32_t read_offset(std::span<const std::byte> data);
inline constexpr std::size_t kMaxReply = 2 + (2 * (6 + 15 + 4));
[[nodiscard]] std::span<const std::byte> encode(const Request& request, Response response,
                                                std::span<std::byte, kMaxReply> output);
} // namespace bootflint::protocol
