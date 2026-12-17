#pragma once

#include "bootflint/base/types/address.hpp"
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace bootflint::driver::model {
using bootflint::base::types::address_t;

enum class StorageError : std::uint8_t {
    kOutOfRange,
    kMisaligned,
    kNeedsErase,
    kOverlappingBuffer,
    kInvalidGeometry,
};
using StorageResult = std::expected<void, StorageError>;

// Offsets are relative to the device or partition, in bytes.
template <typename T>
concept Storage = requires(const T& device) {
    { device.size() } -> std::same_as<address_t>;
};

template <typename T>
concept ReadableStorage =
    Storage<T> && requires(T& device, address_t offset, std::span<std::byte> out) {
        { device.read(offset, out) } -> std::same_as<StorageResult>;
    };

template <typename T>
concept WritableStorage =
    Storage<T> && requires(T& device, address_t offset, std::span<const std::byte> data) {
        { device.write(offset, data) } -> std::same_as<StorageResult>;
    };

template <typename T>
concept ErasableStorage =
    Storage<T> && requires(T& device, const T& view, address_t offset, std::size_t length) {
        { view.erase_size() } -> std::same_as<address_t>;
        { device.erase(offset, length) } -> std::same_as<StorageResult>;
    };

template <typename T>
concept FlashDevice = ReadableStorage<T> && WritableStorage<T> && ErasableStorage<T>;

[[nodiscard]] constexpr bool in_bounds(address_t capacity, address_t offset, std::size_t length) {
    return offset <= capacity && length <= capacity - offset;
}
} // namespace bootflint::driver::model
