// Adapted from CinuxOS (MIT). See src/base/format/LICENSE.
#pragma once

#include <cstddef>
#include <cstdint>

namespace bootflint::base::format_detail {

// Supported fields: %% %c %s %d %u %o %x %X %p, with l, ll, z and field widths.
struct Arg {
    uint64_t value; ///< Raw bits: integer value or pointer address.
};

constexpr Arg num_u(uint64_t raw) {
    return {.value = raw};
}
constexpr Arg num_s(int64_t raw) {
    return {.value = static_cast<uint64_t>(raw)};
}
inline Arg str(const char* raw) {
    return {.value = reinterpret_cast<uintptr_t>(raw)};
}
inline Arg ptr(const void* raw) {
    return {.value = reinterpret_cast<uintptr_t>(raw)};
}

struct ArgsView {
    const Arg* data; ///< First argument.
    size_t count;    ///< Number of arguments.

    template <size_t Count>
    static constexpr ArgsView of(const Arg (&array)[Count]) {
        return {.data = array, .count = Count};
    }
};

// Both functions return the number of bytes stored, excluding the trailing NUL.
size_t format_to_buf(char* out_buffer, size_t buffer_size, const char* format, ArgsView args);

size_t vformat_to_buf(char* out_buffer, size_t buffer_size, const char* format, ...);

} // namespace bootflint::base::format_detail
