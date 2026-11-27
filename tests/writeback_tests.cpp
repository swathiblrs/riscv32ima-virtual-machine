#include "pipeline/writeback.hpp"
#include "runtime/runtime.hpp"

#include <algorithm>
#include <cassert>
#include <string>
#include <vector>

namespace {
using namespace isa;
std::uint32_t addi(unsigned rd, unsigned rs, std::uint32_t immediate) {
    return ((immediate & 0xfffU) << 20U) | (rs << 15U) | (rd << 7U) | 0x13U;
}
std::uint32_t csr(unsigned rd, unsigned rs, unsigned f, unsigned number) {
    return (number << 20U) | (rs << 15U) | (f << 12U) | (rd << 7U) | 0x73U;
}
void program(Machine& machine, std::size_t entry, const std::vector<std::uint32_t>& words) {
    for (std::size_t n = 0; n < words.size(); ++n) {
        auto bytes = machine.memory(entry + n * 4, 4);
        for (unsigned b = 0; b < 4; ++b)
            bytes[b] = static_cast<std::byte>((words[n] >> (8U * b)) & 0xffU);
    }
}
Config settings() {
    Config c;
    c.frequency_hz = 0;
    c.cache_levels = 0;
    c.mmu = Toggle::off;
    return c;
}
HostIo host(std::string& output, int input = -1) {
    return {[input] { return input; },
            [&output](std::uint8_t value) { output += static_cast<char>(value); }};
}
void check_stage() {
    Hart hart(0);
    PipelineRegister<PipelineInstruction> latch;
    WritebackStage stage(hart, latch);
    PipelineInstruction p;
    p.valid = true;
    p.rd = 5;
    p.result = 42;
    latch.write_next(p);
    latch.latch();
    stage.rising_edge();
    assert(hart.read_register(5) == 0);
    stage.falling_edge();
    assert(hart.read_register(5) == 42);
    p.rd = 0;
    latch.write_next(p);
    latch.latch();
    stage.rising_edge();
    stage.falling_edge();
    assert(hart.read_register(0) == 0);
}
void check_calls() {
    Machine machine(4096, 1, false);
    program(machine, 0, {
        addi(10, 0, 65), addi(17, 0, 16), 0x73,
        addi(17, 0, 17), 0x73, addi(5, 10, 1),
        addi(17, 0, 99), 0x73, addi(6, 10, 0),
        addi(10, 0, 7), addi(17, 0, 0), 0x73,
        addi(7, 0, 99)
    });
    std::string output;
    Runtime runtime(machine, settings(), host(output, 66));
    assert(runtime.run(150) == 7);
    assert(output == "A");
    assert(machine.hart(0).read_register(5) == 67);
    assert(machine.hart(0).read_register(6) == 0xdeadbeefU);
    assert(machine.hart(0).read_register(7) == 0);
}
void check_csrs() {
    Machine machine(4096, 1, true);
    program(machine, 0, {
        addi(1, 0, 7),
        csr(2, 1, 1, 0x180), // CSRRW: old=0, satp=7 (BARE).
        csr(3, 0, 2, 0x180), // CSRRS read-only.
        csr(4, 1, 7, 0x180), // CSRRCI zimm=1: old=7, next=6.
        csr(5, 0, 6, 0x180), // CSRRSI zimm=0: old=6.
        csr(9, 3, 5, 0x180), // CSRRWI zimm=3: old=6, next=3.
        csr(10, 1, 3, 0x180), // CSRRC rs1=x1: old=3, next=0.
        csr(11, 0, 2, 0x180), // Read the final value.
        csr(6, 0, 2, 0xf14), // mhartid.
        0x12000073,          // SFENCE.VMA x0,x0.
        addi(17, 0, 33), 0x73,
        addi(7, 0, 99)
    });
    auto config = settings();
    config.mmu = Toggle::on;
    std::string output;
    Runtime runtime(machine, config, host(output));
    assert(runtime.run(180) == 0);
    assert(machine.hart(0).read_register(2) == 0);
    assert(machine.hart(0).read_register(3) == 7);
    assert(machine.hart(0).read_register(4) == 7);
    assert(machine.hart(0).read_register(5) == 6);
    assert(machine.hart(0).read_register(6) == 0);
    assert(machine.hart(0).read_register(9) == 6);
    assert(machine.hart(0).read_register(10) == 3);
    assert(machine.hart(0).read_register(11) == 0);
    assert(machine.hart(0).read_register(7) == 0);
    assert(machine.hart(0).status() == HartStatus::stopped);
}
void check_order() {
    Machine machine(4096, 3, false);
    program(machine, 0, {
        csr(10, 0, 2, 0xf14), addi(10, 10, 65),
        addi(17, 0, 16), 0x73, addi(17, 0, 33), 0x73
    });
    std::string output;
    Runtime runtime(machine, settings(), host(output));
    assert(runtime.run() == 0);
    assert(output == "ABC");
}
void check_ordered_input() {
    Machine machine(4096, 3, false);
    program(machine, 0, {addi(17, 0, 17), 0x73, addi(17, 0, 16), 0x73,
                         addi(17, 0, 33), 0x73});
    std::string output;
    int next = 'A';
    auto io = host(output);
    io.read_character = [&] { return next++; };
    Runtime runtime(machine, settings(), std::move(io));
    runtime.run();
    assert(output == "ABC" && next == 'D');
}

void check_global_exit() {
    Machine machine(4096, 2, false);
    machine.hart(1).set_program_counter(0x100);
    program(machine, 0, {addi(10, 0, 19), addi(17, 0, 0), 0x73});
    program(machine, 0x100, {0x0000006fU});
    std::string output;
    Runtime runtime(machine, settings(), host(output));
    assert(runtime.run() == 19);
}

void check_start() {
    Machine machine(4096, 2, false);
    machine.hart(1).park(HartStatus::stopped);
    program(machine, 0, {
        addi(10, 0, 1), addi(11, 0, 0), addi(12, 0, 0x100),
        addi(13, 0, 77), addi(17, 0, 32), 0x73, addi(5, 10, 0),
        addi(10, 0, 1), addi(17, 0, 32), 0x73, addi(6, 10, 0),
        addi(17, 0, 33), 0x73
    });
    program(machine, 0x100, {addi(8, 13, 0), 0x0000006f}); // Keep target running.
    std::string output;
    Runtime runtime(machine, settings(), host(output));
    runtime.run(120);
    assert(machine.hart(0).read_register(5) == 1);
    assert(machine.hart(0).read_register(6) == 0);
    assert(machine.hart(1).read_register(8) == 77);
    assert(machine.hart(1).status() == HartStatus::running);
}
void check_status_and_invalid_ids() {
    Machine machine(4096, 7, true);
    const std::vector<HartStatus> states{HartStatus::running, HartStatus::stopped,
        HartStatus::store_page_fault, HartStatus::load_page_fault,
        HartStatus::instruction_page_fault, HartStatus::illegal_instruction, HartStatus::access_fault};
    for (std::size_t id = 1; id < states.size(); ++id) machine.hart(id).park(states[id]);
    std::vector<std::uint32_t> words;
    for (unsigned id = 0; id < states.size(); ++id) {
        words.insert(words.end(), {addi(10, 0, id), addi(17, 0, 34), 0x73, addi(20 + id, 10, 0)});
    }
    // Negative id and id == num_harts must both fail without waking anything.
    for (const auto id : {0xffffffffU, 7U}) {
        words.insert(words.end(), {addi(10, 0, id), addi(17, 0, 32), 0x73, addi(7, 7, 1), 0x00a484b3U});
    }
    words.insert(words.end(), {addi(10, 0, 7), addi(17, 0, 34), 0x73,
                               addi(8, 10, 0), addi(17, 0, 33), 0x73});
    program(machine, 0, words);
    std::string output;
    Runtime runtime(machine, settings(), host(output));
    runtime.run();
    for (unsigned id = 0; id < states.size(); ++id)
        assert(machine.hart(0).read_register(20 + id) == id);
    assert(machine.hart(0).read_register(8) == 0xffffffffU);
    assert(machine.hart(0).read_register(7) == 2);
    assert(machine.hart(0).read_register(9) == 0);
}

void check_restart_and_virtual_pc() {
    Machine machine(0x8000, 2, true);
    machine.hart(1).park(HartStatus::stopped);
    std::ranges::fill(machine.memory(0, machine.memory_size()), std::byte{});
    // Both halves of the 4 MiB virtual space map to RAM, using an SV32 leaf.
    program(machine, 0x1000, {0x0000000fU, 0x0000000fU});
    program(machine, 0x300, {addi(8, 13, 0), addi(17, 0, 33), 0x73});
    // Runtime 1 starts the dormant target with SATP.MODE=1 and an opaque value.
    program(machine, 0, {addi(10, 0, 1), 0x800005b7U, addi(11, 11, 1),
        0x00400637U, addi(12, 12, 0x300), addi(13, 0, 77), addi(17, 0, 32), 0x73,
        addi(17, 0, 33), 0x73});
    auto config = settings();
    config.mmu = Toggle::on;
    std::string output;
    {
        Runtime runtime(machine, config, host(output));
        runtime.run();
    }
    assert(machine.hart(1).status() == HartStatus::stopped);
    assert(machine.hart(1).read_register(8) == 77);
    assert(machine.hart(1).read_csr(Csr::satp) == 0x80000001U);
    // Starting the stopped target again must apply the new argument.
    machine.hart(0).restart(0);
    program(machine, 20, {addi(13, 0, 88)});
    {
        Runtime runtime(machine, config, host(output));
        runtime.run();
    }
    assert(machine.hart(1).read_register(8) == 88);
}

void check_load_writeback_and_eof() {
    Machine machine(4096, 1, false);
    program(machine, 0x200, {42});
    program(machine, 0, {addi(1, 0, 0x200), 0x0000a283U, // LW x5,0(x1).
        addi(6, 5, 1), addi(17, 0, 17), 0x73,
        addi(7, 10, 0), addi(17, 0, 33), 0x73});
    std::string output;
    Runtime runtime(machine, settings(), host(output));
    runtime.run();
    assert(machine.hart(0).read_register(5) == 42);
    assert(machine.hart(0).read_register(6) == 43);
    assert(machine.hart(0).read_register(7) == 0xffffffffU);
}

void check_precise_fault() {
    Machine machine(4096, 1, false);
    program(machine, 0, {addi(5, 0, 42), 0xffffffffU, addi(6, 0, 99)});
    std::string output;
    Runtime runtime(machine, settings(), host(output));
    assert(runtime.run() == 1);
    assert(machine.hart(0).read_register(5) == 42);
    assert(machine.hart(0).read_register(6) == 0);
    assert(machine.hart(0).status() == HartStatus::illegal_instruction);
    Machine mixed(4096, 2, false);
    mixed.hart(0).park(HartStatus::stopped);
    mixed.hart(1).park(HartStatus::load_page_fault);
    Runtime mixed_runtime(mixed, settings(), host(output));
    assert(mixed_runtime.run() == 1);

    // Run both harts. Hart 0 parks normally while hart 1 executes a fault.
    for (const bool load_fault : {false, true}) {
        Machine active(4096, 2, false);
        active.hart(1).set_program_counter(0x100);
        program(active, 0, {addi(17, 0, 33), 0x73});
        program(active, 0x100, {
            load_fault ? 0x0000a283U : 0xffffffffU, addi(6, 0, 99)});
        active.hart(1).write_register(1, 4096);
        Runtime active_runtime(active, settings(), host(output));
        assert(active_runtime.run() == 1);
        assert(active.hart(0).status() == HartStatus::stopped);
        assert(active.hart(1).status() ==
               (load_fault ? HartStatus::access_fault : HartStatus::illegal_instruction));
        assert(active.hart(1).read_register(6) == 0);
    }
}
} // namespace

int main() {
    check_stage();
    check_calls();
    check_csrs();
    check_start();
    check_global_exit();
    check_ordered_input();
    check_precise_fault();
    check_status_and_invalid_ids();
    check_restart_and_virtual_pc();
    check_load_writeback_and_eof();
    for (unsigned i = 0; i < 5; ++i) check_order();
}
