// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies Part III fetch, predictor history, double buffering, and barriers.
#include "machine/branch_predictor.hpp"
#include "pipeline/fetch.hpp"
#include "pipeline/pipeline.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>

class Stage final : public isa::PipelineStage {
public:
    void rising_edge() override { ++rises; }
    void falling_edge() override { ++falls; }
    std::atomic_size_t rises{};
    std::atomic_size_t falls{};
};

int main() {
    isa::PipelineRegister<isa::PipelineInstruction> latch;
    isa::PipelineInstruction next;
    next.inst = 42;
    latch.write_next(next);
    assert(latch.current().inst == 0x00000013U);
    latch.latch();
    assert(latch.current().inst == 42);

    std::array<Stage, 5> storage;
    std::array<isa::PipelineStage*, 5> stages{};
    for (std::size_t i = 0; i < stages.size(); ++i) stages[i] = &storage[i];
    isa::PipelineClock(stages).run(20);
    for (const Stage& stage : storage) {
        assert(stage.rises == 20);
        assert(stage.falls == 20);
    }

    isa::BranchPredictor predictor(2, 0);
    assert(!predictor.predict(0x100));
    predictor.update(0x100, true);
    assert(!predictor.predict(0x100));
    predictor.update(0x100, true);
    assert(predictor.predict(0x100));
    isa::BranchPredictor disabled(0, 3);
    assert(!disabled.predict(0x100));

    isa::Config config;
    config.cache_levels = 0;
    config.mmu = isa::Toggle::off;
    config.branch_predictor_rows = 2;
    config.default_prediction = 3;
    isa::Machine machine(16, 1, false, 2, 3);
    isa::MemorySystem memory(machine, config);
    auto program = machine.memory(0, 8);
    program[0] = std::byte{0xEF};
    program[1] = std::byte{0xBE};
    program[2] = std::byte{0xAD};
    program[3] = std::byte{0xDE};
    program[4] = std::byte{0x63};  // A conditional-branch opcode in little endian.
    program[5] = std::byte{0x00};
    program[6] = std::byte{0x00};
    program[7] = std::byte{0x00};

    isa::PipelineRegister<isa::PipelineInstruction> fetch_latch;
    isa::FetchStage fetch(memory, 0, fetch_latch);
    fetch.rising_edge();
    assert(fetch_latch.current().inst == 0x00000013U);  // Still hidden before falling edge.
    fetch.falling_edge();
    assert(fetch_latch.current().inst == 0xDEADBEEFU);
    assert(fetch_latch.current().left == 0);
    assert(fetch_latch.current().right == 0);
    assert(fetch_latch.current().result == 0);
    assert(fetch_latch.current().displacement_or_store_value == 0);
    assert(fetch_latch.current().rd == 0);
    assert(fetch_latch.current().memop == 0);
    assert(fetch_latch.current().aluop == 0);
    assert(machine.hart(0).program_counter() == 4);
    assert(machine.hart(0).read_csr(isa::Csr::instret) == 1);

    fetch.rising_edge();
    fetch.falling_edge();
    assert(fetch_latch.current().inst == 0x00000063U);
    assert(machine.hart(0).program_counter() == 8);
    assert(machine.hart(0).branch_predictor().history(4) == 3);

    machine.hart(0).park(isa::HartStatus::stopped);
    fetch.rising_edge();
    fetch.falling_edge();
    assert(fetch_latch.current().inst == 0x00000013U);
    assert(machine.hart(0).program_counter() == 8);  // Parked fetch freezes PC and counter.
    assert(machine.hart(0).read_csr(isa::Csr::instret) == 2);

    machine.hart(0).restart(14);  // Four bytes cannot fit at this address.
    fetch.rising_edge();
    fetch.falling_edge();
    assert(fetch_latch.current().inst == 0x00000013U);
    assert(machine.hart(0).status() == isa::HartStatus::access_fault);
    assert(machine.hart(0).program_counter() == 14);
    assert(machine.hart(0).read_csr(isa::Csr::instret) == 2);

    isa::Config virtual_config;
    virtual_config.cache_levels = 0;
    virtual_config.mmu = isa::Toggle::on;
    isa::Machine virtual_machine(64, 1, true);
    auto virtual_ram = virtual_machine.memory(0, 64);
    std::fill(virtual_ram.begin(), virtual_ram.end(), std::byte{0});
    virtual_machine.hart(0).write_csr(isa::Csr::satp, 0x80000000U);
    isa::MemorySystem virtual_memory(virtual_machine, virtual_config);
    isa::PipelineRegister<isa::PipelineInstruction> fault_latch;
    isa::FetchStage faulting_fetch(virtual_memory, 0, fault_latch);
    faulting_fetch.rising_edge();
    faulting_fetch.falling_edge();
    assert(fault_latch.current().inst == 0x00000013U);
    assert(virtual_machine.hart(0).status() == isa::HartStatus::instruction_page_fault);

    // Collision replacement must occur at the indexed row even with spare rows.
    isa::BranchPredictor mapped(4, 2);
    assert(mapped.predict(0x100));
    mapped.update(0x100, false); // 10 -> 00, rather than saturating to 01.
    assert(mapped.history(0x100) == 0);
    assert(mapped.predict(0x110)); // Same index: reinitialize to default 10.
    assert(!mapped.history(0x100));
    assert(mapped.history(0x110) == 2);
    mapped.update(0x100, true); // Resolution after eviction reinstalls 10 -> 01.
    assert(mapped.history(0x100) == 1 && !mapped.history(0x110));

    // Consecutive aligned PCs must use distinct rows; modulo supports any size.
    isa::BranchPredictor odd_rows(3, 3);
    for (const auto pc : {0U, 4U, 8U}) assert(odd_rows.predict(pc));
    for (const auto pc : {0U, 4U, 8U}) assert(odd_rows.history(pc) == 3);
    assert(odd_rows.predict(12));
    assert(!odd_rows.history(0) && odd_rows.history(4) == 3 && odd_rows.history(8) == 3);
    for (std::uint8_t state = 0; state < 4; ++state) {
        for (const bool taken : {false, true}) {
            isa::BranchPredictor history(1, state);
            assert(history.predict(0) == (state >= 2));
            history.update(0, taken);
            assert(history.history(0) == ((static_cast<unsigned>(state) << 1U) |
                static_cast<unsigned>(taken)) % 4U);
        }
    }
    disabled.update(0x100, true); // Neither lookup nor resolution divides by zero.
    assert(!disabled.history(0x100));

    // Recognize BRANCH, JAL, and JALR in fetch while retaining the PC+4 placeholder.
    // These target offsets would redirect fetch if execution were happening here.
    isa::Machine control_machine(32, 1, false, 4, 3);
    isa::MemorySystem control_memory(control_machine, config);
    const std::array<std::uint32_t, 4> control_words{
        0x00000863U, 0x0100006fU, 0x01008067U, 0x00000013U};
    auto control_bytes = control_machine.memory(0, 16);
    for (std::size_t index = 0; index < control_words.size(); ++index) {
        for (unsigned byte = 0; byte < 4; ++byte) {
            control_bytes[index * 4 + byte] =
                static_cast<std::byte>((control_words[index] >> (byte * 8U)) & 0xffU);
        }
    }
    isa::PipelineRegister<isa::PipelineInstruction> control_latch;
    isa::FetchStage control_fetch(control_memory, 0, control_latch);
    for (std::uint32_t index = 0; index < 4; ++index) {
        control_fetch.rising_edge(); control_fetch.falling_edge();
        assert(control_latch.current().valid);
        assert(control_latch.current().inst == control_words[index]);
        assert(control_latch.current().pc == index * 4U);
        assert(control_machine.hart(0).program_counter() == (index + 1U) * 4U);
        const auto recorded = control_machine.hart(0).branch_predictor().history(index * 4U);
        assert(index < 3 ? recorded == 3 : !recorded);
    }
    assert(control_machine.hart(0).read_csr(isa::Csr::instret) == 4);
}
