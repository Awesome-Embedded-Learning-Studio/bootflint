#include "bootflint/driver/flash/ram_flash.hpp"
#include "bootflint/driver/model/storage.hpp"
#include <aex/runtimes/check.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>

namespace bootflint::driver::flash {
using model::StorageError;
using model::StorageResult;
static_assert(model::FlashDevice<RamFlash>);

namespace {
bool overlaps(std::span<volatile std::byte> memory, std::span<const std::byte> buffer) {
    if (buffer.empty()) {
        return false;
    }
    const auto kBase = reinterpret_cast<std::uintptr_t>(memory.data());
    const auto kBuffer = reinterpret_cast<std::uintptr_t>(buffer.data());
    return kBuffer < kBase ? kBase - kBuffer < buffer.size() : kBuffer - kBase < memory.size();
}
} // namespace

RamFlash::RamFlash(std::span<volatile std::byte> memory, address_t erase_size)
    : memory_(memory), erase_size_(erase_size) {
    aex::safety::Check(!memory.empty() && memory.size() <= std::numeric_limits<address_t>::max() &&
                           erase_size != 0 && memory.size() % erase_size == 0,
                       "Invalid RamFlash geometry");
}

StorageResult RamFlash::read(address_t offset, std::span<std::byte> out) const {
    if (!model::in_bounds(size(), offset, out.size())) {
        return std::unexpected(StorageError::kOutOfRange);
    }
    if (overlaps(memory_, out)) {
        return std::unexpected(StorageError::kOverlappingBuffer);
    }
    for (auto& byte : out) {
        byte = memory_[offset++];
    }
    return {};
}

StorageResult RamFlash::write(address_t offset, std::span<const std::byte> data) {
    if (!model::in_bounds(size(), offset, data.size())) {
        return std::unexpected(StorageError::kOutOfRange);
    }
    if (overlaps(memory_, data)) {
        return std::unexpected(StorageError::kOverlappingBuffer);
    }
    // Reject the whole request before modifying the first byte.
    for (std::size_t i = 0; i < data.size(); ++i) {
        if ((memory_[offset + i] & data[i]) != data[i]) {
            return std::unexpected(StorageError::kNeedsErase);
        }
    }
    for (const auto kByte : data) {
        memory_[offset++] = kByte;
    }
    return {};
}

StorageResult RamFlash::erase(address_t offset, std::size_t length) {
    if (!model::in_bounds(size(), offset, length)) {
        return std::unexpected(StorageError::kOutOfRange);
    }
    if (offset % erase_size_ != 0 || length % erase_size_ != 0) {
        return std::unexpected(StorageError::kMisaligned);
    }
    for (std::size_t i = 0; i < length; ++i) {
        memory_[offset + i] = std::byte{0xff};
    }
    return {};
}
} // namespace bootflint::driver::flash
