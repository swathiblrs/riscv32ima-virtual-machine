#include "pipeline/decode.hpp"
#include "pipeline/execute.hpp"
#include "pipeline/fetch.hpp"
#include "pipeline/memory.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <thread>

namespace {
using namespace isa;
using Latch = PipelineRegister<PipelineInstruction>;

void put_word(Machine& machine, std::size_t address, std::uint32_t word) {
    auto bytes = machine.memory(address, 4);
    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = static_cast<std::byte>((word >> (8U * i)) & 0xffU);
}

PipelineInstruction data_instruction(InstructionKind kind, std::uint8_t funct3,
    std::uint32_t address, std::uint32_t operand = 0) {
    PipelineInstruction p;
    p.kind = kind;
    p.funct3 = funct3;
    p.memop = static_cast<std::uint8_t>(((funct3 & 3U) + 1U) |
        (kind == InstructionKind::store ? 4U : 0U));
    p.result = address;
    p.displacement_or_store_value = operand;
    p.rd = 3;
    p.valid = true;
    p.writes_rd = kind != InstructionKind::store;
    return p;
}

struct Fixture {
    Config config;
    Machine machine{0x8000, 2};
    MemorySystem seam;
    Latch em, mw;
    PipelineControl control;
    MemoryStage stage;

    explicit Fixture(Config settings)
        : config(settings), seam(machine, config), stage(seam, 0, em, mw, control) {
        std::ranges::fill(machine.memory(0, machine.memory_size()), std::byte{});
    }

