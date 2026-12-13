/**
 * @file mps2-an385.hpp
 * @author CharlieChen114514 (725610365@qq.com)
 * @brief
 * @version 0.1
 * @date 2026-12-13
 *
 * @copyright Copyright (c) 2026
 *
 */
#pragma once

#include "bootflint/base/memory/region.hpp"
#include "bootflint/base/types/address.hpp"
#include "bootflint/machine/memlayout.hpp"

namespace bootflint::machine {
struct MPS2_AN385 {
    MPS2_AN385();
    [[nodiscard]] const BaseLayout& memory_layout() const noexcept { return layout_; }

private:
    BaseLayout layout_;
};
} // namespace bootflint::machine
