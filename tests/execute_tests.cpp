#include "pipeline/decode.hpp"
#include "pipeline/execute.hpp"
#include "pipeline/fetch.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using isa::AluOp;
using isa::PipelineInstruction;
using Latch = isa::PipelineRegister<PipelineInstruction>;

// Convert a bit pattern to a wider signed mathematical value for test oracles.
std::int64_t signed_value(const std::uint32_t bits) {
    return bits < 0x80000000U ? std::int64_t{bits} : std::int64_t{bits} - 0x100000000LL;
}

// Independent literal RV32 corner vectors cover all thirteen operations.
void check_alu() {
    struct Case { AluOp op; std::uint32_t a, b, expected; };
    constexpr std::array cases{
        Case{AluOp::Add, 0xffffffffU, 1, 0},
        Case{AluOp::Sub, 0, 1, 0xffffffffU},
        Case{AluOp::Mul, 0xfffffffdU, 0xfffffffdU, 9},
        Case{AluOp::Mul, 0x80000000U, 2, 0},
        Case{AluOp::Div, 0xfffffffdU, 2, 0xffffffffU},
        Case{AluOp::Div, 3, 0xfffffffeU, 0xffffffffU},
        Case{AluOp::Div, 0x80000000U, 0xffffffffU, 0x80000000U},
        Case{AluOp::Div, 7, 0, 0xffffffffU},
        Case{AluOp::DivU, 0xffffffffU, 2, 0x7fffffffU},
        Case{AluOp::DivU, 0, 0, 0xffffffffU},
        Case{AluOp::Rem, 0xfffffffdU, 2, 0xffffffffU},
        Case{AluOp::Rem, 3, 0xfffffffeU, 1},
        Case{AluOp::Rem, 0x80000000U, 0xffffffffU, 0},
        Case{AluOp::Rem, 0x81234567U, 0, 0x81234567U},
        Case{AluOp::RemU, 0xffffffffU, 2, 1},
        Case{AluOp::RemU, 0x81234567U, 0, 0x81234567U},
        Case{AluOp::LeftShift, 1, 31, 0x80000000U},
        Case{AluOp::LeftShift, 1, 32, 1},
        Case{AluOp::LeftShift, 1, 63, 0x80000000U},
        Case{AluOp::RightShiftL, 0x80000001U, 1, 0x40000000U},
        Case{AluOp::RightShiftL, 0x80000001U, 32, 0x80000001U},
        Case{AluOp::RightShiftA, 0x80000001U, 1, 0xc0000000U},
        Case{AluOp::RightShiftA, 0x80000001U, 31, 0xffffffffU},
        Case{AluOp::RightShiftA, 0x80000001U, 32, 0x80000001U},
        Case{AluOp::RightShiftA, 0x80000001U, 63, 0xffffffffU},
        Case{AluOp::RightShiftA, 0x7fffffffU, 31, 0},
        Case{AluOp::Or, 0xf0000000U, 0x12345678U, 0xf2345678U},
        Case{AluOp::Xor, 0xffffffffU, 0x12345678U, 0xedcba987U},
        Case{AluOp::And, 0xff00ff00U, 0x12345678U, 0x12005600U}};
    for (const auto& c : cases) {
        const auto result = isa::evaluate_alu(c.op, c.a, c.b);
        assert(result.value == c.expected);
        assert(result.flags.negative == ((c.expected & 0x80000000U) != 0));
        assert(result.flags.zero == (c.expected == 0));
        if (c.op != AluOp::Add && c.op != AluOp::Sub)
            assert(!result.flags.carry && !result.flags.overflow);
    }
    bool rejected = false;
    try { static_cast<void>(isa::evaluate_alu(static_cast<AluOp>(255), 1, 2)); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
}

// Check wide-add NZCV against mathematical bounds, not the implementation's
// bitwise overflow expression. Compare all six conditions against integer order.
void check_flags(const std::uint32_t a, const std::uint32_t b) {
    const auto sa = signed_value(a), sb = signed_value(b);
    const auto sum = isa::evaluate_alu(AluOp::Add, a, b);
    const auto sub = isa::evaluate_alu(AluOp::Sub, a, b);
    assert(sum.value == static_cast<std::uint32_t>(std::uint64_t{a} + b));
    assert(sub.value == static_cast<std::uint32_t>(std::uint64_t{a} - b));
    assert(sum.flags.carry == (std::uint64_t{a} + b > 0xffffffffULL));
    assert(sub.flags.carry == (a >= b));
    assert(sum.flags.overflow == (sa + sb < -0x80000000LL || sa + sb > 0x7fffffffLL));
    assert(sub.flags.overflow == (sa - sb < -0x80000000LL || sa - sb > 0x7fffffffLL));
    assert(sum.flags.negative == (sum.value >= 0x80000000U));
    assert(sub.flags.negative == (sub.value >= 0x80000000U));
    assert(sum.flags.zero == (sum.value == 0) && sub.flags.zero == (sub.value == 0));
    assert(isa::branch_condition(0, sub.flags) == (a == b));
    assert(isa::branch_condition(1, sub.flags) == (a != b));
    assert(isa::branch_condition(4, sub.flags) == (sa < sb));
    assert(isa::branch_condition(5, sub.flags) == (sa >= sb));
    assert(isa::branch_condition(6, sub.flags) == (a < b));
    assert(isa::branch_condition(7, sub.flags) == (a >= b));
}

// Encode test instructions by explicit fields; immediates are raw RV32 bits.
std::uint32_t immediate_word(std::uint32_t rd, std::uint32_t rs, std::uint32_t imm,
                             std::uint32_t funct3 = 0, std::uint32_t opcode = 0x13) {
    return ((imm & 0xfffU) << 20U) | (rs << 15U) | (funct3 << 12U) | (rd << 7U) | opcode;
}

// Encode ADD or the SUB-based register comparison variants.
std::uint32_t register_word(std::uint32_t rd, std::uint32_t rs1, std::uint32_t rs2,
                            std::uint32_t funct3 = 0) {
    return (rs2 << 20U) | (rs1 << 15U) | (funct3 << 12U) | (rd << 7U) | 0x33U;
}

// Encode every B immediate field, including sign and implicit low zero.
std::uint32_t branch_word(std::uint32_t rs1, std::uint32_t rs2, std::uint32_t f,
                          std::uint32_t offset) {
    return ((offset & 0x1000U) << 19U) | ((offset & 0x7e0U) << 20U) |
        (rs2 << 20U) | (rs1 << 15U) | (f << 12U) | ((offset & 30U) << 7U) |
        ((offset & 0x800U) >> 4U) | 0x63U;
}

// Construct a completed ALU producer for forwarding-priority tests.
PipelineInstruction producer(std::uint8_t rd, std::uint32_t result) {
    PipelineInstruction p{};
    p.valid = p.writes_rd = true; p.rd = rd; p.result = result;
    return p;
}

// Exercise real decode->execute operands, comparisons, forwarding, targets,
// and the typed result/control interface without modifying architectural state.
void check_execute() {
    isa::Hart hart(0);
    hart.write_register(1, 100); hart.write_register(2, 32);
    const auto load = isa::decode_instruction(0xffc0a183U, 0x100, hart); // LW x3,-4(x1).
    const auto store = isa::decode_instruction(0xfe20ae23U, 0x100, hart); // SW x2,-4(x1).
    assert(isa::execute_instruction(load).instruction.result == 96);
    const auto stored = isa::execute_instruction(store).instruction;
    assert(stored.result == 96 && stored.displacement_or_store_value == 32 && stored.memop == 7);
    auto arbitrary = load; arbitrary.inst = 0xffffffffU;
    assert(isa::execute_instruction(arbitrary).instruction.result == 96); // ALU ignores encoding.

    const auto add = isa::decode_instruction(register_word(3, 1, 2), 0x100, hart);
    assert(isa::execute_instruction(add, producer(1, 7), producer(2, 9)).instruction.result == 16);
    assert(isa::execute_instruction(add, producer(2, 7), producer(1, 9)).instruction.result == 16);
    assert(isa::execute_instruction(add, producer(1, 7), producer(1, 99)).instruction.result == 39);
    auto ignored = producer(1, 7); ignored.writes_rd = false;
    assert(isa::execute_instruction(add, ignored, producer(1, 9)).instruction.result == 41);
    ignored = producer(1, 7); ignored.valid = false;
    assert(isa::execute_instruction(add, ignored).instruction.result == 132);
    const auto zero = isa::decode_instruction(register_word(3, 0, 0), 0x100, hart);
    assert(isa::execute_instruction(zero, producer(0, 99), producer(0, 88)).instruction.result == 0);
    const auto forwarded_store = isa::execute_instruction(store, producer(2, 77), producer(1, 200));
    assert(forwarded_store.instruction.result == 196);
    assert(forwarded_store.instruction.displacement_or_store_value == 77);
    // The same forwarded inputs distinguish all four M multiply encodings.
    constexpr std::array products{1U, 0U, 0xffffffffU, 0xfffffffeU};
    for (std::uint32_t f = 0; f < products.size(); ++f) {
        const auto word = register_word(3, 1, 2, f) | (1U << 25U);
        const auto mul = isa::decode_instruction(word, 0x100, hart);
        assert(!mul.illegal && mul.aluop == static_cast<std::uint8_t>(AluOp::Mul));
        const auto result = isa::execute_instruction(
            mul, producer(1, 0xffffffffU), producer(2, 0xffffffffU)).instruction;
        assert(result.valid && result.result == products[f]);
        assert(result.flags.zero == (products[f] == 0));
        assert(result.flags.negative == ((products[f] >> 31U) != 0));
    }
    auto unavailable = producer(1, 0x800); unavailable.kind = isa::InstructionKind::load;
    assert(isa::execute_instruction(add, unavailable, producer(1, 9)).stalled);
    assert(isa::execute_instruction(add, {}, unavailable).instruction.result == 0x820);

    constexpr std::array values{0U, 1U, 0x7fffffffU, 0x80000000U, 0xffffffffU};
    for (const auto a : values) for (const auto b : values) {
        hart.write_register(1, a); hart.write_register(2, b);
        for (const auto f : {2U, 3U}) {
            auto p = isa::decode_instruction(register_word(3, 1, 2, f), 0x100, hart);
            assert(!p.illegal && p.aluop == static_cast<std::uint8_t>(AluOp::Sub));
            const auto result = isa::execute_instruction(p).instruction.result;
            assert(result == static_cast<std::uint32_t>(f == 2 ? signed_value(a) < signed_value(b) : a < b));
            p = isa::decode_instruction(immediate_word(3, 1, 0xfff, f), 0x100, hart);
            const auto immediate_result = isa::execute_instruction(p).instruction.result;
            assert(immediate_result == static_cast<std::uint32_t>(f == 2 ? signed_value(a) < -1 : a < 0xffffffffU));
        }
    }
    hart.write_register(1, 100); hart.write_register(2, 32);
    for (const auto f : {0U, 1U, 4U, 5U, 6U, 7U}) {
        auto p = isa::decode_instruction(branch_word(1, 2, f, 8), 0x100, hart);
        const auto result = isa::execute_instruction(p);
        const bool taken = f == 1 || f == 5 || f == 7;
        assert(result.branch.valid && result.branch.taken == taken);
        assert(result.branch.next_pc == (taken ? 0x108U : 0x104U));
        p.predicted_taken = taken; p.predicted_pc = result.branch.next_pc;
        assert(!isa::execute_instruction(p).branch.mispredicted);
        p.predicted_pc ^= 4U;
        assert(isa::execute_instruction(p).branch.mispredicted); // Target mismatch alone.
    }
    auto jalr = isa::decode_instruction(immediate_word(3, 1, 1, 0, 0x67), 0xfffffffcU, hart);
    const auto jumped = isa::execute_instruction(jalr, producer(1, 34));
    assert(jumped.branch.taken && jumped.branch.target == 34); // Clear bit zero of 34+1.
    assert(jumped.instruction.result == 0); // Wrapping link PC+4.
    assert(hart.read_register(3) == 0 && hart.program_counter() == 0);
}

// Prove result visibility, predictor-training timing, bubble propagation and
// illegal-ALU parking. Simulate decode latching before EX during falling so EX
// must train from its saved instruction PC, never from a newly replaced input.
void check_stage() {
    isa::Hart hart(0);
    hart.write_register(1, 1); hart.write_register(2, 1);
    hart.set_program_counter(0x200);
    Latch input, output, wb;
    isa::PipelineControl control;
    isa::ExecuteStage stage(hart, input, output, wb, control);
    auto branch = isa::decode_instruction(branch_word(1, 2, 0, 8), 0x100, hart);
    input.write_next(branch); input.latch();
    assert(!hart.branch_predictor().predict(0x100));
    stage.rising_edge();
    assert(!output.current().valid && control.redirect && control.redirect_pc == 0x108);
    assert(hart.branch_predictor().history(0x100) == 0 && hart.program_counter() == 0x200);
    auto replacement = isa::decode_instruction(immediate_word(3, 0, 7), 0x104, hart);
    input.write_next(replacement); input.latch();
    stage.falling_edge();
    assert(output.current().valid && output.current().pc == 0x100);
    assert(hart.branch_predictor().history(0x100) == 1 && !hart.branch_predictor().history(0x104));
    assert(hart.program_counter() == 0x200); // Fetch alone commits redirects.
    input.write_next({}); input.latch(); stage.rising_edge(); stage.falling_edge();
    assert(!output.current().valid && !control.redirect && !control.execute_stall);
    replacement.aluop = 255;
    input.write_next(replacement); input.latch(); stage.rising_edge();
    assert(control.execute_fault && hart.status() == isa::HartStatus::running);
    stage.falling_edge();
    assert(!output.current().valid && hart.status() == isa::HartStatus::illegal_instruction);
}

// Test double for future Part VI: publish completed load data in MEM/WB and
// record stores. It performs no production-memory implementation for Part VI.
class TestMemory final : public isa::PipelineStage {
public:
    TestMemory(const Latch& input, Latch& output) : input_(input), output_(output) {}
    void rising_edge() override {
        auto next = input_.current();
        if (next.valid && next.kind == isa::InstructionKind::load) next.result = 41;
        if (next.valid && next.kind == isa::InstructionKind::store)
            stores.emplace_back(next.result, next.displacement_or_store_value);
        output_.write_next(next);
    }
    void falling_edge() override { output_.latch(); }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> stores;
private:
    const Latch& input_;
    Latch& output_;
};

// Test double for future Part VII: capture WB on rising and write GPR on falling.
class TestWriteback final : public isa::PipelineStage {
public:
    TestWriteback(isa::Hart& hart, const Latch& input) : hart_(hart), input_(input) {}
    void rising_edge() override { pending_ = input_.current(); }
    void falling_edge() override {
        if (isa::writes_register(pending_)) hart_.write_register(pending_.rd, pending_.result);
    }
private:
    isa::Hart& hart_;
    const Latch& input_;
    PipelineInstruction pending_{};
};

// Observe only this stage's owned latch/PC after the rising barrier. Recovery
// signals are stable for all falling-edge readers; counters are read after join.
class Probe final : public isa::PipelineStage {
public:
    Probe(isa::PipelineStage& stage, Latch& output, isa::PipelineControl& control,
          isa::Hart* fetch_hart = nullptr)
        : stage_(stage), output_(output), control_(control), hart_(fetch_hart) {}
    void rising_edge() override { stage_.rising_edge(); }
    void falling_edge() override {
        const auto before = output_.current();
        const auto pc = hart_ ? hart_->program_counter() : 0;
        stage_.falling_edge();
        if (control_.redirect) { ++flushes; assert(!output_.current().valid); }
        else if (control_.decode_stall && !control_.execute_stall) {
            ++load_stalls;
            if (hart_) {
                assert(hart_->program_counter() == pc);
                assert(output_.current().inst == before.inst && output_.current().pc == before.pc);
            } else assert(!output_.current().valid);
        }
    }
    std::uint32_t load_stalls{}, flushes{};
private:
    isa::PipelineStage& stage_;
    Latch& output_;
    isa::PipelineControl& control_;
    isa::Hart* hart_;
};

// Disable caches/MMU for instruction-stream tests so the test focuses on stages.
isa::Config test_config() {
    isa::Config config; config.cache_levels = 0; config.mmu = isa::Toggle::off;
    return config;
}

// Run real F/D/E in five synchronized threads with the two narrowly scoped
// memory/writeback doubles above. NOP padding keeps fixed-cycle tests bounded.
class Pipeline {
public:
    Pipeline(const std::vector<std::uint32_t>& words, std::size_t rows = 8,
             std::uint8_t initial = 0, std::size_t ram = 4096, std::uint32_t entry = 0)
        : config_(test_config()), machine_(ram, 1, false, rows, initial), memory_(machine_, config_),
          fetch_(memory_, 0, fd_, &control_),
          decode_(machine_.hart(0), fd_, de_, true, true, &control_, &de_, &mw_),
          execute_(machine_.hart(0), de_, em_, mw_, control_), mem(em_, mw_),
          wb_(machine_.hart(0), mw_), fprobe(fetch_, fd_, control_, &machine_.hart(0)),
          dprobe(decode_, de_, control_) {
        assert(words.size() * 4 <= ram);
        auto bytes = machine_.memory(0, ram);
        for (std::size_t offset = 0; offset < ram; offset += 4) {
            const auto word = offset / 4 < words.size() ? words[offset / 4] : 0x13U;
            for (unsigned b = 0; b < 4; ++b)
                bytes[offset + b] = static_cast<std::byte>((word >> (b * 8U)) & 0xffU);
        }
        machine_.hart(0).set_program_counter(entry);
    }
    void run(std::size_t cycles = 16) {
        isa::PipelineClock({&fprobe, &dprobe, &execute_, &mem, &wb_}).run(cycles);
    }
    isa::Hart& hart() { return machine_.hart(0); }
private:
    isa::Config config_;
    isa::Machine machine_;
    isa::MemorySystem memory_;
    isa::PipelineControl control_;
    Latch fd_, de_, em_, mw_;
    isa::FetchStage fetch_;
    isa::DecodeStage decode_;
    isa::ExecuteStage execute_;
public:
    TestMemory mem;
private:
    TestWriteback wb_;
public:
    Probe fprobe, dprobe;
};

// Verify overlapping dependencies, exact load stalls, prediction recovery in
// both directions, jumps, and squash of wrong-path faults under the real clock.
void check_pipeline() {
    Pipeline forward({immediate_word(1, 0, 10), immediate_word(1, 1, 1),
        register_word(2, 1, 1), immediate_word(3, 1, 2), register_word(4, 1, 2)});
    forward.run();
    assert(forward.hart().read_register(1) == 11 && forward.hart().read_register(2) == 22);
    assert(forward.hart().read_register(3) == 13 && forward.hart().read_register(4) == 33);
    assert(forward.fprobe.load_stalls == 0);

    Pipeline wb_read({immediate_word(1, 0, 10), 0x13, 0x13, immediate_word(5, 1, 1)});
    wb_read.run(); assert(wb_read.hart().read_register(5) == 11);

    Pipeline load({immediate_word(1, 0, 0, 2, 3), immediate_word(2, 1, 1),
        register_word(3, 2, 1), 0x00302223U}); // SW x3,4(x0).
    load.run();
    assert(load.fprobe.load_stalls == 1 && load.dprobe.load_stalls == 1);
    assert(load.hart().read_register(1) == 41 && load.hart().read_register(2) == 42);
    assert(load.hart().read_register(3) == 83);
    assert(load.mem.stores.size() == 1 && load.mem.stores[0] == std::make_pair(4U, 83U));
    assert(load.hart().program_counter() == 60 && load.hart().read_csr(isa::Csr::cycle) == 15);
    assert(load.hart().read_csr(isa::Csr::instret) == 15);

    Pipeline load_store({immediate_word(1, 0, 0, 2, 3), 0x00102223U});
    load_store.run(); assert(load_store.fprobe.load_stalls == 1);
    assert(load_store.mem.stores[0] == std::make_pair(4U, 41U));
    Pipeline false_use({immediate_word(1, 0, 0, 2, 3), immediate_word(2, 0, 1)});
    false_use.run(); assert(false_use.fprobe.load_stalls == 0);
    assert(false_use.hart().read_register(2) == 1);
    Pipeline zero_load({immediate_word(0, 0, 0, 2, 3), immediate_word(2, 0, 1)});
    zero_load.run(); assert(zero_load.fprobe.load_stalls == 0 && zero_load.hart().read_register(2) == 1);

    const std::vector<std::uint32_t> branch_program{immediate_word(1, 0, 1),
        branch_word(1, 1, 0, 12), immediate_word(2, 0, 99), immediate_word(3, 0, 88),
        immediate_word(4, 0, 7)};
    Pipeline mispredict(branch_program); mispredict.run();
    assert(mispredict.fprobe.flushes == 1 && mispredict.dprobe.flushes == 1);
    assert(mispredict.hart().read_register(2) == 0 && mispredict.hart().read_register(3) == 0);
    assert(mispredict.hart().read_register(4) == 7 && mispredict.hart().branch_predictor().history(4) == 1);
    Pipeline correct(branch_program, 8, 3); correct.run();
    assert(correct.fprobe.flushes == 0 && correct.dprobe.flushes == 0);
    assert(correct.hart().read_register(4) == 7);

    std::vector<std::uint32_t> not_taken(66, 0x13);
    not_taken[0] = branch_word(0, 0, 1, 256); not_taken[1] = immediate_word(1, 0, 7);
    not_taken[64] = immediate_word(3, 0, 99); not_taken[65] = immediate_word(4, 0, 88);
    Pipeline recover(not_taken, 8, 3); recover.run();
    assert(recover.fprobe.flushes == 1 && recover.hart().read_register(1) == 7);
    assert(recover.hart().read_register(3) == 0 && recover.hart().read_register(4) == 0);

    for (const auto rows : {0U, 8U}) {
        Pipeline jump({0x00c000efU, immediate_word(2, 0, 99), immediate_word(3, 0, 88),
            immediate_word(4, 1, 1)}, rows);
        jump.run();
        assert(jump.hart().read_register(1) == 4 && jump.hart().read_register(4) == 5);
        assert(jump.hart().read_register(2) == 0 && jump.hart().read_register(3) == 0);
        assert(jump.fprobe.flushes == (rows == 0 ? 1U : 0U));
    }
    Pipeline indirect({immediate_word(5, 0, 17), immediate_word(1, 5, 0xfff, 0, 0x67),
        immediate_word(2, 0, 99), immediate_word(3, 0, 88), immediate_word(4, 1, 1)});
    indirect.run(); assert(indirect.fprobe.flushes == 1);
    assert(indirect.hart().read_register(1) == 8 && indirect.hart().read_register(4) == 9);

    std::vector<std::uint32_t> speculative(16, 0x13);
    speculative[0] = immediate_word(4, 0, 7);
    speculative[14] = branch_word(0, 0, 0, 0xffffffc8U); // PC 56 -> 0.
    speculative[15] = 0xffffffffU; // Wrong-path decode fault; next fetch at 64 also faults.
    Pipeline fault_squash(speculative, 8, 0, 64, 56); fault_squash.run(8);
    assert(fault_squash.hart().status() == isa::HartStatus::running);
    assert(fault_squash.hart().read_register(4) == 7 && fault_squash.fprobe.flushes == 1);

    // A predicted target can fault while the older branch is still in decode.
    // The fetch fault must remain speculative until EX can squash that marker.
    Pipeline predicted_fault({branch_word(0, 0, 1, 128), immediate_word(1, 0, 7)}, 8, 3, 64);
    predicted_fault.run(8);
    assert(predicted_fault.hart().status() == isa::HartStatus::running);
    assert(predicted_fault.hart().read_register(1) == 7 && predicted_fault.fprobe.flushes == 1);
    Pipeline real_fault({}, 8, 0, 64, 64); real_fault.run(5);
    assert(real_fault.hart().status() == isa::HartStatus::access_fault);
    assert(real_fault.hart().read_csr(isa::Csr::instret) == 0);
}
} // namespace

// Run literal vectors, independent flag/comparison oracles, and threaded tests.
int main() {
    check_alu();
    constexpr std::array boundaries{0U, 1U, 2U, 0x7fffffffU, 0x80000000U, 0x80000001U, 0xfffffffeU, 0xffffffffU};
    for (const auto a : boundaries) for (const auto b : boundaries) check_flags(a, b);
    std::uint32_t random = 0x12345678U;
    for (std::uint32_t n = 0; n < 10000; ++n) {
        random = random * 1664525U + 1013904223U; const auto a = random;
        random = random * 1664525U + 1013904223U; check_flags(a, random);
    }
    check_execute();
    check_stage();
    for (std::uint32_t repeat = 0; repeat < 10; ++repeat) check_pipeline();
}
