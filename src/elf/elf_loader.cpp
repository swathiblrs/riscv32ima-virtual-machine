// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-20
// Parses ELF32 headers and loads RISC-V PT_LOAD segments into machine RAM.
#include "elf/elf_loader.hpp"

#include "machine/machine.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace isa {

namespace {

constexpr std::size_t elf_header_size = 52;
constexpr std::uint16_t elf_type_executable = 2;
constexpr std::uint16_t elf_machine_riscv = 243;
constexpr std::uint32_t elf_version_current = 1;
constexpr std::uint32_t program_type_load = 1;
constexpr std::uint16_t program_header_size = 32;

struct ElfHeader {
    std::array<std::uint8_t, 16> ident{};
    std::uint16_t type{};
    std::uint16_t machine{};
    std::uint32_t version{};
    std::uint32_t entry{};
    std::uint32_t program_offset{};
    std::uint32_t section_offset{};
    std::uint32_t flags{};
    std::uint16_t header_size{};
    std::uint16_t program_entry_size{};
    std::uint16_t program_count{};
    std::uint16_t section_entry_size{};
    std::uint16_t section_count{};
    std::uint16_t section_name_index{};
};

struct ProgramHeader {
    std::uint32_t type{};
    std::uint32_t offset{};
    std::uint32_t virtual_address{};
    std::uint32_t physical_address{};
    std::uint32_t file_size{};
    std::uint32_t memory_size{};
    std::uint32_t flags{};
    std::uint32_t alignment{};
};

// Reject a byte range unless both its start and length fit inside the container.
void require_range(const std::size_t offset, const std::size_t length,
                   const std::size_t container_size, const std::string& description) {
    if (offset > container_size || length > container_size - offset) {
        throw ElfError(description + " is outside the file");
    }
}

// Decode a 16-bit value byte by byte so behavior never depends on host endian.
std::uint16_t read_u16(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    require_range(offset, 2, bytes.size(), "16-bit ELF field");
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1]) << 8U);
}

// Decode a 32-bit value byte by byte, avoiding alignment and aliasing hazards.
std::uint32_t read_u32(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    require_range(offset, 4, bytes.size(), "32-bit ELF field");
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3]) << 24U);
}

// Read the complete input once so every later seek can be bounds-checked safely.
std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw ElfError("cannot open ELF file: " + path.string());

    const std::streamoff end = input.tellg();
    if (end < 0) throw ElfError("cannot determine ELF file size: " + path.string());
    const auto unsigned_size = static_cast<std::uintmax_t>(end);
    if (unsigned_size > std::numeric_limits<std::size_t>::max() ||
        unsigned_size > static_cast<std::uintmax_t>(
                            std::numeric_limits<std::streamsize>::max())) {
        throw ElfError("ELF file is too large to read: " + path.string());
    }

    const auto size = static_cast<std::size_t>(unsigned_size);
    std::vector<std::uint8_t> bytes(size);
    input.seekg(0);
    if (size != 0) {
        input.read(reinterpret_cast<char*>(bytes.data()),
                   static_cast<std::streamsize>(size));
        if (!input) throw ElfError("cannot read complete ELF file: " + path.string());
    }
    return bytes;
}

// Parse every ELF32 header field at its specification-defined byte offset.
ElfHeader parse_header(const std::span<const std::uint8_t> bytes) {
    require_range(0, elf_header_size, bytes.size(), "ELF header");
    ElfHeader header;
    std::copy_n(bytes.begin(), header.ident.size(), header.ident.begin());
    header.type = read_u16(bytes, 16);
    header.machine = read_u16(bytes, 18);
    header.version = read_u32(bytes, 20);
    header.entry = read_u32(bytes, 24);
    header.program_offset = read_u32(bytes, 28);
    header.section_offset = read_u32(bytes, 32);
    header.flags = read_u32(bytes, 36);
    header.header_size = read_u16(bytes, 40);
    header.program_entry_size = read_u16(bytes, 42);
    header.program_count = read_u16(bytes, 44);
    header.section_entry_size = read_u16(bytes, 46);
    header.section_count = read_u16(bytes, 48);
    header.section_name_index = read_u16(bytes, 50);
    return header;
}

