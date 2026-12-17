#include "bootflint/base/utils/detail/format.hpp"
#include "bootflint/machine/mps2-an385/mps2-an385.hpp"
#include <aex/debug/source_location.hpp>
#include <aex/hosts/host_bindings.hpp>
#include <string_view>

namespace aex::host {

/**
 * @brief Reports a failed assertion through the consuming platform.
 *
 * The application, BSP, or platform adapter must provide exactly one definition
 * when this function is referenced. aex provides no default implementation.
 * The implementation must not return or throw. It can terminate the process,
 * reset the target, or halt execution according to platform policy.
 *
 * @param[in] k_message Failure message. May be null.
 * @param[in] location Source location captured at the call site.
 *
 * @since 0.1.0
 */
[[noreturn]] void AssertionFailed(const char* k_message, debug::SourceLocation location) noexcept {
    // The caller may have built k_message in the shared format buffer.
    char dump_message[256];
    const char* file = location.file_name();
    const auto* file_name = ((*file) != '\0') ? file : "<unknown>";

    const auto* message =
        (k_message != nullptr) && ((*k_message) != '\0') ? k_message : "Assertion failed";

    const auto kWritten = bootflint::base::format_detail::vformat_to_buf(
        dump_message, sizeof(dump_message), "[Fatal: %s:%u]: %s", file_name,
        static_cast<unsigned>(location.line()), message);

    auto& uart = bootflint::machine::MPS2_AN385::console();
    uart.send(std::string_view{dump_message, kWritten});
    uart.send("\r\n");

    for (;;) {
        ; // Dead
    }
}

} // namespace aex::host
