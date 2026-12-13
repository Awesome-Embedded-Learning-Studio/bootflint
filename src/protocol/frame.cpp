#include "frame.hpp"
#include "bootflint/image/crc32.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace bootflint::protocol {
namespace {
constexpr std::byte kFlag{0x7e};
constexpr std::byte kEscape{0x7d};
constexpr std::byte kMask{0x20};
constexpr std::byte kVersion{1};
constexpr std::size_t kHeader = 6;
constexpr std::size_t kTrailer = 4;

std::uint16_t read16(const std::byte* data) {
    return std::to_integer<std::uint32_t>(data[0]) |
           (std::to_integer<std::uint32_t>(data[1]) << 8U);
}

void put16(std::byte* data, std::uint16_t value) {
    data[0] = static_cast<std::byte>(value);
    data[1] = static_cast<std::byte>(static_cast<std::uint32_t>(value) >> 8U);
}

void put32(std::byte* data, std::uint32_t value) {
    put16(data, static_cast<std::uint16_t>(value));
    put16(data + 2, static_cast<std::uint16_t>(value >> 16U));
}

std::uint32_t checksum(std::span<const std::byte> data) {
    image::Crc32 crc;
    crc.update(data);
    return crc.value();
}
} // namespace

std::uint32_t read_offset(std::span<const std::byte> data) {
    return read16(data.data()) | (static_cast<std::uint32_t>(read16(data.data() + 2)) << 16U);
}

Decoder::Decoder(Buffer& buffer) : buffer_(buffer) {}

std::optional<Request> Decoder::push(std::byte byte) {
    if (byte == kFlag) {
        std::optional<Request> frame;
        if (used_ >= kHeader) {
            frame = parse();
        }
        started_ = true;
        used_ = 0;
        escaped_ = false;
        overflow_ = false;
        return frame;
    }
    if (!started_ || overflow_) {
        return std::nullopt;
    }
    if (escaped_) {
        byte ^= kMask;
        escaped_ = false;
        if (byte != kFlag && byte != kEscape) {
            overflow_ = true;
            return std::nullopt;
        }
    } else if (byte == kEscape) {
        escaped_ = true;
        return std::nullopt;
    }
    if (used_ == sizeof(buffer_)) {
        overflow_ = true;
    } else {
        buffer_[used_++] = byte;
    }
    return std::nullopt;
}

Request Decoder::parse() const {
    Request frame{
        .command = static_cast<Command>(buffer_[1]),
        .sequence = read16(buffer_ + 2),
        .payload = {},
        .status = Status::kBadFrame,
    };
    const auto kSize = read16(buffer_ + 4);
    if (overflow_ || escaped_ || used_ != kHeader + kSize + kTrailer) {
        return frame;
    }
    const auto kData = std::span{buffer_}.first(used_ - kTrailer);
    if (checksum(kData) != read_offset(std::span{buffer_}.subspan(kData.size(), kTrailer))) {
        frame.status = Status::kBadCrc;
    } else if (buffer_[0] != kVersion) {
        frame.status = Status::kUnsupported;
    } else {
        frame.payload = kData.subspan(kHeader);
        frame.status = Status::kOk;
    }
    return frame;
}

std::span<const std::byte> encode(const Request& request, Response response,
                                  std::span<std::byte, kMaxReply> output) {
    // LE: version, opcode, sequence, length, status, next offset, optional INFO, CRC32.
    std::byte body[25];
    body[0] = kVersion;
    body[1] = static_cast<std::byte>(request.command) | std::byte{0x80};
    put16(body + 2, request.sequence);
    body[6] = static_cast<std::byte>(response.status);
    put32(body + 7, response.next_offset);
    std::size_t length = 5;
    if (request.command == Command::kInfo && response.status == Status::kOk) {
        put32(body + 11, response.capacity);
        put32(body + 15, response.erase_size);
        put16(body + 19, kMaxChunk);
        length += 10;
    }
    put16(body + 4, static_cast<std::uint16_t>(length));
    put32(body + kHeader + length, checksum(std::span{body}.first(kHeader + length)));
    std::size_t used = 0;
    output[used++] = kFlag;
    for (auto byte : std::span{body}.first(kHeader + length + kTrailer)) {
        if (byte == kFlag || byte == kEscape) {
            output[used++] = kEscape;
            byte ^= kMask;
        }
        output[used++] = byte;
    }
    output[used++] = kFlag;
    return output.first(used);
}
} // namespace bootflint::protocol
