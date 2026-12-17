#include "frame.hpp"
#include "bootflint/base/utils/byte_cursor.hpp"
#include "bootflint/base/utils/endian.hpp"
#include "bootflint/secure/checksum/crc32.hpp"
#include "settings.h"
#include <aex/runtimes/check.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace bootflint::protocol {
Decoder::Decoder(Buffer& buffer) : buffer_(buffer) {}

std::optional<Request> Decoder::push(std::byte byte) {
    if (byte == kFlag) {
        const auto kFrame = parse();
        started_ = true;
        used_ = 0;
        escaped_ = false;
        overflow_ = false;
        return kFrame;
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

std::optional<Request> Decoder::parse() const {
    const auto kPacket = std::span{buffer_}.first(used_);
    base::ByteReader reader{kPacket};
    std::uint8_t version{};
    std::uint8_t command{};
    std::uint16_t sequence{};
    std::uint16_t length{};
    if (!reader.read(version, command, sequence, length)) {
        return std::nullopt;
    }
    Request frame{
        .command = static_cast<Command>(command),
        .sequence = sequence,
        .payload = {},
        .status = Status::kBadFrame,
    };
    if (overflow_ || escaped_ || reader.remaining().size() != length + kTrailer) {
        return frame;
    }
    const auto kChecksum = base::endian::read<std::uint32_t>(kPacket.last<kTrailer>());
    if (secure::crc32(kPacket.first(used_ - kTrailer)) != kChecksum) {
        frame.status = Status::kBadCrc;
    } else if (version != kVersion) {
        frame.status = Status::kUnsupported;
    } else {
        frame.payload = reader.remaining().first(length);
        frame.status = Status::kOk;
    }
    return frame;
}

std::span<const std::byte> encode(const Request& request, Response response,
                                  std::span<std::byte, kMaxReply> output) {
    // LE: version, opcode, sequence, length, status, next offset, optional INFO, CRC32.
    std::byte body[kMaxReplyBody];
    base::ByteWriter writer{body};
    const bool kInfo = request.command == Command::kInfo && response.status == Status::kOk;
    const auto kOpcode =
        static_cast<std::uint8_t>(static_cast<unsigned>(request.command) | kReplyBit);
    const auto kLength = kInfo ? kInfoSize : kReplySize;
    const auto kStatus = static_cast<std::uint8_t>(response.status);
    aex::safety::Check(
        writer.write(kVersion, kOpcode, request.sequence, kLength, kStatus, response.next_offset));
    if (kInfo) {
        aex::safety::Check(writer.write(response.capacity, response.erase_size,
                                        static_cast<std::uint16_t>(kMaxChunk)));
    }
    aex::safety::Check(writer.write(secure::crc32(writer.written())));
    std::size_t used = 0;
    output[used++] = kFlag;
    for (auto byte : writer.written()) {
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
