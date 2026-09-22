// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-20
// Declares the validated 32-bit little-endian RISC-V ELF program loader.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>

namespace isa {

class Machine;

// Report a malformed, unsupported, truncated, or out-of-range ELF input.
class ElfError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct ElfLoadResult {
    std::uint32_t entry_point{};
    std::size_t loaded_segments{};
};

// Validate and load every PT_LOAD segment, then initialize each HART's PC.
[[nodiscard]] ElfLoadResult load_elf(
    const std::filesystem::path& path, Machine& machine);

}  // namespace isa
