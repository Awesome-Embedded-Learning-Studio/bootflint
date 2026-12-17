#pragma once

#include "bootflint/driver/model/storage.hpp"
#include "bootflint/image/verify.hpp"
#include "bootflint/loader/arch/cortex_m3/vector_table.hpp"
#include "bootflint/machine/memlayout.hpp"
#include <expected>
#include <string_view>
#include <variant>

namespace bootflint::loader::cortex_m3 {
extern "C" [[noreturn]] void bootflint_enter_app(const base::types::address_t* vectors);

class Loader {
public:
    using ValidationError = std::variant<image::VerifyError, std::string_view>;
    explicit Loader(const machine::BaseLayout& layout) : layout_(layout) {}

    template <driver::model::ReadableStorage Payload, driver::model::ReadableStorage Metadata>
    [[nodiscard]] std::expected<void, ValidationError>
    validate(const Payload& payload, const Metadata& metadata) const noexcept {
        using Error = VectorTable::VectorError;
        const auto* words = vector_base();
        VectorTable vectors;
        vectors.set_vector(words[0], VectorTable::VectorType::kInitMsp);
        vectors.set_vector(words[1], VectorTable::VectorType::kResetVector);

        switch (vectors.base_check(layout_)) {
        case Error::kSuccess: {
            const auto kImage = image::verify(payload, metadata);
            if (!kImage) {
                return std::unexpected(kImage.error());
            }
            // The first Thumb halfword must be inside the checksummed payload.
            const auto kOffset = (words[1] & ~1U) - layout_.code().begin();
            if (!driver::model::in_bounds(kImage->size(), kOffset, 2)) {
                return std::unexpected("Reset vector outside image");
            }
            return {};
        }
        case Error::kEmpty:
            return std::unexpected("No application");
        case Error::kInvalidStackPointer:
            return std::unexpected("Invalid stack pointer");
        case Error::kInvalidThumbState:
            return std::unexpected("Missing Thumb bit");
        case Error::kInvalidResetVector:
            return std::unexpected("Invalid reset vector");
        }
        return std::unexpected("Unknown vector error");
    }

    [[noreturn]] void boot() const { bootflint_enter_app(vector_base()); }

private:
    [[nodiscard]] const base::types::address_t* vector_base() const noexcept {
        return reinterpret_cast<const base::types::address_t*>(layout_.code().begin());
    }

    const machine::BaseLayout& layout_;
};
} // namespace bootflint::loader::cortex_m3
