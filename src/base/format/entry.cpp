// Adapted from CinuxOS (MIT). See src/base/format/LICENSE.
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <utility>

#include "bootflint/base/utils/detail/format.hpp"

#include "detail.hpp"

namespace bootflint::base::format_detail {

namespace detail {

void BufferSink::put(char character) {
    if (position + 1 < capacity) {
        data[position++] = character;
    }
}

void BufferSink::put_field(TextView text, FieldSpec spec) {
    if (!spec.left_align && spec.zero_pad && text.length > 0 && text.data[0] == '-') {
        put('-');
        ++text.data;
        --text.length;
        --spec.width;
    }
    if (!spec.left_align) {
        for (int i = text.length; i < spec.width && position + 1 < capacity; ++i) {
            put(spec.zero_pad ? '0' : ' ');
        }
    }
    for (int i = 0; i < text.length && position + 1 < capacity; ++i) {
        put(text.data[i]);
    }
    if (spec.left_align) {
        for (int i = text.length; i < spec.width && position + 1 < capacity; ++i) {
            put(' ');
        }
    }
}

void BufferSink::put_string(const char* text, FieldSpec spec) {
    spec.zero_pad = false;
    const char* const kText = text == nullptr ? "(null)" : text;
    int length = 0;
    while ((length < spec.width || std::cmp_less(length, capacity)) && length < INT_MAX &&
           kText[length] != '\0') {
        ++length;
    }
    put_field({.data = kText, .length = length}, spec);
}

FieldSpec parse_field_spec(const char*& cursor) {
    FieldSpec spec{};
    while (*cursor == '-' || *cursor == '0') {
        if (*cursor == '-') {
            spec.left_align = true;
        } else {
            spec.zero_pad = true;
        }
        ++cursor;
    }
    while (*cursor >= '0' && *cursor <= '9') {
        const int kDigit = *cursor - '0';
        spec.width = spec.width > (INT_MAX - kDigit) / 10 ? INT_MAX : (spec.width * 10) + kDigit;
        ++cursor;
    }
    if (*cursor == 'l') {
        ++cursor;
        spec.length = 1;
        if (*cursor == 'l') {
            ++cursor;
            spec.length = 2;
        }
    } else if (*cursor == 'z') {
        ++cursor;
        spec.length = 3;
    }
    return spec;
}

} // namespace detail

namespace {

class ArraySource {
public:
    explicit ArraySource(ArgsView args) : args_(args) {}

    char next_char() { return static_cast<char>(take()); }

    const char* next_string() {
        return reinterpret_cast<const char*>(static_cast<uintptr_t>(take()));
    }

    int64_t next_signed(int /*length*/) { return static_cast<int64_t>(take()); }

    uint64_t next_unsigned(int /*length*/) { return take(); }

    uintptr_t next_pointer() { return static_cast<uintptr_t>(take()); }

private:
    uint64_t take() { return position_ < args_.count ? args_.data[position_++].value : 0; }

    ArgsView args_;
    size_t position_ = 0;
};

} // namespace

size_t format_to_buf(char* out_buffer, size_t buffer_size, const char* format, ArgsView args) {
    ArraySource source(args);
    return detail::run_engine(out_buffer, buffer_size, format, source);
}

} // namespace bootflint::base::format_detail
