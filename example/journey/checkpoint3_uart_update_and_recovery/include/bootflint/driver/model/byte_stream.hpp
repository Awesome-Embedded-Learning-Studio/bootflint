#pragma once

#include <concepts>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace bootflint::driver::model {

/**
 * @brief A Byte Writer that can send bytes to the target devices
 *
 * @tparam T
 */
template <typename T>
concept ByteWriter = requires(T& device, std::span<const std::byte> data) {
    { device.send(data) } -> std::same_as<void>;       // Sync Send
    { device.async_send(data) } -> std::same_as<void>; // Async Send
    { device.poll_send() } -> std::same_as<bool>;
};

template <typename T>
concept ByteReader = requires(T& device) {
    { device.receive() } -> std::same_as<std::optional<std::byte>>;       // Sync Receive
    { device.async_receive() } -> std::same_as<std::optional<std::byte>>; // Async Receive
};

template <typename T>
concept ByteStream = ByteReader<T> && ByteWriter<T>; // Composed The Concept

template <typename T>
concept BootConsole = ByteWriter<T> && requires(T& device, std::string_view message) {
    { device.send(message) } -> std::same_as<void>;
    { device.prepare_handoff() } -> std::same_as<void>;
};

} // namespace bootflint::driver::model