// Enforce the assignment's ELF32, little-endian, executable RISC-V contract.
void validate_header(const ElfHeader& header) {
    if (header.ident[0] != 0x7FU || header.ident[1] != 'E' ||
        header.ident[2] != 'L' || header.ident[3] != 'F') {
        throw ElfError("invalid ELF magic");
    }
    if (header.ident[4] != 1) throw ElfError("ELF file is not 32-bit");
    if (header.ident[5] != 1) throw ElfError("ELF file is not little-endian");
    if (header.ident[6] != 1 || header.version != elf_version_current) {
        throw ElfError("unsupported ELF version");
    }
    if (header.ident[7] != 0) throw ElfError("ELF OS ABI must be System V");
    if (header.type != elf_type_executable) throw ElfError("ELF file is not executable");
    if (header.machine != elf_machine_riscv) throw ElfError("ELF target is not RISC-V");
    if (header.header_size != elf_header_size) throw ElfError("ELF header size is not 52 bytes");
    if (header.program_entry_size != program_header_size) {
        throw ElfError("ELF program header size is not 32 bytes");
    }
}

// Parse all eight ELF32 program-header fields, including flags at offset 24.
ProgramHeader parse_program_header(const std::span<const std::uint8_t> bytes,
                                   const std::size_t offset) {
    require_range(offset, program_header_size, bytes.size(), "program header");
    return {
        read_u32(bytes, offset),
        read_u32(bytes, offset + 4),
        read_u32(bytes, offset + 8),
        read_u32(bytes, offset + 12),
        read_u32(bytes, offset + 16),
        read_u32(bytes, offset + 20),
        read_u32(bytes, offset + 24),
        read_u32(bytes, offset + 28),
    };
}

// Validate a loadable segment's source and destination before changing RAM.
void validate_segment(const ProgramHeader& segment,
                      const std::size_t file_size, const std::size_t memory_size) {
    if (segment.memory_size < segment.file_size) {
        throw ElfError("PT_LOAD p_memsz is smaller than p_filesz");
    }
    require_range(static_cast<std::size_t>(segment.offset),
                  static_cast<std::size_t>(segment.file_size), file_size,
                  "PT_LOAD file data");
    const auto address = static_cast<std::size_t>(segment.virtual_address);
    const auto length = static_cast<std::size_t>(segment.memory_size);
    if (address > memory_size || length > memory_size - address) {
        throw ElfError("PT_LOAD virtual-address range is outside machine RAM");
    }
}

}  // namespace

ElfLoadResult load_elf(const std::filesystem::path& path, Machine& machine) {
    const std::vector<std::uint8_t> file = read_file(path);
    const std::span<const std::uint8_t> bytes{file};
    const ElfHeader header = parse_header(bytes);
    validate_header(header);

    const auto table_offset = static_cast<std::size_t>(header.program_offset);
    const auto entry_size = static_cast<std::size_t>(header.program_entry_size);
    const auto entry_count = static_cast<std::size_t>(header.program_count);
    if (entry_count > (std::numeric_limits<std::size_t>::max() / entry_size)) {
        throw ElfError("ELF program header table size overflows");
    }
    require_range(table_offset, entry_count * entry_size, bytes.size(),
                  "program header table");

    // Validate every loadable segment first so malformed input cannot partly load.
    std::vector<ProgramHeader> loadable_segments;
    loadable_segments.reserve(entry_count);
    for (std::size_t index = 0; index < entry_count; ++index) {
        const ProgramHeader segment =
            parse_program_header(bytes, table_offset + index * entry_size);
        if (segment.type != program_type_load) continue;
        validate_segment(segment, bytes.size(), machine.memory_size());
        loadable_segments.push_back(segment);
    }

    // Apply PT_LOAD entries in program-table order and explicitly construct BSS.
    for (const ProgramHeader& segment : loadable_segments) {
        const auto destination_address =
            static_cast<std::size_t>(segment.virtual_address);
        const auto file_size = static_cast<std::size_t>(segment.file_size);
        const auto memory_size = static_cast<std::size_t>(segment.memory_size);
        auto destination = machine.memory(destination_address, memory_size);
        const auto source_offset = static_cast<std::size_t>(segment.offset);
        for (std::size_t index = 0; index < file_size; ++index) {
            destination[index] = static_cast<std::byte>(bytes[source_offset + index]);
        }
        std::fill(destination.begin() + static_cast<std::ptrdiff_t>(file_size),
                  destination.end(), std::byte{0});
    }

    // No HART may begin at e_entry until every loadable segment is complete.
    for (std::size_t index = 0; index < machine.hart_count(); ++index) {
        machine.hart(index).set_program_counter(header.entry);
    }
    return {header.entry, loadable_segments.size()};
}

}  // namespace isa
