#pragma once

#include "bootflint/base/utils/endian.hpp"
#include <bit>
#include <cstddef>
#include <span>

namespace bootflint::base {
template <std::endian Order = std::endian::little>
class ByteReader {
public:
    constexpr explicit ByteReader(std::span<const std::byte> data) : rest_(data) {}

    template <endian::WireInteger... Fields>
        requires(sizeof...(Fields) > 0)
    [[nodiscard]] constexpr bool read(Fields&... fields) noexcept {
        if (rest_.size() < (sizeof(Fields) + ...)) {
            return false;
        }
        (take(fields), ...);
        return true;
    }

    [[nodiscard]] constexpr std::span<const std::byte> remaining() const noexcept { return rest_; }

private:
    template <endian::WireInteger T>
    constexpr void take(T& field) noexcept {
        field = endian::read<T, Order>(rest_.first<sizeof(T)>());
        rest_ = rest_.subspan(sizeof(T));
    }

    std::span<const std::byte> rest_;
};

template <std::endian Order = std::endian::little>
class ByteWriter {
public:
    constexpr explicit ByteWriter(std::span<std::byte> data) : data_(data) {}

    template <endian::WireInteger... Fields>
        requires(sizeof...(Fields) > 0)
    [[nodiscard]] constexpr bool write(Fields... fields) noexcept {
        if (data_.size() - used_ < (sizeof(Fields) + ...)) {
            return false;
        }
        (put(fields), ...);
        return true;
    }

    [[nodiscard]] constexpr std::span<const std::byte> written() const noexcept {
        return data_.first(used_);
    }

private:
    template <endian::WireInteger T>
    constexpr void put(T field) noexcept {
        endian::write<T, Order>(data_.subspan(used_).first<sizeof(T)>(), field);
        used_ += sizeof(T);
    }

    std::span<std::byte> data_;
    std::size_t used_{};
};
} // namespace bootflint::base
