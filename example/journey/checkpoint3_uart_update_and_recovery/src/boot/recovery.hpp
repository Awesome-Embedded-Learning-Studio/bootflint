#pragma once

#include "bootflint/platform.hpp"

namespace bootflint::boot {
// Only an explicit ENTER request can interrupt a normal boot.
[[nodiscard]] bool update_requested();

// Return only after a BOOT request passes validation.
void receive_update(const platform::Machine& machine);
} // namespace bootflint::boot
