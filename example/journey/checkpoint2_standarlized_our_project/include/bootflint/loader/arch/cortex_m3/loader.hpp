#pragma once

#include "bootflint/loader/arch/cortex_m3/vector_table.hpp"
#include "bootflint/machine/memlayout.hpp"
#include <expected>
#include <string_view>

namespace bootflint::loader::cortex_m3 {
extern "C" [[noreturn]] void bootflint_enter_app(const base::types::address_t* vectors);

class Loader {
public:
    explicit Loader(const machine::BaseLayout& layout) : layout_(layout) {}

    [[nodiscard]] std::expected<void, std::string_view> validate() const noexcept {
        using Error = VectorTable::VectorError;
        const auto* words = vector_base();
        VectorTable vectors;
        vectors.set_vector(words[0], VectorTable::VectorType::kInitMsp);
        vectors.set_vector(words[1], VectorTable::VectorType::kResetVector);

        switch (vectors.base_check(layout_)) {
        case Error::kSuccess:
            return {};
        case Error::kEmpty:
            return std::unexpected("No application\r\n");
        case Error::kInvalidStackPointer:
            return std::unexpected("Invalid stack pointer\r\n");
        case Error::kInvalidThumbState:
            return std::unexpected("Missing Thumb bit\r\n");
        case Error::kInvalidResetVector:
            return std::unexpected("Invalid reset vector\r\n");
        }
        return std::unexpected("Unknown vector error\r\n");
    }

    [[noreturn]] void boot() const { bootflint_enter_app(vector_base()); }

private:
    [[nodiscard]] const base::types::address_t* vector_base() const noexcept {
        return reinterpret_cast<const base::types::address_t*>(layout_.code().begin());
    }

    const machine::BaseLayout& layout_;
};
} // namespace bootflint::loader::cortex_m3
