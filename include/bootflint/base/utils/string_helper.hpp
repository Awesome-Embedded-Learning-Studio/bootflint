#pragma once

#include <cstddef>

namespace bootflint::base::string {
constexpr auto fetch_length_of_string(const char* k_target) {
    std::size_t size = 0;
    while (*k_target != '\0') {
        size++;
        k_target++;
    }

    return size + 1; // With '\0'
}

} // namespace bootflint::base::string
