#include "bootflint/driver/uart/uart.hpp"
#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/byte_stream.hpp"
#include "bootflint/driver/uart/uart.config.hpp"
#include <aex/runtimes/check.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace bootflint::driver::uart {
static_assert(model::ByteStream<EarlyUart>);

EarlyUart::EarlyUart(bootflint::base::types::address_t base_address)
    : uart_visit_delegate_(base_address) {
    uart_visit_delegate_.write(config::kUartControl, config::kTxEnable | config::kRxEnable);
}

bool EarlyUart::is_ready() const {
    return (uart_visit_delegate_.read(config::kUartState) & config::kTxFull) == 0;
}

void EarlyUart::send(std::string_view message) {
    send(std::as_bytes(std::span{message}));
}

void EarlyUart::async_send(std::span<const std::byte> data) {
    aex::safety::Check(pending_.empty(), "UART TX still busy");
    pending_ = data;
    (void)poll_send();
}

bool EarlyUart::poll_send() {
    if (!pending_.empty() && is_ready()) {
        uart_visit_delegate_.write(config::kUartData,
                                   std::to_integer<std::uint8_t>(pending_.front()));
        pending_ = pending_.subspan(1);
    }
    return pending_.empty();
}

void EarlyUart::prepare_handoff() {
    while (!poll_send() || !is_ready()) {
    }
    uart_visit_delegate_.write(config::kUartControl, config::kTxEnable);
}

std::optional<std::byte> EarlyUart::async_receive() {
    if ((uart_visit_delegate_.read(config::kUartState) & config::kRxFull) == 0) {
        return std::nullopt;
    }
    return static_cast<std::byte>(uart_visit_delegate_.read(config::kUartData) & 0xffU);
}

std::optional<std::byte> EarlyUart::receive() {
    for (;;) {
        (void)poll_send();
        if (auto data = async_receive()) {
            return data;
        }
    }
}

void EarlyUart::send_each(std::byte each) {
    while (!is_ready()) {
        ; // Busy Wait
    }
    uart_visit_delegate_.write(config::kUartData, static_cast<uint8_t>(each));
}
} // namespace bootflint::driver::uart
