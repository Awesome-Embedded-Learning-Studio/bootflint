/**
 * @file mps2-an385.cpp
 * @author CharlieChen114514 (725610365@qq.com)
 * @brief
 * @version 0.1
 * @date 2026-12-13
 *
 * @copyright Copyright (c) 2026
 *
 */
#include "bootflint/machine/mps2-an385/mps2-an385.hpp"

extern "C" {
extern const char kbootflint_ram_begin[];
extern const char _estack[];
extern const char kbootflint_app_base[];
extern const char kbootflint_app_end[];
}

namespace bootflint::machine {
MPS2_AN385::MPS2_AN385() {
    using base::types::address_t;
    layout_.set_region(
        {reinterpret_cast<address_t>(kbootflint_ram_begin), reinterpret_cast<address_t>(_estack)},
        BaseLayout::Type::kRAM);
    layout_.set_region({reinterpret_cast<address_t>(kbootflint_app_base),
                        reinterpret_cast<address_t>(kbootflint_app_end)},
                       BaseLayout::Type::kCode);
}
} // namespace bootflint::machine
