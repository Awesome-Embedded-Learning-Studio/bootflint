#pragma once

#include "bootflint/base/types/address.hpp"
#include "bootflint/machine/memlayout.hpp"
#include <cstdint>

namespace bootflint::loader::cortex_m3 {
struct VectorTable {
    enum class VectorType : std::uint8_t { kInitMsp, kResetVector };
    constexpr void set_vector(base::types::address_t addr, VectorType type) noexcept {
        switch (type) {
        case VectorType::kInitMsp:
            initial_stack_pointer_ = addr;
            break;
        case VectorType::kResetVector:
            reset_vector_ = addr;
            break;
        }
    }

    enum class VectorError : std::uint8_t {
        kSuccess,
        kEmpty,
        kInvalidStackPointer,
        kInvalidThumbState,
        kInvalidResetVector,
    };

    [[nodiscard]] constexpr VectorError
    base_check(const machine::BaseLayout& layout) const noexcept {
        const auto kStackPointer = initial_stack_pointer_;
        if ((kStackPointer == 0 && reset_vector_ == 0) ||
            (kStackPointer == UINT32_MAX && reset_vector_ == UINT32_MAX)) {
            return VectorError::kEmpty;
        }

        // A descending stack can start one byte past the last RAM address.
        const auto& ram = layout.ram();
        if (kStackPointer <= ram.begin() || kStackPointer > ram.end() ||
            (kStackPointer & 7U) != 0) {
            return VectorError::kInvalidStackPointer;
        }
        if ((reset_vector_ & 1U) == 0) {
            return VectorError::kInvalidThumbState;
        }

        // The slot starts with the initial MSP and reset vector, not instructions.
        const auto kEntry = reset_vector_ & ~1U;
        const auto& slot = layout.code();
        if (!slot.contains(kEntry) || kEntry - slot.begin() < sizeof(VectorTable)) {
            return VectorError::kInvalidResetVector;
        }
        return VectorError::kSuccess;
    }

private:
    base::types::address_t initial_stack_pointer_{};
    base::types::address_t reset_vector_{};
};

static_assert(sizeof(VectorTable) == 8, "Vector Table should be 8 bytes");

} // namespace bootflint::loader::cortex_m3
