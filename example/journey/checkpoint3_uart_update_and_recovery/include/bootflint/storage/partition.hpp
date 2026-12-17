#pragma once

#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/storage.hpp"
#include <cstddef>
#include <expected>
#include <span>

namespace bootflint::storage {
using base::types::address_t;
using driver::model::StorageError;
using driver::model::StorageResult;

// The device must outlive all of its partitions.
template <driver::model::Storage Device>
class Partition {
public:
    [[nodiscard]] static std::expected<Partition, StorageError>
    create(Device& device, address_t start, address_t length) {
        if (length == 0 || !driver::model::in_bounds(device.size(), start, length)) {
            return std::unexpected(StorageError::kOutOfRange);
        }
        if constexpr (driver::model::ErasableStorage<Device>) {
            const auto kBlock = device.erase_size();
            if (kBlock == 0) {
                return std::unexpected(StorageError::kInvalidGeometry);
            }
            if (start % kBlock != 0 || length % kBlock != 0) {
                return std::unexpected(StorageError::kMisaligned);
            }
        }
        return Partition{device, start, length};
    }

    [[nodiscard]] address_t size() const noexcept { return length_; }

    [[nodiscard]] address_t erase_size() const
        requires driver::model::ErasableStorage<Device>
    {
        return device_.erase_size();
    }

    [[nodiscard]] StorageResult read(address_t offset, std::span<std::byte> out) const
        requires driver::model::ReadableStorage<Device>
    {
        if (!driver::model::in_bounds(length_, offset, out.size())) {
            return std::unexpected(StorageError::kOutOfRange);
        }
        return device_.read(start_ + offset, out);
    }

    [[nodiscard]] StorageResult write(address_t offset, std::span<const std::byte> data)
        requires driver::model::WritableStorage<Device>
    {
        if (!driver::model::in_bounds(length_, offset, data.size())) {
            return std::unexpected(StorageError::kOutOfRange);
        }
        return device_.write(start_ + offset, data);
    }

    [[nodiscard]] StorageResult erase(address_t offset, std::size_t length)
        requires driver::model::ErasableStorage<Device>
    {
        if (!driver::model::in_bounds(length_, offset, length)) {
            return std::unexpected(StorageError::kOutOfRange);
        }
        return device_.erase(start_ + offset, length);
    }

private:
    Partition(Device& device, address_t start, address_t length)
        : device_(device), start_(start), length_(length) {}

    Device& device_;
    address_t start_;
    address_t length_;
};
} // namespace bootflint::storage
