#pragma once

#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/storage.hpp"
#include <cstddef>
#include <span>

namespace bootflint::driver::flash {
using bootflint::base::types::address_t;

// Attaching a device never erases existing data.
class RamFlash {
public:
    RamFlash(std::span<volatile std::byte> memory, address_t erase_size);
    [[nodiscard]] address_t size() const noexcept { return memory_.size(); }
    [[nodiscard]] address_t erase_size() const noexcept { return erase_size_; }
    [[nodiscard]] model::StorageResult read(address_t offset, std::span<std::byte> out) const;
    [[nodiscard]] model::StorageResult write(address_t offset, std::span<const std::byte> data);
    [[nodiscard]] model::StorageResult erase(address_t offset, std::size_t length);

private:
    std::span<volatile std::byte> memory_;
    address_t erase_size_;
};
} // namespace bootflint::driver::flash
