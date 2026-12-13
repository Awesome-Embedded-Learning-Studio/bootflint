// Adapted from CinuxOS (MIT). See src/base/format/LICENSE.
#include <stdint.h>

#include "detail.hpp"

namespace bootflint::base::format_detail::detail {

namespace {

unsigned radix_for(char conversion) {
    switch (conversion) {
    case 'o':
        return 8U;
    case 'x':
    case 'X':
    case 'p':
        return 16U;
    default:
        return 10U;
    }
}

} // namespace

TextView format_number(uint64_t value, char conversion, NumberBuffer& buffer) {
    const unsigned kRadix = radix_for(conversion);
    const char* const kDigits = conversion == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
    // The signed source arrived as raw bits. Unsigned subtraction works
    // even for INT64_MIN, whose magnitude does not fit in int64_t.
    const bool kNegative = conversion == 'd' && value > INT64_MAX;
    if (kNegative) {
        value = uint64_t{0} - value;
    }

    int start = sizeof(buffer.digits);
    do {
        // Divide in 16-bit chunks to avoid the ARM 64-bit division runtime.
        uint32_t remainder = 0;
        uint64_t quotient = 0;
        for (int shift = 48; shift >= 0; shift -= 16) {
            const auto chunk = (remainder << 16) | static_cast<uint16_t>(value >> shift);
            quotient = (quotient << 16) | (chunk / kRadix);
            remainder = chunk % kRadix;
        }
        buffer.digits[--start] = kDigits[remainder];
        value = quotient;
    } while (value != 0);

    if (kNegative) {
        buffer.digits[--start] = '-';
    } else if (conversion == 'p') {
        buffer.digits[--start] = 'x';
        buffer.digits[--start] = '0';
    }
    return {.data = buffer.digits + start,
            .length = static_cast<int>(sizeof(buffer.digits)) - start};
}

} // namespace bootflint::base::format_detail::detail
