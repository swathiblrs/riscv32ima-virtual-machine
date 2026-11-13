// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Performs the two-level SV32 walk and parks a HART on translation failure.
#include "machine/mmu.hpp"
#include <algorithm>
#include <stdexcept>

namespace isa {
namespace {
// Map fetch/load/store access types to the PTE X/R/W flag positions.
bool permitted(const std::uint8_t flags, const AccessType access) {
    const std::uint8_t bit = access == AccessType::fetch ? 3U : access == AccessType::load ? 1U : 2U;  // X/R/W.
    return (flags & static_cast<std::uint8_t>(1U << bit)) != 0;
}
}

// A zero-sized vector intentionally represents a disabled TLB.
Tlb::Tlb(const std::size_t slots, const EvictionPolicy policy)
    : entries_(slots), policy_(policy) {}

// Match the virtual page at the stored leaf size and reconstruct its offset.
std::optional<std::uint64_t> Tlb::lookup(const std::uint32_t address,
                                         const AccessType access,
                                         const std::uint16_t asid) {
    ++clock_;
    for (Entry& entry : entries_) {
        const unsigned offset_bits = entry.level == 1 ? 22U : 12U;  // 4 MiB or 4 KiB leaf.
        if (entry.valid && entry.asid == asid &&
            entry.virtual_page == (address >> offset_bits) &&
            permitted(entry.permissions, access)) {
            entry.age = clock_; ++entry.hits;
            const std::uint64_t mask = (UINT64_C(1) << offset_bits) - 1U;
            return (entry.physical_page << offset_bits) | (address & mask);
        }
    }
    return std::nullopt;
}

// Reuse invalid entries before selecting an LFU or age-based victim.
void Tlb::insert(const std::uint32_t va, const std::uint64_t ppn,
                 const std::uint8_t level, const std::uint8_t permissions,
                 const std::uint16_t asid) {
    if (entries_.empty()) return;  // -tlb 0 is the required bypass path.
    auto victim = std::find_if(entries_.begin(), entries_.end(), [](const Entry& e) { return !e.valid; });
    if (victim == entries_.end()) {
        victim = std::min_element(entries_.begin(), entries_.end(), [this](const Entry& a, const Entry& b) {
            return policy_ == EvictionPolicy::lfu ? a.hits < b.hits : a.age < b.age;
        });
    }
    const unsigned bits = level == 1 ? 22U : 12U;
    *victim = {va >> bits, ppn, ++clock_, 0, level, permissions, asid, true};
}

// SFENCE.VMA supports both global and address-selective invalidation.
void Tlb::sfence(const std::optional<std::uint32_t> address,
                 const std::optional<std::uint16_t> asid) {
    for (Entry& entry : entries_) {
        const bool address_matches = !address ||
            entry.virtual_page == (*address >> (entry.level == 1 ? 22U : 12U));
        const bool asid_matches = !asid || entry.asid == *asid;
        if (address_matches && asid_matches) entry.valid = false;  // Covers all four operand forms.
    }
}

// Keep translation state per HART while sharing the physical machine allocation.
Mmu::Mmu(Machine& machine, Hart& hart, const std::size_t slots,
         const EvictionPolicy policy, const bool enabled)
    : machine_(machine), hart_(hart), tlb_(slots, policy), enabled_(enabled) {}

// Translation faults park the HART with an access-specific status before unwinding.
[[noreturn]] void Mmu::fault(const AccessType access, const char* message,
                             HartStatus* deferred_fault) {
    const auto reason = access == AccessType::fetch ? HartStatus::instruction_page_fault
               : access == AccessType::load ? HartStatus::load_page_fault
                                            : HartStatus::store_page_fault;
    if (deferred_fault) *deferred_fault = reason;
    else hart_.park(reason);
    throw std::runtime_error(message);
}

// Walk VPN[1] then VPN[0], stopping at a permitted leaf and caching the mapping.
std::uint64_t Mmu::translate(const std::uint32_t address, const AccessType access,
                             HartStatus* deferred_fault, std::size_t* walk_cycles,
                             const PteReader& read_pte) {
    const auto generation = hart_.address_space_generation();
    if (generation != satp_generation_) {
        tlb_.sfence();
        satp_generation_ = generation;
    }
    const std::uint32_t satp = hart_.read_csr(Csr::satp);  // MODE occupies bit 31.
    if (!enabled_ || (satp >> 31U) == 0) return address;  // BARE mode is identity mapping.
    const auto asid = static_cast<std::uint16_t>((satp >> 22U) & 0x1FFU);
    if (const auto hit = tlb_.lookup(address, access, asid)) return *hit;

    std::uint64_t table = static_cast<std::uint64_t>(satp & 0x003FFFFFU) << 12U;  // Root PPN.
    for (int level = 1; level >= 0; --level) {
        if (walk_cycles) ++*walk_cycles;
        const unsigned shift = level == 1 ? 22U : 12U;
        const std::uint32_t vpn = (address >> shift) & 0x3FFU;  // Ten bits per SV32 level.
        const std::uint64_t pte_address = table + static_cast<std::uint64_t>(vpn) * 4U;
        if (pte_address > machine_.memory_size() || machine_.memory_size() - pte_address < 4U)
            fault(access, "page-table access is outside RAM", deferred_fault);
        std::uint32_t pte{};
        if (read_pte) {
            pte = read_pte(pte_address);
        } else {
            const auto bytes = machine_.memory(static_cast<std::size_t>(pte_address), 4);
            for (unsigned i = 0; i < 4; ++i)
                pte |= std::to_integer<std::uint32_t>(bytes[i]) << (8U * i);
        }
        const std::uint8_t flags = static_cast<std::uint8_t>(pte & 0xFFU);  // V/R/W/X/U/G/A/D.
        if ((flags & 1U) == 0 || (flags & 6U) == 4U) fault(access, "invalid page-table entry", deferred_fault);
        if ((flags & 0x0EU) != 0) {
            if (!permitted(flags, access)) fault(access, "page permission denied", deferred_fault);
            if (level == 1 && (pte & 0x000ffc00U) != 0)
                fault(access, "misaligned SV32 superpage", deferred_fault);
            const std::uint64_t ppn = level == 1 ? (pte >> 20U) : (pte >> 10U);
            tlb_.insert(address, ppn, static_cast<std::uint8_t>(level), flags, asid);
            const unsigned bits = level == 1 ? 22U : 12U;
            return (ppn << bits) | (address & ((UINT64_C(1) << bits) - 1U));
        }
        table = static_cast<std::uint64_t>(pte >> 10U) << 12U;
    }
    fault(access, "SV32 walk reached level zero without a leaf", deferred_fault);
}

// A disabled MMU/TLB makes the privileged fence a required no-op.
void Mmu::sfence_vma(const std::optional<std::uint32_t> address,
                     const std::optional<std::uint16_t> asid) {
    if (enabled_) tlb_.sfence(address, asid);
}
}  // namespace isa
