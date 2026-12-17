#pragma once

#include "bootflint/base/types/address.hpp"
#include <cstdint>

namespace bootflint::driver::uart::config {
using bootflint::base::types::address_t;

constexpr std::uint32_t kTxEnable = 1U;
constexpr std::uint32_t kRxEnable = 1U << 1U;
constexpr std::uint32_t kTxFull = 1U;
constexpr std::uint32_t kRxFull = 1U << 1U;
constexpr address_t kUartData = 0x0U;
constexpr address_t kUartState = 0x04U;
constexpr address_t kUartControl = 0x08U;

} // namespace bootflint::driver::uart::config
