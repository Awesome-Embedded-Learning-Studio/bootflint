#pragma once

#include "bootflint/base/types/address.hpp"
#include <cstdint>
namespace bootflint::driver::uart::config {

constexpr bootflint::base::types::address_t kUartBase = 0x40004000U;
constexpr uint32_t kUartData = 0x0U;
constexpr uint32_t kUartState = 0x04U;
constexpr uint32_t kUartControl = 0x08U;

} // namespace bootflint::driver::uart::config
