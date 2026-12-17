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
#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/base/memory_model.hpp"
#include "bootflint/driver/flash/ram_flash.hpp"
#include "bootflint/driver/uart/uart.hpp"
#include <aex/runtimes/check.hpp>
#include <cstddef>
#include <cstdint>

extern "C" {
extern const char kbootflint_ram_begin[];
extern const char _estack[];
extern const char kbootflint_app_base[];
extern const char kbootflint_app_end[];
extern const char kbootflint_flash_end[];
}

namespace bootflint::machine {
driver::uart::EarlyUart& MPS2_AN385::console() {
    constexpr base::types::address_t kUartBase = 0x40004000U;
    // For this machine, make this UART
    static driver::uart::EarlyUart uart{kUartBase};
    return uart;
}

namespace {
// AN385 SysTick uses the 25 MHz core clock. Poll COUNTFLAG without interrupts.
constexpr auto systick() {
    return driver::base::FlatMemVisitDelegate<std::uint32_t>{0xe000e010U};
}
constexpr base::types::address_t kControl = 0;
constexpr base::types::address_t kReload = 4;
constexpr base::types::address_t kCurrent = 8;
constexpr std::uint32_t kReloadValue = (25'000'000U / 4U) - 1U;
static_assert(kReloadValue <= 0x00ffffffU);

driver::flash::RamFlash& storage_device() {
    using base::types::address_t;
    constexpr address_t kEraseSize = 4096U;
    const auto kStart = reinterpret_cast<address_t>(kbootflint_app_base);
    const auto kEnd = reinterpret_cast<address_t>(kbootflint_flash_end);
    static driver::flash::RamFlash flash{
        {reinterpret_cast<volatile std::byte*>(kStart), kEnd - kStart}, kEraseSize};
    return flash;
}
} // namespace

MPS2_AN385::BootWindow::BootWindow() {
    constexpr std::uint32_t kEnable = 1U;
    constexpr std::uint32_t kCoreClock = 1U << 2U;
    systick().write(kControl, 0);
    systick().write(kReload, kReloadValue);
    systick().write(kCurrent, 0);
    systick().write(kControl, kCoreClock | kEnable);
}

bool MPS2_AN385::BootWindow::expired() const {
    constexpr std::uint32_t kCountFlag = 1U << 16U;
    return (systick().read(kControl) & kCountFlag) != 0;
}

MPS2_AN385::BootWindow::~BootWindow() {
    systick().write(kControl, 0);
    systick().write(kReload, 0);
    systick().write(kCurrent, 0);
}

MPS2_AN385::ApplicationPartition MPS2_AN385::application_partition() const {
    const auto& slot = layout_.code();
    auto partition = ApplicationPartition::create(storage_device(), 0, slot.end() - slot.begin());
    aex::safety::Check(partition.has_value(), "Invalid application partition");
    return *partition;
}

MPS2_AN385::ApplicationPartition MPS2_AN385::metadata_partition() const {
    const auto& slot = layout_.code();
    auto& flash = storage_device();
    const auto kStart = slot.end() - slot.begin();
    auto partition = ApplicationPartition::create(flash, kStart, flash.size() - kStart);
    aex::safety::Check(partition.has_value(), "Invalid metadata partition");
    return *partition;
}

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
