#include "bootflint/driver/uart/nrf52840_uarte.hpp"
#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/byte_stream.hpp"
#include <aex/runtimes/check.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace bootflint::driver::uart {
static_assert(model::ByteStream<Nrf52840Uarte>);
static_assert(model::BootConsole<Nrf52840Uarte>);

namespace {
using bootflint::base::types::address_t;
constexpr address_t kStartRx = 0x000, kStopRx = 0x004, kStartTx = 0x008;
constexpr address_t kEndRx = 0x110, kEndTx = 0x120, kError = 0x124, kRxTimeout = 0x144;
constexpr address_t kErrorSource = 0x480, kEnable = 0x500;
constexpr address_t kTxPin = 0x50c, kRxPin = 0x514, kBaudRate = 0x524;
constexpr address_t kRxPtr = 0x534, kRxMax = 0x538, kRxAmount = 0x53c;
constexpr address_t kTxPtr = 0x544, kTxMax = 0x548, kTxAmount = 0x54c;
constexpr address_t kRamBegin = 0x20000000U, kRamEnd = 0x20040000U;

bool dma_buffer(std::span<const std::byte> data) {
    const auto kAddress = reinterpret_cast<address_t>(data.data());
    return !data.empty() && data.size() <= 0xffffU && kAddress >= kRamBegin && kAddress < kRamEnd &&
           data.size() <= kRamEnd - kAddress;
}

void dma_barrier() {
    asm volatile("dmb sy" ::: "memory");
}
} // namespace

Nrf52840Uarte::Nrf52840Uarte(address_t base_address, std::uint32_t tx_pin, std::uint32_t rx_pin)
    : registers_(base_address) {
    registers_.write(kEnable, 0);
    registers_.write(kTxPin, tx_pin);
    registers_.write(kRxPin, rx_pin);
    registers_.write(kBaudRate, 0x01d7e000U); // 115200 baud
    registers_.write(kEnable, 8U);
}

Nrf52840Uarte::Start Nrf52840Uarte::start_send(std::span<const std::byte> data) {
    if (tx_size_ != 0) {
        return Start::kBusy;
    }
    if (!dma_buffer(data)) {
        return Start::kInvalidBuffer;
    }
    tx_size_ = data.size();
    registers_.write(kEndTx, 0);
    registers_.write(kTxPtr, reinterpret_cast<address_t>(data.data()));
    registers_.write(kTxMax, tx_size_);
    dma_barrier();
    registers_.write(kStartTx, 1);
    return Start::kStarted;
}

void Nrf52840Uarte::async_send(std::span<const std::byte> data) {
    if (!data.empty()) {
        aex::safety::Check(start_send(data) == Start::kStarted, "Invalid or busy EasyDMA TX");
    }
}

bool Nrf52840Uarte::poll_send() {
    if (tx_size_ == 0) {
        return true;
    }
    if (registers_.read(kEndTx) == 0U) {
        return false;
    }
    dma_barrier();
    aex::safety::Check(registers_.read(kTxAmount) == tx_size_, "Short EasyDMA TX");
    tx_size_ = 0;
    return true;
}

void Nrf52840Uarte::send(std::span<const std::byte> data) {
    while (!poll_send()) {
    }
    // String literals can reside in flash, outside EasyDMA's address range.
    std::byte buffer[64];
    while (!data.empty()) {
        const auto kCount = data.size() < sizeof(buffer) ? data.size() : sizeof(buffer);
        for (std::size_t i = 0; i < kCount; ++i) {
            buffer[i] = data[i];
        }
        async_send({buffer, kCount});
        while (!poll_send()) {
        }
        data = data.subspan(kCount);
    }
}

void Nrf52840Uarte::send(std::string_view message) {
    send(std::as_bytes(std::span{message}));
}

Nrf52840Uarte::Start Nrf52840Uarte::start_receive(std::span<std::byte> data) {
    if (rx_size_ != 0) {
        return Start::kBusy;
    }
    if (!dma_buffer(data)) {
        return Start::kInvalidBuffer;
    }
    rx_size_ = data.size();
    rx_error_ = false;
    registers_.write(kErrorSource, 0xf);
    registers_.write(kError, 0);
    registers_.write(kRxTimeout, 0);
    registers_.write(kEndRx, 0);
    registers_.write(kRxPtr, reinterpret_cast<address_t>(data.data()));
    registers_.write(kRxMax, rx_size_);
    dma_barrier();
    registers_.write(kStartRx, 1);
    return Start::kStarted;
}

Nrf52840Uarte::RxState Nrf52840Uarte::poll_receive() {
    if (rx_size_ == 0) {
        return RxState::kIdle;
    }
    if (!rx_error_ && registers_.read(kError) != 0U) {
        rx_error_ = true;
        registers_.write(kStopRx, 1);
    }
    if (registers_.read(rx_error_ ? kRxTimeout : kEndRx) == 0U) {
        return RxState::kPending;
    }
    dma_barrier();
    const bool kCompleteTransfer = !rx_error_ && registers_.read(kRxAmount) == rx_size_;
    rx_size_ = 0;
    single_pending_ = false;
    return kCompleteTransfer ? RxState::kComplete : RxState::kError;
}

void Nrf52840Uarte::cancel_receive() {
    if (rx_size_ == 0) {
        return;
    }
    if (!rx_error_) {
        registers_.write(kStopRx, 1);
    }
    while (registers_.read(kRxTimeout) == 0U) {
    }
    dma_barrier();
    rx_size_ = 0;
    single_pending_ = false;
}

void Nrf52840Uarte::prepare_handoff() {
    cancel_receive();
    while (!poll_send()) {
    }
    registers_.write(kEnable, 0);
    dma_barrier();
}

std::optional<std::byte> Nrf52840Uarte::async_receive() {
    if (!single_pending_) {
        if (start_receive({&single_byte_, 1}) != Start::kStarted) {
            return std::nullopt;
        }
        single_pending_ = true;
    }
    if (poll_receive() == RxState::kComplete) {
        return single_byte_;
    }
    return std::nullopt;
}

std::optional<std::byte> Nrf52840Uarte::receive() {
    if (!single_pending_ && rx_size_ != 0) {
        return std::nullopt;
    }
    for (;;) {
        auto byte = async_receive();
        if (byte || !single_pending_) {
            return byte;
        }
    }
}
} // namespace bootflint::driver::uart
