#pragma once

#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/base/memory_model.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace bootflint::driver::uart {
class EarlyUart {
public:
    explicit EarlyUart(bootflint::base::types::address_t base_address);
    EarlyUart(const EarlyUart&) = delete;
    EarlyUart& operator=(const EarlyUart&) = delete;

    /**
     * @brief for early, we pool the uart for non-interruption drive
     *
     * @return are we ready to send next? or, is it busy yet?
     */
    [[nodiscard]] bool is_ready() const;

    template <std::size_t SendSize>
    void send(std::span<const std::byte, SendSize> data) {
        while (!poll_send()) {
        }
        for (const auto kEach : data) {
            send_each(kEach); // Silly Iterate!
        }
    }

    void send(std::string_view message);

    // Keep the buffer alive and unchanged until poll_send() returns true.
    void async_send(std::span<const std::byte> data);
    [[nodiscard]] bool poll_send();
    void prepare_handoff();
    [[nodiscard]] std::optional<std::byte> receive();
    [[nodiscard]] std::optional<std::byte> async_receive();

private:
    void send_each(std::byte each);

    // Visit Delegate of the UART
    base::FlatMemVisitDelegate<uint32_t> uart_visit_delegate_;
    std::span<const std::byte> pending_;
};
} // namespace bootflint::driver::uart
