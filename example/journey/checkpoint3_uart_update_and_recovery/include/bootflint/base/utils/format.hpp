#pragma once

#include "bootflint/base/utils/detail/format.hpp"
#include <cstddef>
#include <utility>

namespace bootflint::base {

template <std::size_t BufferSize = 256>
struct FormatHelper {
    static_assert(BufferSize > 0);

    static FormatHelper& instance() {
        static constinit FormatHelper self{};
        return self;
    }

    template <typename... Args>
    char* format(const char* fmt, Args&&... args) {
        format_detail::vformat_to_buf(buffer_, BufferSize, fmt, std::forward<Args>(args)...);
        return buffer_;
    }

private:
    char buffer_[BufferSize];
};

// The next call using the same buffer size overwrites the result.
template <typename... Args>
inline char* format(const char* fmt, Args&&... args) {
    return FormatHelper<>::instance().format(fmt, std::forward<Args>(args)...);
}
} // namespace bootflint::base
