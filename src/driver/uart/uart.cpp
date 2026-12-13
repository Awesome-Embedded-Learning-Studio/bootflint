#include "bootflint/driver/uart/uart.hpp"
#include "bootflint/driver/base/memory_model.hpp"
#include <cstddef>
#include <span>

namespace bootflint::driver::uart {
EarlyUart::EarlyUart() {
    uart_visit_delegate_.write(config::kUartControl, 1);
}

EarlyUart& EarlyUart::instance() {
    static EarlyUart uart;
    return uart;
}

bool EarlyUart::is_ready() const {
    auto const kCurrentState = uart_visit_delegate_.read(config::kUartState) & 1U;
    return kCurrentState == 0U;
}

void EarlyUart::send(std::string_view message) {
    send(std::as_bytes(std::span{message}));
}

void EarlyUart::send_each(std::byte each) {
    while (!is_ready()) {
        ; // Busy Wait
    }
    uart_visit_delegate_.write(config::kUartData, static_cast<uint8_t>(each));
}

} // namespace bootflint::driver::uart
