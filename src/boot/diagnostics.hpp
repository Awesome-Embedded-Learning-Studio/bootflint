#pragma once

#include "bootflint/platform.hpp"
#include <string_view>

namespace bootflint::boot {
[[nodiscard]] std::string_view validation_message(const platform::Loader::ValidationError& error);
} // namespace bootflint::boot
