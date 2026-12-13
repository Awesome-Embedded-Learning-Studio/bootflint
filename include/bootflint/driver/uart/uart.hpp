#pragma once

#include "bootflint/driver/base/memory_model.hpp"
#include "bootflint/driver/uart/uart.config.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace bootflint::driver::uart {
class EarlyUart {
public:
    static EarlyUart& instance();

    /**
     * @brief for early, we pool the uart for non-interruption drive
     *
     * @return are we ready to send next? or, is it busy yet?
     */
    [[nodiscard]] bool is_ready() const;

    template <std::size_t SendSize>
    void send(std::span<const std::byte, SendSize> data) {
        for (const auto keach : data) {
            send_each(keach); // Silly Iterate!
        }
    }

    void send(std::string_view message);

private:
    /**
     * @brief   Create the Uart Instance will let it
     *          run inits for preparing the uart controller
     *
     */
    EarlyUart();

    void send_each(std::byte each);

    // Visit Delegate of the UART
    base::FlatMemVisitDelegate<uint32_t> uart_visit_delegate_{config::kUartBase};
};
} // namespace bootflint::driver::uart
