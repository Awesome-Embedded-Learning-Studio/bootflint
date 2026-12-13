#include "recovery.hpp"
#include "bootflint/base/types/address.hpp"
#include "bootflint/driver/model/byte_stream.hpp"
#include "bootflint/driver/model/storage.hpp"
#include "bootflint/image/manifest.hpp"
#include "bootflint/platform.hpp"
#include "protocol/frame.hpp"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <utility>

namespace bootflint::boot {
namespace {
using base::types::address_t;
using protocol::Command;
using protocol::Request;
using protocol::Status;

// Present the uncommitted manifest to the same validator used at startup.
struct PendingManifest {
    std::span<std::byte, image::kManifestSize> bytes;
    [[nodiscard]] address_t size() const { return bytes.size(); }
    [[nodiscard]] driver::model::StorageResult read(address_t offset,
                                                    std::span<std::byte> out) const {
        if (!driver::model::in_bounds(size(), offset, out.size())) {
            return std::unexpected(driver::model::StorageError::kOutOfRange);
        }
        for (auto& byte : out) {
            byte = bytes[offset++];
        }
        return {};
    }
};

class Session {
public:
    using ReplayBuffer = std::byte[protocol::kMaxChunk + 4];
    Session(const platform::Machine& machine, PendingManifest& pending, ReplayBuffer& replay)
        : slot_(machine.application_partition()), metadata_(machine.metadata_partition()),
          loader_(machine.memory_layout()), pending_(pending), last_payload_(replay) {}

    protocol::Response handle(const Request& request) {
        auto status = request.status;
        if (status == Status::kOk) {
            status = dispatch(request);
        }
        return {
            .status = status,
            .next_offset = next_,
            .capacity = static_cast<std::uint32_t>(slot_.size()),
            .erase_size = static_cast<std::uint32_t>(slot_.erase_size()),
        };
    }

private:
    // Stop-and-wait: only the most recently accepted operation can be replayed.
    [[nodiscard]] bool matches_last(const Request& request) const {
        if (request.command != last_command_ || request.payload.size() != last_size_) {
            return false;
        }
        for (std::size_t i = 0; i < last_size_; ++i) {
            if (last_payload_[i] != request.payload[i]) {
                return false;
            }
        }
        return true;
    }

    Status dispatch(const Request& request) {
        if (request.command == Command::kInfo || request.command == Command::kEnter) {
            return request.payload.empty() ? Status::kOk : Status::kBadSize;
        }
        if (request.command == Command::kAbort) {
            if (!request.payload.empty()) {
                return Status::kBadSize;
            }
            active_ = false;
            next_ = 0;
            has_last_ = false;
            return Status::kOk;
        }
        if (request.command == Command::kBoot) {
            if (!request.payload.empty()) {
                return Status::kBadSize;
            }
            if (active_) {
                return Status::kBadState;
            }
            return loader_.validate(slot_, metadata_) ? Status::kOk : Status::kInvalidImage;
        }
        if (has_last_ && request.sequence == last_sequence_) {
            return matches_last(request) ? Status::kOk : Status::kBadSequence;
        }
        if (active_ && request.sequence != static_cast<std::uint16_t>(last_sequence_ + 1U)) {
            return Status::kBadSequence;
        }
        const auto kResult = transfer(request);
        if (kResult == Status::kOk) {
            has_last_ = true;
            last_sequence_ = request.sequence;
            last_command_ = request.command;
            last_size_ = request.payload.size();
            for (std::size_t i = 0; i < last_size_; ++i) {
                last_payload_[i] = request.payload[i];
            }
        }
        return kResult;
    }

    Status transfer(const Request& request) {
        switch (request.command) {
        case Command::kBegin:
            return active_ ? Status::kBadState : begin(request.payload);
        case Command::kWrite:
            return active_ ? write(request.payload) : Status::kBadState;
        case Command::kEnd:
            if (!active_ || next_ != size_) {
                return Status::kBadState;
            }
            if (!request.payload.empty()) {
                return Status::kBadSize;
            }
            if (!loader_.validate(slot_, pending_)) {
                return Status::kInvalidImage;
            }
            if (!metadata_.write(0, pending_.bytes)) {
                return Status::kStorageError;
            }
            active_ = false;
            return Status::kOk;
        default:
            return Status::kUnsupported;
        }
    }

