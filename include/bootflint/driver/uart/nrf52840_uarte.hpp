#pragma once

#include "bootflint/driver/base/memory_model.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace bootflint::driver::uart {
class Nrf52840Uarte {
public:
    enum class Start : std::uint8_t { kStarted, kBusy, kInvalidBuffer };
    enum class RxState : std::uint8_t { kIdle, kPending, kComplete, kError };

    Nrf52840Uarte(bootflint::base::types::address_t base_address, std::uint32_t tx_pin,
                  std::uint32_t rx_pin);
    Nrf52840Uarte(const Nrf52840Uarte&) = delete;
    Nrf52840Uarte& operator=(const Nrf52840Uarte&) = delete;

    void send(std::span<const std::byte> data);
    void send(std::string_view message);
    [[nodiscard]] std::optional<std::byte> receive();
    [[nodiscard]] std::optional<std::byte> async_receive();

    // EasyDMA borrows RAM until the matching poll reports completion or error.
    // Do not modify TX or access RX while the transfer is pending.
    // Keep both buffers disjoint. Cancel any pending RX before releasing its storage.
    [[nodiscard]] Start start_send(std::span<const std::byte> data);
    void async_send(std::span<const std::byte> data);
    [[nodiscard]] bool poll_send();
    [[nodiscard]] Start start_receive(std::span<std::byte> data);
    [[nodiscard]] RxState poll_receive();
    void cancel_receive();
    void prepare_handoff();

private:
    base::FlatMemVisitDelegate<std::uint32_t> registers_;
    std::size_t tx_size_{};
    std::size_t rx_size_{};
    std::byte single_byte_{};
    bool single_pending_{};
    bool rx_error_{};
};
} // namespace bootflint::driver::uart
