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

#include "bootflint/driver/flash/ram_flash.hpp"
#include "bootflint/driver/uart/uart.hpp"
#include "bootflint/machine/memlayout.hpp"
#include "bootflint/storage/partition.hpp"

namespace bootflint::machine {
struct MPS2_AN385 {
    using ApplicationPartition = storage::Partition<driver::flash::RamFlash>;

    class BootWindow {
    public:
        BootWindow();
        ~BootWindow();
        BootWindow(const BootWindow&) = delete;
        BootWindow& operator=(const BootWindow&) = delete;
        [[nodiscard]] bool expired() const;
    };

    MPS2_AN385();
    [[nodiscard]] ApplicationPartition application_partition() const;
    [[nodiscard]] ApplicationPartition metadata_partition() const;
    [[nodiscard]] static driver::uart::EarlyUart& console();
    [[nodiscard]] const BaseLayout& memory_layout() const noexcept { return layout_; }

private:
    BaseLayout layout_;
};
} // namespace bootflint::machine
