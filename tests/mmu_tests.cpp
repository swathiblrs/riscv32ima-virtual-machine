// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies BARE/SV32 translation, SATP, TLB fences, and page faults.
#include "machine/mmu.hpp"
#include <cassert>
#include <cstring>

int main() {
    isa::Machine machine(16384, 1);
    isa::Hart& hart = machine.hart(0);
    isa::Mmu bare(machine, hart, 8, isa::EvictionPolicy::lru, true);
    assert(bare.translate(0x1234, isa::AccessType::load) == 0x1234);

    isa::Machine disabled_machine(64, 1, false);
    disabled_machine.hart(0).write_csr(isa::Csr::satp, 0xFFFFFFFFU);
    assert(disabled_machine.hart(0).read_csr(isa::Csr::satp) == 0);

    // Root table at 0x1000; a level-one 4 MiB leaf maps virtual zero to physical zero.
    std::uint32_t leaf = 0x0FU;
    std::memcpy(machine.memory(0x1000, 4).data(), &leaf, 4);
    hart.write_csr(isa::Csr::satp, 0x80000001U);
    isa::Mmu translated(machine, hart, 8, isa::EvictionPolicy::lru, true);
    assert(translated.translate(0x234, isa::AccessType::load) == 0x234);
    translated.sfence_vma(0x234, 0);  // Address + ASID form.
    translated.sfence_vma(0x234, std::nullopt);  // Address-only form.
    translated.sfence_vma(std::nullopt, 0);  // ASID-only form.
    translated.sfence_vma();  // Global form.

    // Change the root with the same ASID. The old cached translation must go.
    assert(translated.translate(0x234, isa::AccessType::load) == 0x234);
    const std::uint32_t invalid_pte = 0;
    std::memcpy(machine.memory(0x2000, 4).data(), &invalid_pte, 4);
    hart.write_csr(isa::Csr::satp, 0x80000002U);
    bool switched_fault = false;
    try { static_cast<void>(translated.translate(0x234, isa::AccessType::load)); }
    catch (const std::runtime_error&) { switched_fault = true; }
    assert(switched_fault && hart.status() == isa::HartStatus::load_page_fault);
    hart.restart(0);
    hart.write_csr(isa::Csr::satp, 0x80000001U);

    leaf = 0;
    std::memcpy(machine.memory(0x1000, 4).data(), &leaf, 4);
    bool faulted = false;
    try { static_cast<void>(translated.translate(0x234, isa::AccessType::load)); }
    catch (...) { faulted = true; }
    assert(faulted);
    assert(hart.status() == isa::HartStatus::load_page_fault);
}
