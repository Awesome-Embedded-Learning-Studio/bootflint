#pragma once
#include "bootflint/base/memory/region.hpp"
#include "bootflint/base/types/address.hpp"

#include <cstdint>
#include <utility>
namespace bootflint::machine {
/**
 * @brief   For Arm machine, we must need to tell the ram or code regions
 *          or we can not place code and data to the correct places
 *
 */
struct BaseLayout {
    enum class Type : std::uint8_t { kRAM, kCode };
    [[nodiscard]] constexpr const auto& ram() const noexcept { return ram_; }
    [[nodiscard]] constexpr const auto& code() const noexcept { return code_; }

    void set_region(std::pair<base::types::address_t, base::types::address_t> region, Type type) {
        switch (type) {
        case Type::kRAM:
            ram_.set(region);
            break;
        case Type::kCode:
            code_.set(region);
            break;
        }
    }

private:
    base::memory::FlatRegion<base::types::address_t> ram_;
    base::memory::FlatRegion<base::types::address_t> code_;
};
} // namespace bootflint::machine
