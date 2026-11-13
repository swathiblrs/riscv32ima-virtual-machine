// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// SV32 address translation and an optional per-HART translation lookaside buffer.
#pragma once
#include "config/config.hpp"
#include "machine/machine.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <functional>
#include <vector>

namespace isa {
enum class AccessType : std::uint8_t { fetch, load, store };

class Tlb {
public:
    // Allocate the configured number of translation slots.
    Tlb(std::size_t slots, EvictionPolicy policy);
    // Look up a permitted mapping and update replacement metadata.
    [[nodiscard]] std::optional<std::uint64_t> lookup(
        std::uint32_t address, AccessType access, std::uint16_t asid);
    // Install a 4 KiB or 4 MiB leaf translation.
    void insert(std::uint32_t virtual_address, std::uint64_t physical_page,
                std::uint8_t leaf_level, std::uint8_t permissions,
                std::uint16_t asid);
    // Invalidate all entries or only entries matching one virtual address.
    void sfence(std::optional<std::uint32_t> virtual_address = std::nullopt,
                std::optional<std::uint16_t> asid = std::nullopt);
private:
    struct Entry {
        std::uint32_t virtual_page{}; std::uint64_t physical_page{};
        std::uint64_t age{}; std::uint64_t hits{}; std::uint8_t level{};
        std::uint8_t permissions{}; std::uint16_t asid{}; bool valid{};
    };
    std::vector<Entry> entries_;
    EvictionPolicy policy_;
    std::uint64_t clock_{};
};

class Mmu {
public:
    // Bind one HART's SATP and TLB to shared physical machine memory.
    Mmu(Machine& machine, Hart& hart, std::size_t tlb_slots,
        EvictionPolicy policy, bool enabled);
    using PteReader = std::function<std::uint32_t(std::uint64_t)>;
    // Return a physical address using BARE mode, a TLB hit, or an SV32 walk.
    [[nodiscard]] std::uint64_t translate(std::uint32_t address, AccessType access,
                                          HartStatus* deferred_fault = nullptr, std::size_t* walk_cycles = nullptr,
                                          const PteReader& read_pte = {});
    // Implement SFENCE.VMA; a disabled MMU makes it a no-op.
    void sfence_vma(std::optional<std::uint32_t> address = std::nullopt,
                    std::optional<std::uint16_t> asid = std::nullopt);
private:
    // Park the bound HART with an access-specific page-fault reason.
    [[noreturn]] void fault(AccessType access, const char* message, HartStatus* deferred_fault);
    Machine& machine_;
    Hart& hart_;
    Tlb tlb_;
    bool enabled_;
    std::uint64_t satp_generation_{};
};
}  // namespace isa
