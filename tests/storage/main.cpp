#include "bootflint/base/types/address.hpp"
#include "bootflint/base/utils/byte_cursor.hpp"
#include "bootflint/base/utils/endian.hpp"
#include "bootflint/driver/flash/ram_flash.hpp"
#include "bootflint/driver/model/storage.hpp"
#include "bootflint/image/manifest.hpp"
#include "bootflint/platform.hpp"
#include "bootflint/secure/checksum/crc32.hpp"
#include "bootflint/storage/partition.hpp"
#include <aex/runtimes/check.hpp>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>
#include <type_traits>

namespace {
using aex::safety::Check;
using bootflint::base::types::address_t;
using bootflint::driver::flash::RamFlash;
using bootflint::driver::model::StorageError;
using bootflint::image::Manifest;
using bootflint::platform::Machine;
using Partition = bootflint::storage::Partition<RamFlash>;
static_assert(bootflint::driver::model::FlashDevice<Partition>);
static_assert(!std::is_default_constructible_v<Manifest>);
static_assert(!std::is_aggregate_v<Manifest>);
constexpr auto kOutOfRange = std::unexpected(StorageError::kOutOfRange);
constexpr auto kMisaligned = std::unexpected(StorageError::kMisaligned);
constexpr auto kMaxOffset = std::numeric_limits<address_t>::max();

static_assert(!bootflint::base::endian::WireInteger<bool>);
static_assert(!bootflint::base::endian::WireInteger<std::int32_t>);

constexpr bool check_endian() {
    namespace endian = bootflint::base::endian;
    std::byte bytes[9]{};
    const auto kField = std::span{bytes}.subspan<1>();
    constexpr std::uint64_t kValue = 0x80ff123456789abcULL;
    endian::write<std::uint64_t, std::endian::big>(kField, kValue);
    return bytes[0] == std::byte{} && endian::read<std::uint16_t>(kField.first<2>()) == 0xff80U &&
           endian::read<std::uint32_t>(kField.last<4>()) == 0xbc9a7856U &&
           endian::read<std::uint64_t, std::endian::big>(kField) == kValue;
}
static_assert(check_endian());

constexpr bool check_cursors() {
    std::byte bytes[3]{};
    bootflint::base::ByteWriter writer{bytes};
    if (!writer.write(std::uint8_t{7}) || writer.write(std::uint8_t{9}, std::uint16_t{1}) ||
        writer.written().size() != 1 || bytes[1] != std::byte{} ||
        !writer.write(std::uint16_t{0xff80}) || writer.write(std::uint8_t{1})) {
        return false;
    }
    bootflint::base::ByteReader<std::endian::big> reader{writer.written()};
    std::uint8_t tag{};
    std::uint16_t value{};
    if (reader.read(tag, value, tag) || tag != 0 || value != 0 || reader.remaining().size() != 3) {
        return false;
    }
    return reader.read(tag, value) && tag == 7 && value == 0x80ffU && reader.remaining().empty() &&
           !reader.read(tag) && tag == 7;
}
static_assert(check_cursors());

void check_crc32() {
    constexpr char kInput[] = "123456789";
    const auto kBytes = std::as_bytes(std::span{kInput}.first<9>());
    Check(bootflint::secure::crc32({}) == 0);
    Check(bootflint::secure::crc32(kBytes) == 0xcbf43926U);
    for (std::size_t split = 0; split <= kBytes.size(); ++split) {
        bootflint::secure::Crc32 crc;
        crc.update(kBytes.first(split));
        crc.update(kBytes.subspan(split));
        Check(crc.value() == 0xcbf43926U);
    }
}

void check_partition() {
    static std::byte memory[32]{};
    RamFlash flash{memory, 8};
    Check(Partition::create(flash, 8, 0) == kOutOfRange);
    Check(Partition::create(flash, 24, 16) == kOutOfRange);
    Check(Partition::create(flash, kMaxOffset, 8) == kOutOfRange);
    Check(Partition::create(flash, 1, 8) == kMisaligned);
    Check(Partition::create(flash, 8, 9) == kMisaligned);
    auto partition = Partition::create(flash, 8, 16);
    Check(partition.has_value());
    Check(partition->erase(0, 16).has_value());
    Check(memory[7] == std::byte{0} && memory[24] == std::byte{0});
    for (const auto kByte : std::span{memory}.subspan(8, 16)) {
        Check(kByte == std::byte{0xff});
    }
    std::byte data[]{std::byte{0x12}, std::byte{0x34}};
    Check(partition->write(15, data) == kOutOfRange);
    Check(partition->read(15, data) == kOutOfRange);
    Check(partition->erase(8, 16) == kOutOfRange);
    Check(partition->write(14, data).has_value());
    Check(memory[22] == data[0] && memory[23] == data[1]);
    Check(partition->read(0, memory) == kOutOfRange);
    Check(partition->read(0, std::span{memory}.first(1)) ==
          std::unexpected(StorageError::kOverlappingBuffer));
    Check(flash.erase(0, std::numeric_limits<std::size_t>::max()) == kOutOfRange);
    Check(flash.read(kMaxOffset, data) == kOutOfRange);
    Check(flash.write(kMaxOffset, data) == kOutOfRange);
    Check(memory[7] == std::byte{0} && memory[24] == std::byte{0});
}

void check_flash(Partition& slot) {
    const auto kBlock = slot.erase_size();
    Check(slot.erase(1, kBlock) == kMisaligned);
    Check(slot.erase(0, kBlock - 1) == kMisaligned);
    Check(slot.erase(0, kBlock).has_value());
    std::byte bytes[2];
    Check(slot.read(0, bytes).has_value());
    Check(bytes[0] == std::byte{0xff} && bytes[1] == std::byte{0xff});
    const std::byte kFirst[]{std::byte{0xf0}, std::byte{0x00}};
    const std::byte kForbidden[]{std::byte{0}, std::byte{1}};
    Check(slot.write(0, kFirst).has_value());
    Check(slot.write(0, kForbidden) == std::unexpected(StorageError::kNeedsErase));
    Check(slot.read(0, bytes).has_value());
    Check(bytes[0] == kFirst[0] && bytes[1] == kFirst[1]);
    const std::byte kSecond[]{std::byte{0x80}, std::byte{0}};
    Check(slot.write(0, kSecond).has_value());
    Check(slot.read(0, bytes).has_value());
    Check(bytes[0] == kSecond[0] && bytes[1] == kSecond[1]);
    Check(slot.write(slot.size(), {}).has_value());
    Check(slot.write(slot.size() - 1, kFirst) == kOutOfRange);
    Check(slot.erase(slot.size(), kBlock) == kOutOfRange);
    // Wrapping the offset back into the bootloader must fail before translation.
    Check(slot.write(kMaxOffset, kFirst) == kOutOfRange);
    Check(slot.erase(0U - kBlock, kBlock) == kOutOfRange);
}

void install(Partition& slot, Partition& metadata) {
    constexpr address_t kStage = 0x20001000U;
    const auto kSize = *reinterpret_cast<const volatile std::uint32_t*>(kStage);
    Check(kSize >= 8 && kSize <= 0x8000);
    const std::span<const std::byte> kImage{
        reinterpret_cast<const std::byte*>(kStage + sizeof(kSize)), kSize};
    const auto kBlock = slot.erase_size();
    const auto kBlocks = 1U + ((kSize - 1U) / kBlock);
    Check(metadata.erase(0, metadata.size()).has_value());
    Check(slot.erase(0, kBlocks * kBlock).has_value());
    Check(slot.write(0, kImage).has_value());
    std::byte buffer[64];
    for (address_t offset = 0; offset < kSize;) {
        const auto kRemaining = kSize - offset;
        const auto kCount = kRemaining < sizeof(buffer) ? kRemaining : sizeof(buffer);
        Check(slot.read(offset, std::span{buffer}.first(kCount)).has_value());
        for (std::size_t i = 0; i < kCount; ++i) {
            Check(buffer[i] == kImage[offset + i]);
        }
        offset += kCount;
    }
    const std::span<const std::byte> kManifest{
        reinterpret_cast<const std::byte*>(kStage + sizeof(kSize) + kSize), Manifest::kEncodedSize};
    const auto kParsed = Manifest::parse(kManifest);
    Check(kParsed.has_value());
    Check(kParsed->size() == kSize);
    Check(kParsed->crc32() == bootflint::secure::crc32(kImage));
    Check(Manifest::parse(kManifest.first<Manifest::kEncodedSize - 1>()) ==
          std::unexpected(Manifest::Error::kInvalidLength));
    Check(metadata.write(0, kManifest).has_value());
}
} // namespace

extern "C" void boot_strap_main() {
    const Machine kMachine;
    auto& uart = Machine::console();
    auto slot = kMachine.application_partition();
    check_crc32();
    check_partition();
    uart.send("Partition checks passed\r\n");
    check_flash(slot);
    uart.send("Flash checks passed\r\n");
    auto metadata = kMachine.metadata_partition();
    install(slot, metadata);
    const bootflint::platform::Loader kLoader{kMachine.memory_layout()};
    Check(kLoader.validate(slot, metadata).has_value());
    uart.send("Application verified\r\n");
    uart.prepare_handoff();
    kLoader.boot();
}