    Status begin(std::span<const std::byte> header) {
        if (header.size() != image::kManifestSize) {
            return Status::kBadSize;
        }
        const auto kInfo = image::decode_manifest(header.first<image::kManifestSize>());
        if (!kInfo) {
            return Status::kBadManifest;
        }
        if (kInfo->size == 0 || kInfo->size > slot_.size()) {
            return Status::kBadSize;
        }
        const auto kBlock = slot_.erase_size();
        const auto kBlocks = 1U + ((kInfo->size - 1U) / kBlock);
        if (!metadata_.erase(0, metadata_.size()) || !slot_.erase(0, kBlocks * kBlock)) {
            return Status::kStorageError;
        }
        for (std::size_t i = 0; i < header.size(); ++i) {
            pending_.bytes[i] = header[i];
        }
        size_ = kInfo->size;
        next_ = 0;
        active_ = true;
        return Status::kOk;
    }

    Status write(std::span<const std::byte> payload) {
        if (payload.size() <= 4 || payload.size() > protocol::kMaxChunk + 4) {
            return Status::kBadSize;
        }
        if (protocol::read_offset(payload) != next_) {
            return Status::kBadOffset;
        }
        const auto kData = payload.subspan(4);
        if (kData.size() > size_ - next_) {
            return Status::kBadSize;
        }
        if (!slot_.write(next_, kData)) {
            return Status::kStorageError;
        }
        next_ += kData.size();
        return Status::kOk;
    }

    decltype(std::declval<const platform::Machine&>().application_partition()) slot_;
    decltype(std::declval<const platform::Machine&>().metadata_partition()) metadata_;
    platform::Loader loader_;
    PendingManifest& pending_;
    ReplayBuffer& last_payload_;
    std::size_t last_size_{};
    std::uint32_t next_{};
    std::uint32_t size_{};
    std::uint16_t last_sequence_{};
    Command last_command_{Command::kInfo};
    bool has_last_{};
    bool active_{};
};
} // namespace

bool update_requested() {
    driver::model::ByteStream auto& stream = platform::Machine::console();
    protocol::Decoder::Buffer input;
    protocol::Decoder decoder{input};
    const platform::Machine::BootWindow kWindow;
    // Neither noise nor a partial frame extends the deadline or touches storage.
    while (!kWindow.expired()) {
        const auto kByte = stream.async_receive();
        if (!kByte) {
            continue;
        }
        const auto kRequest = decoder.push(*kByte);
        if (kRequest && kRequest->status == Status::kOk && kRequest->command == Command::kEnter &&
            kRequest->payload.empty()) {
            std::byte buffer[protocol::kMaxReply];
            stream.send(protocol::encode(
                *kRequest,
                {.status = Status::kOk, .next_offset = 0, .capacity = 0, .erase_size = 0}, buffer));
            return true;
        }
    }
    return false;
}

void receive_update(const platform::Machine& machine) {
    driver::model::ByteStream auto& stream = platform::Machine::console();
    // Scratch space is filled before use; no libc zero-fill is needed.
    std::byte header[image::kManifestSize];
    PendingManifest pending{.bytes = header};
    Session::ReplayBuffer replay;
    protocol::Decoder::Buffer input;
    Session session{machine, pending, replay};
    protocol::Decoder decoder{input};
    std::byte buffer[protocol::kMaxReply];
    for (;;) {
        const auto kByte = stream.receive();
        if (!kByte) {
            continue;
        }
        const auto kRequest = decoder.push(*kByte);
        if (!kRequest) {
            continue;
        }
        const auto kReply = session.handle(*kRequest);
        stream.send(protocol::encode(*kRequest, kReply, buffer));
        if (kRequest->command == Command::kBoot && kReply.status == Status::kOk) {
            return;
        }
    }
}
} // namespace bootflint::boot
