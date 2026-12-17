#pragma once

#include <cstddef>
#include <cstdint>

namespace bootflint::protocol {
inline constexpr std::byte kFlag{0x7e};
inline constexpr std::byte kEscape{0x7d};
inline constexpr std::byte kMask{0x20};
inline constexpr std::uint8_t kVersion = 1;
inline constexpr std::uint8_t kReplyBit = 0x80;

inline constexpr std::size_t kHeader = 6;
inline constexpr std::size_t kTrailer = sizeof(std::uint32_t);
inline constexpr std::size_t kMaxChunk = 256;
inline constexpr std::size_t kMaxPayload = sizeof(std::uint32_t) + kMaxChunk;

inline constexpr std::uint16_t kReplySize = 5;
inline constexpr std::uint16_t kInfoSize = kReplySize + 10;
inline constexpr std::size_t kMaxReplyBody = kHeader + kInfoSize + kTrailer;
inline constexpr std::size_t kMaxReply = 2 + (2 * kMaxReplyBody);
} // namespace bootflint::protocol