    PipelineInstruction run(const PipelineInstruction& p, unsigned* stalls = nullptr) {
        em.write_next(p);
        em.latch();
        do {
            stage.rising_edge();
            stage.falling_edge();
            if (control.memory_stall) {
                assert(!mw.current().valid);
                if (stalls) ++*stalls;
            }
        } while (control.memory_stall);
        return mw.current();
    }
};

void check_accesses() {
    Config config;
    config.cache_levels = 0;
    Fixture f(config);
    put_word(f.machine, 0x100, 0xabcd8080);
    constexpr std::array<std::uint8_t, 5> functions{0, 1, 2, 4, 5};
    constexpr std::array expected{0xffffff80U, 0xffff8080U, 0xabcd8080U, 0x80U, 0x8080U};
    for (std::size_t i = 0; i < functions.size(); ++i) {
        auto p = data_instruction(InstructionKind::load, functions[i], 0x100);
        f.em.write_next(p);
        f.em.latch();
        const auto previous = f.mw.current().result;
        f.stage.rising_edge();
        assert(f.mw.current().result == previous);
        f.stage.falling_edge();
        assert(f.mw.current().result == expected[i] && f.mw.current().rd == 3);
        assert(f.machine.hart(0).read_register(3) == 0);
    }
    constexpr std::array stored_words{0xabcd8078U, 0xabcd5678U, 0x12345678U};
    for (std::uint8_t size = 0; size < stored_words.size(); ++size) {
        put_word(f.machine, 0x100, 0xabcd8080U);
        const auto store = f.run(data_instruction(InstructionKind::store, size, 0x100, 0x12345678));
        assert(store.valid && !store.writes_rd && store.result == 0x100);
        assert(f.run(data_instruction(InstructionKind::load, 2, 0x100)).result == stored_words[size]);
    }
    const auto pass = f.run(data_instruction(InstructionKind::alu, 0, 0xffffffffU));
    assert(pass.valid && pass.result == 0xffffffffU && !f.control.memory_fault);
    assert(!f.run(data_instruction(InstructionKind::load, 2, 0x8000)).valid);
    assert(f.machine.hart(0).status() == HartStatus::access_fault);
    f.machine.hart(0).restart(0x20);
    assert(f.run(data_instruction(InstructionKind::load, 2, 0x100)).valid);
}

void check_translation() {
    Config config;
    config.cache_levels = 0;
    Fixture f(config);
    auto& hart = f.machine.hart(0);
    put_word(f.machine, 0x1000, (2U << 10U) | 1U);
    put_word(f.machine, 0x2000, (3U << 10U) | 7U);
    put_word(f.machine, 0x2004, (5U << 10U) | 3U); // Readable, noncontiguous second page.
    put_word(f.machine, 0x3ffc, 0x44332211);
    put_word(f.machine, 0x5000, 0x88776655);
    hart.write_csr(Csr::satp, 0x80000001U);
    assert(f.run(data_instruction(InstructionKind::load, 2, 0xffe)).result == 0x66554433U);
    assert(!f.run(data_instruction(InstructionKind::store, 2, 0xffe, 0)).valid);
    assert(hart.status() == HartStatus::store_page_fault);
    hart.restart(0x20);
    assert(f.run(data_instruction(InstructionKind::load, 2, 0xffe)).result == 0x66554433U);
    assert(!f.run(data_instruction(InstructionKind::load, 2, 0x2000)).valid);
    assert(hart.status() == HartStatus::load_page_fault);
    hart.restart(0x20);
    auto amo = data_instruction(InstructionKind::atomic, 2, 0x1000, 7);
    assert(!f.run(amo).valid && hart.status() == HartStatus::store_page_fault);
}

void check_cached_page_walk() {
    Config config;
    config.caches[0].write_policy = WritePolicy::write_back;
    Fixture f(config);
    // Publish the leaf through a WB cache before switching to this root.
    put_word(f.machine, 0x1000, (2U << 10U) | 1U);
    put_word(f.machine, 0x3000, 0xdeadbeefU);
    const std::array pte{std::byte{7}, std::byte{12}, std::byte{}, std::byte{}};
    f.seam.write(0, 0x2000, pte);
    assert(f.machine.memory(0x2000, 1).front() == std::byte{});
    f.machine.hart(0).write_csr(Csr::satp, 0x80000001U);
    MemoryTiming timing;
    static_cast<void>(f.seam.read(0, 0, 4, AccessType::load, &timing));
    assert(timing.translation_cycles == 2);
    static_cast<void>(f.seam.read(0, 0, 4, AccessType::load, &timing));
    assert(timing.translation_cycles == 0);
    assert(f.run(data_instruction(InstructionKind::load, 2, 0)).result == 0xdeadbeefU);
}

void check_miss_latency() {
    Fixture f(Config{});
    unsigned stalls = 0;
    const auto load = data_instruction(InstructionKind::load, 2, 0x100);
    assert(f.run(load, &stalls).valid && stalls == 3);
    stalls = 0;
    assert(f.run(load, &stalls).valid && stalls == 0);
}

void check_atomics() {
    Fixture f(Config{});
    constexpr std::array<std::uint8_t, 9> operations{0, 1, 4, 8, 12, 16, 20, 24, 28};
    constexpr std::array replacements{0x80000003U, 3U, 0x80000003U, 0x80000003U,
        0U, 0x80000000U, 3U, 3U, 0x80000000U};
    for (std::size_t i = 0; i < operations.size(); ++i) {
        static_cast<void>(f.run(data_instruction(InstructionKind::store, 2, 0x100, 0x80000000)));
        f.machine.hart(0).write_register(1, 0x100);
        f.machine.hart(0).write_register(2, 3);
        const auto encoding = (std::uint32_t{operations[i]} << 27U) | (3U << 25U) |
            (2U << 20U) | (1U << 15U) | (2U << 12U) | (3U << 7U) | 0x2fU;
        const auto decoded = decode_instruction(encoding, 0, f.machine.hart(0));
        const auto executed = execute_instruction(decoded).instruction;
        assert(f.run(executed).result == 0x80000000U);
        assert(f.run(data_instruction(InstructionKind::load, 2, 0x100)).result == replacements[i]);
    }
    auto lr = data_instruction(InstructionKind::atomic, 2, 0x100);
    auto sc = data_instruction(InstructionKind::atomic, 2, 0x100, 7);
    lr.funct7 = 2U << 2U;
    sc.funct7 = 3U << 2U;
    assert(f.run(lr).result == 0x80000000U);
    const std::array peer_byte{std::byte{0x12}};
    f.seam.write(1, 0x101, peer_byte); // Any byte of the reserved word invalidates LR.
    assert(f.run(sc).result == 1);
    assert(f.run(lr).result == 0x80001200U);
    assert(f.run(sc).result == 0);
    assert(f.run(sc).result == 1);
    assert(f.run(lr).result == 7);

    const auto increment = [&](std::size_t hart) {
        for (unsigned i = 0; i < 200; ++i)
            static_cast<void>(f.seam.atomic(hart, 0x100, [](std::uint32_t old) { return old + 1; }));
    };
    std::thread a(increment, 0), b(increment, 1);
    a.join();
    b.join();
    assert(f.run(lr).result == 407);
}

class WritebackProbe final : public PipelineStage {
public:
    WritebackProbe(Hart& hart, const Latch& input) : hart_(hart), input_(input) {}
    void rising_edge() override { pending_ = input_.current(); }
    void falling_edge() override {
        if (writes_register(pending_)) hart_.write_register(pending_.rd, pending_.result);
    }
private:
    Hart& hart_;
    const Latch& input_;
    PipelineInstruction pending_;
};

class StallProbe final : public PipelineStage {
public:
    StallProbe(FetchStage& fetch, const Hart& hart, const Latch& fd, const PipelineControl& control)
        : fetch_(fetch), hart_(hart), fd_(fd), control_(control) {}
    void rising_edge() override {
        pc_ = hart_.program_counter();
        saved_ = fd_.current();
        fetch_.rising_edge();
    }
    void falling_edge() override {
        fetch_.falling_edge();
        if (control_.memory_stall) {
            ++stalls;
            assert(hart_.program_counter() == pc_);
            assert(fd_.current().valid == saved_.valid && fd_.current().pc == saved_.pc);
        }
    }
    unsigned stalls{};
private:
    FetchStage& fetch_;
    const Hart& hart_;
    const Latch& fd_;
    const PipelineControl& control_;
    std::uint32_t pc_{};
    PipelineInstruction saved_;
};

void check_pipeline(bool fault) {
    Config config;
    Machine machine(4096, 1, false);
    std::ranges::fill(machine.memory(0, machine.memory_size()), std::byte{});
    MemorySystem seam(machine, config);
    auto& hart = machine.hart(0);
    for (std::size_t pc = 0; pc < 128; pc += 4) put_word(machine, pc, 0x13);
    put_word(machine, 0, 0x00b00213U);  // ADDI x4,x0,11
    put_word(machine, 4, 0x0000a103U);  // LW x2,0(x1)
    put_word(machine, 8, 0x00120293U);  // ADDI x5,x4,1 (WB value expires during miss)
    put_word(machine, 12, 0x00410333U); // ADD x6,x2,x4
    put_word(machine, 0x400, 41);
    hart.write_register(1, fault ? 0x1000U : 0x400U);
    PipelineControl control;
    Latch fd, de, em, mw;
    FetchStage fetch(seam, 0, fd, &control);
    StallProbe probe(fetch, hart, fd, control);
    DecodeStage decode(hart, fd, de, true, true, &control, &de, &mw);
    ExecuteStage execute(hart, de, em, mw, control);
    MemoryStage memory(seam, 0, em, mw, control);
    WritebackProbe wb(hart, mw);
    PipelineClock({&probe, &decode, &execute, &memory, &wb}).run(20);
    assert(hart.read_register(4) == 11);
    if (fault) {
        assert(hart.status() == HartStatus::access_fault);
        assert(hart.read_register(2) == 0 && hart.read_register(5) == 0 && hart.read_register(6) == 0);
    } else {
        assert(probe.stalls >= 3 && hart.status() == HartStatus::running);
        assert(hart.read_register(2) == 41 && hart.read_register(5) == 12 && hart.read_register(6) == 52);
    }
}
} // namespace

int main() {
    check_accesses();
    check_translation();
    check_cached_page_walk();
    check_miss_latency();
    check_atomics();
    for (unsigned i = 0; i < 10; ++i) {
        check_pipeline(false);
        check_pipeline(true);
    }
}
