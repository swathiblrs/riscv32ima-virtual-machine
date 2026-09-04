// Swathi BS, 2026-09-03
// SV32 address translation and an optional per-HART translation lookaside buffer.
#pragma once
#include "config/config.hpp"
#include "machine/machine.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace isa {
enum class AccessType : std::uint8_t { fetch, load, store };

class Tlb {
public:
    Tlb(std::size_t slots, EvictionPolicy policy);
    [[nodiscard]] std::optional<std::uint64_t> lookup(std::uint32_t address, AccessType access);
    void insert(std::uint32_t virtual_address, std::uint64_t physical_page,
                std::uint8_t leaf_level, std::uint8_t permissions);
    void sfence(std::optional<std::uint32_t> virtual_address = std::nullopt);
private:
    struct Entry {
        std::uint32_t virtual_page{}; std::uint64_t physical_page{};
        std::uint64_t age{}; std::uint64_t hits{}; std::uint8_t level{};
        std::uint8_t permissions{}; bool valid{};
    };
    std::vector<Entry> entries_;
    EvictionPolicy policy_;
    std::uint64_t clock_{};
};

class Mmu {
public:
    Mmu(Machine& machine, Hart& hart, std::size_t tlb_slots,
        EvictionPolicy policy, bool enabled);
    [[nodiscard]] std::uint64_t translate(std::uint32_t address, AccessType access);
    void sfence_vma(std::optional<std::uint32_t> address = std::nullopt);
private:
    [[noreturn]] void fault(AccessType access, const char* message);
    Machine& machine_;
    Hart& hart_;
    Tlb tlb_;
    bool enabled_;
};
}  // namespace isa
