#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/uart/nrf52840_uarte.hpp"
#include <aex/debug/source_location.hpp>
#include <aex/runtimes/check.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

[[noreturn]] void aex::host::AssertionFailed(const char* /*message*/,
                                             debug::SourceLocation /*location*/) noexcept {
    for (;;) {
    }
}

extern "C" void boot_strap_main() {
    using Uarte = bootflint::driver::uart::Nrf52840Uarte;
    using aex::safety::Check;
    Uarte uart{0x40002000U, 6, 8};
    std::byte buffer[4];
    Check(uart.start_send({}) == Uarte::Start::kInvalidBuffer);
    Check(uart.start_send(std::as_bytes(std::span{"flash"})) == Uarte::Start::kInvalidBuffer);
    Check(uart.start_receive(buffer) == Uarte::Start::kStarted);
    Check(uart.start_receive(buffer) == Uarte::Start::kBusy);
    Check(uart.poll_receive() == Uarte::RxState::kPending);
    uart.send("ready");
    auto state = Uarte::RxState::kPending;
    while (state == Uarte::RxState::kPending) {
        state = uart.poll_receive();
    }
    Check(state == Uarte::RxState::kComplete);
    uart.async_send(buffer);
    Check(uart.start_send(buffer) == Uarte::Start::kBusy);
    while (!uart.poll_send()) {
    }
    Check(!uart.async_receive());
    const auto kNext = uart.receive();
    Check(kNext && *kNext == std::byte{0x42});
    constexpr bootflint::base::types::address_t kRxReady = 0x40002108U;
    auto& ready = *reinterpret_cast<volatile std::uint32_t*>(kRxReady);
    ready = 0;
    Check(uart.start_receive(buffer) == Uarte::Start::kStarted);
    uart.send("cancel");
    while (ready == 0U) {
    }
    uart.cancel_receive();
    Check(uart.poll_receive() == Uarte::RxState::kIdle);
    Check(uart.start_receive(buffer) == Uarte::Start::kStarted);
    uart.send("done");
    uart.prepare_handoff();
}
