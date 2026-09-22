// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-20
// Verifies ELF32 validation, PT_LOAD copying, BSS zero-fill, and entry PC setup.
#include "elf/elf_loader.hpp"

#include "machine/machine.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace {

// Store one little-endian 16-bit test field without host-endian assumptions.
void put_u16(std::vector<std::uint8_t>& bytes, const std::size_t offset,
             const std::uint16_t value) {
    bytes.at(offset) = static_cast<std::uint8_t>(value);
    bytes.at(offset + 1) = static_cast<std::uint8_t>(value >> 8U);
}

// Store one little-endian 32-bit test field at an exact ELF field offset.
void put_u32(std::vector<std::uint8_t>& bytes, const std::size_t offset,
             const std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.at(offset + shift / 8U) =
            static_cast<std::uint8_t>(value >> shift);
    }
}

// Construct two loadable segments separated by one ignored program header.
std::vector<std::uint8_t> valid_elf() {
    std::vector<std::uint8_t> bytes(0x112, 0);
    bytes[0] = 0x7F;
    bytes[1] = 'E';
    bytes[2] = 'L';
    bytes[3] = 'F';
    bytes[4] = 1;  // ELFCLASS32.
    bytes[5] = 1;  // ELFDATA2LSB.
    bytes[6] = 1;  // Current identification version.
    put_u16(bytes, 16, 2);    // ET_EXEC.
    put_u16(bytes, 18, 243);  // EM_RISCV.
    put_u32(bytes, 20, 1);
    put_u32(bytes, 24, 0x20);
    put_u32(bytes, 28, 52);
    put_u16(bytes, 40, 52);
    put_u16(bytes, 42, 32);
    put_u16(bytes, 44, 3);

    put_u32(bytes, 52, 1);       // First PT_LOAD.
    put_u32(bytes, 56, 0x100);
    put_u32(bytes, 60, 0x20);
    put_u32(bytes, 68, 3);
    put_u32(bytes, 72, 6);
    put_u32(bytes, 76, 5);
    put_u32(bytes, 80, 0x1000);

    put_u32(bytes, 84, 0);       // Ignored PT_NULL entry.

    put_u32(bytes, 116, 1);      // Second PT_LOAD.
    put_u32(bytes, 120, 0x110);
    put_u32(bytes, 124, 0x40);
    put_u32(bytes, 132, 2);
    put_u32(bytes, 136, 2);
    put_u32(bytes, 140, 6);
    put_u32(bytes, 144, 0x1000);

    bytes[0x100] = 0x11;
    bytes[0x101] = 0x22;
    bytes[0x102] = 0x33;
    bytes[0x110] = 0xAA;
    bytes[0x111] = 0xBB;
    return bytes;
}

// Write a disposable binary used by one loader invocation.
void write_file(const std::filesystem::path& path,
                const std::vector<std::uint8_t>& bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    assert(output);
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    assert(output);
}

// Confirm malformed input produces ElfError rather than a crash or partial load.
void expect_error(const std::filesystem::path& path,
                  const std::vector<std::uint8_t>& bytes,
                  const std::size_t memory_size = 128) {
    write_file(path, bytes);
    isa::Machine machine(memory_size, 1);
    bool rejected = false;
    try {
        static_cast<void>(isa::load_elf(path, machine));
    } catch (const isa::ElfError&) {
        rejected = true;
    }
    assert(rejected);
}

}  // namespace

int main() {
    const auto path = std::filesystem::temp_directory_path() / "isa-elf-test.bin";

    std::vector<std::uint8_t> bytes = valid_elf();
    write_file(path, bytes);
    isa::Machine machine(128, 2);
    auto bss_region = machine.memory(0x20, 6);
    std::fill(bss_region.begin(), bss_region.end(), std::byte{0xCC});
    const isa::ElfLoadResult result = isa::load_elf(path, machine);
    assert(result.entry_point == 0x20);
    assert(result.loaded_segments == 2);
    assert(machine.hart(0).program_counter() == 0x20);
    assert(machine.hart(1).program_counter() == 0x20);
    assert(machine.memory(0x20, 1).front() == std::byte{0x11});
    assert(machine.memory(0x21, 1).front() == std::byte{0x22});
    assert(machine.memory(0x22, 1).front() == std::byte{0x33});
    assert(machine.memory(0x23, 1).front() == std::byte{0});
    assert(machine.memory(0x24, 1).front() == std::byte{0});
    assert(machine.memory(0x25, 1).front() == std::byte{0});
    assert(machine.memory(0x40, 1).front() == std::byte{0xAA});
    assert(machine.memory(0x41, 1).front() == std::byte{0xBB});

    bytes = valid_elf();
    bytes[0] = 0;
    expect_error(path, bytes);
    bytes = valid_elf();
    bytes[4] = 2;
    expect_error(path, bytes);
    bytes = valid_elf();
    bytes[5] = 2;
    expect_error(path, bytes);
    bytes = valid_elf();
    put_u16(bytes, 16, 1);
    expect_error(path, bytes);
    bytes = valid_elf();
    put_u16(bytes, 18, 62);
    expect_error(path, bytes);

    bytes = valid_elf();
    bytes.resize(40);
    expect_error(path, bytes);
    bytes = valid_elf();
    put_u32(bytes, 28, 0x108);
    expect_error(path, bytes);
    bytes = valid_elf();
    put_u32(bytes, 72, 2);
    expect_error(path, bytes);
    bytes = valid_elf();
    put_u32(bytes, 56, 0x111);
    put_u32(bytes, 68, 4);
    put_u32(bytes, 72, 4);
    expect_error(path, bytes);

    // A bad later segment must not load an earlier segment or change the PC.
    bytes = valid_elf();
    write_file(path, bytes);
    isa::Machine small_machine(64, 1);
    small_machine.hart(0).set_program_counter(0x0C);
    small_machine.memory(0x20, 1).front() = std::byte{0xEE};
    bool rejected = false;
    try {
        static_cast<void>(isa::load_elf(path, small_machine));
    } catch (const isa::ElfError&) {
        rejected = true;
    }
    assert(rejected);
    assert(small_machine.hart(0).program_counter() == 0x0C);
    assert(small_machine.memory(0x20, 1).front() == std::byte{0xEE});

    std::filesystem::remove(path);
}
