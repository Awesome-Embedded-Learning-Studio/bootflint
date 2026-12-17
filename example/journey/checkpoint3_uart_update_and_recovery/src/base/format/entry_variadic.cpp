// Adapted from CinuxOS (MIT). See src/base/format/LICENSE.
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <type_traits>

#include "bootflint/base/utils/detail/format.hpp"

#include "detail.hpp"

namespace bootflint::base::format_detail {

namespace {

class VaSource {
public:
    explicit VaSource(va_list& args) : args_(args) {}

    char next_char() { return static_cast<char>(va_arg(args_, int)); }

    const char* next_string() { return va_arg(args_, const char*); }

    int64_t next_signed(int length) {
        if (length == 0) {
            return va_arg(args_, int);
        }
        if (length == 1) {
            return va_arg(args_, long);
        }
        if (length == 3) {
            return va_arg(args_, std::make_signed_t<size_t>);
        }
        return va_arg(args_, long long);
    }

    uint64_t next_unsigned(int length) {
        if (length == 0) {
            return va_arg(args_, unsigned int);
        }
        if (length == 1) {
            return va_arg(args_, unsigned long);
        }
        if (length == 3) {
            return va_arg(args_, size_t);
        }
        return va_arg(args_, unsigned long long);
    }

    uintptr_t next_pointer() { return reinterpret_cast<uintptr_t>(va_arg(args_, void*)); }

private:
    va_list& args_;
};

} // namespace

size_t vformat_to_buf(char* out_buffer, size_t buffer_size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    VaSource source(args);
    const auto kWritten = detail::run_engine(out_buffer, buffer_size, format, source);
    va_end(args);
    return kWritten;
}

} // namespace bootflint::base::format_detail
