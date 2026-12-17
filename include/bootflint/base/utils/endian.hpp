#pragma once

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <utility>

namespace bootflint::base::endian {
template <typename T>
concept WireInteger = std::same_as<T, std::uint8_t> || std::same_as<T, std::uint16_t> ||
                      std::same_as<T, std::uint32_t> || std::same_as<T, std::uint64_t>;

template <WireInteger T, std::endian Order = std::endian::little>
[[nodiscard]] constexpr T read(std::span<const std::byte, sizeof(T)> data) noexcept {
    static_assert(Order == std::endian::little || Order == std::endian::big);
    using Word = std::common_type_t<T, unsigned>;
    const auto kLittle = [data]<std::size_t... Index>(std::index_sequence<Index...>) {
        return static_cast<T>(((std::to_integer<Word>(data[Index]) << (8U * Index)) | ...));
    }(std::make_index_sequence<sizeof(T)>{});
    if constexpr (Order == std::endian::big) {
        return std::byteswap(kLittle);
    } else {
        return kLittle;
    }
}

template <WireInteger T, std::endian Order = std::endian::little>
constexpr void write(std::span<std::byte, sizeof(T)> data, T value) noexcept {
    static_assert(Order == std::endian::little || Order == std::endian::big);
    using Word = std::common_type_t<T, unsigned>;
    if constexpr (Order == std::endian::big) {
        value = std::byteswap(value);
    }
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        data[i] = static_cast<std::byte>(static_cast<Word>(value) >> (8U * i));
    }
}
} // namespace bootflint::base::endian
