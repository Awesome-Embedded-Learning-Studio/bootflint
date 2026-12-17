#include "bootflint/driver/uart/uart.hpp"
#include <aex/debug/source_location.hpp>
#include <aex/runtimes/check.hpp>
#include <cstddef>

[[noreturn]] void aex::host::AssertionFailed(const char* /*message*/,
                                             debug::SourceLocation /*location*/) noexcept {
    for (;;) {
    }
}

extern "C" void boot_strap_main() {
    bootflint::driver::uart::EarlyUart uart{0x40004000U};
    aex::safety::Check(!uart.async_receive());
    uart.send("ready");
    std::byte buffer[4];
    for (auto& byte : buffer) {
        const auto kReceived = uart.receive();
        if (!kReceived) {
            return;
        }
        byte = *kReceived;
    }
    uart.async_send(buffer);
    while (!uart.poll_send()) {
    }
    uart.send("done");
}
