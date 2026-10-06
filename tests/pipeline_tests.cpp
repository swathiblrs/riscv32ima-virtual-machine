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
}
