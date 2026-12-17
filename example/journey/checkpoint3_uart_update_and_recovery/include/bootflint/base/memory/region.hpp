#pragma once
#include "bootflint/base/types/address.hpp"
#include <aex/runtimes/check.hpp>
#include <concepts>
#include <cstdint>
#include <utility>

namespace bootflint::base::memory {
template <std::integral AddressLength = types::address_t>
struct FlatRegion {
    constexpr FlatRegion() : low_{}, high_{} {}

    [[nodiscard]] constexpr AddressLength begin() const noexcept { return low_; }
    [[nodiscard]] constexpr AddressLength end() const noexcept { return high_; }
    [[nodiscard]] constexpr bool contains(AddressLength addr) const noexcept {
        return low_ <= addr && addr < high_;
    }

    constexpr FlatRegion(AddressLength low, AddressLength high) : low_(low), high_(high) {
        aex::safety::Check(low_ < high_); // Check this out
    }

    void set(std::pair<AddressLength, AddressLength> region) {
        low_ = region.first;
        high_ = region.second;
        aex::safety::Check(low_ < high_);
    }

    constexpr bool is_intersect(const FlatRegion& other) {
        // Well, We consider this cases like
        // |L1   |L2  |H1  | H2 and
        // |L2   |L1  |H2  | H1
        return high_ > other.low_ && low_ < other.high_;
    }

private:
    AddressLength low_, high_;
};
} // namespace bootflint::base::memory
