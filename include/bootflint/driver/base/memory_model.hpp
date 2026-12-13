#pragma once
#include "bootflint/base/types/address.hpp"
#include <concepts>

namespace bootflint::driver::base {

template <std::integral AddressLength>
struct FlatMemVisitDelegate {
    FlatMemVisitDelegate() = delete;

    constexpr explicit FlatMemVisitDelegate(bootflint::base::types::address_t address_of_base)
        : base_(address_of_base) {}

    /**
     * @brief Read the data from the target address, given the offset
     *
     * @param address_offset
     * @return The data visit in the FlatMemory Model
     */
    AddressLength read(AddressLength address_offset) const {
        return *reinterpret_cast<volatile AddressLength*>(base_ + address_offset);
    }

    /**
     * @brief Write Data to the target address, given the offset
     *
     * @param address_offset
     * @param data
     */
    void write(AddressLength address_offset, AddressLength data) {
        auto* const kTargetAddress =
            reinterpret_cast<volatile AddressLength*>(base_ + address_offset);
        *kTargetAddress = data;
    }

private:
    bootflint::base::types::address_t base_;
};
} // namespace bootflint::driver::base
