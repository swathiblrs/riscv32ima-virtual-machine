#include "pipeline/decode.hpp"
#include "pipeline/fetch.hpp"
#include <array>
#include <cassert>
#include <cstdint>

namespace {
// Encode independent R/I/S/B/J test vectors from their architectural fields.
constexpr std::uint32_t r(std::uint32_t f7, std::uint32_t f3, std::uint32_t op = 0x33) {
    return (f7 << 25U) | (2U << 20U) | (1U << 15U) | (f3 << 12U) | (3U << 7U) | op;
}
constexpr std::uint32_t i(std::uint32_t imm, std::uint32_t f3, std::uint32_t op = 0x13) {
    return ((imm & 4095U) << 20U) | (1U << 15U) | (f3 << 12U) | (3U << 7U) | op;
}
constexpr std::uint32_t s(std::uint32_t imm, std::uint32_t f3) {
    return ((imm & 0xfe0U) << 20U) | (2U << 20U) | (1U << 15U) |
        (f3 << 12U) | ((imm & 31U) << 7U) | 0x23U;
}
constexpr std::uint32_t b(std::uint32_t imm, std::uint32_t f3) {
    return ((imm & 0x1000U) << 19U) | ((imm & 0x7e0U) << 20U) |
        (2U << 20U) | (1U << 15U) | (f3 << 12U) |
        ((imm & 30U) << 7U) | ((imm & 0x800U) >> 4U) | 0x63U;
}
constexpr std::uint32_t j(std::uint32_t imm) {
    return ((imm & 0x100000U) << 11U) | ((imm & 0x7feU) << 20U) |
        ((imm & 0x800U) << 9U) | (imm & 0xff000U) | (3U << 7U) | 0x6fU;
}
} // namespace

// Cover each instruction family, immediate bit boundary, extension toggle,
// reserved encoding, and phase visibility without relying on an ELF toolchain.
int main() {
    isa::Hart hart(0);
    hart.write_register(1, 0x12345678U); hart.write_register(2, 0x87654321U);
    const auto decode = [&hart](std::uint32_t word) {
        return isa::decode_instruction(word, 0x1000, hart);
    };
    constexpr std::array ops{isa::AluOp::Add, isa::AluOp::LeftShift, isa::AluOp::Sub,
        isa::AluOp::Sub, isa::AluOp::Xor, isa::AluOp::RightShiftL, isa::AluOp::Or, isa::AluOp::And};
    constexpr std::array mops{isa::AluOp::Mul, isa::AluOp::Mul, isa::AluOp::Mul,
        isa::AluOp::Mul, isa::AluOp::Div, isa::AluOp::DivU, isa::AluOp::Rem, isa::AluOp::RemU};
    for (std::uint32_t f = 0; f < 8; ++f) {
        auto d = decode(r(0, f));
        assert(!d.illegal && d.format == isa::InstructionFormat::R);
        assert(d.left == 0x12345678U && d.right == 0x87654321U && d.rd == 3);
        assert(d.aluop == static_cast<std::uint8_t>(ops[f]));
        d = decode(i((f == 1 || f == 5) ? 31U : 0xfffU, f));
        assert(!d.illegal && d.format == isa::InstructionFormat::I);
        assert(d.right == ((f == 1 || f == 5) ? 31U : 0xffffffffU));
        assert(!decode(r(1, f)).illegal && decode(r(1, f)).funct3 == f);
        assert(decode(r(1, f)).aluop == static_cast<std::uint8_t>(mops[f]));
        assert(isa::decode_instruction(r(1, f), 0, hart, false).illegal);
    }
    assert(decode(r(32, 0)).aluop == static_cast<std::uint8_t>(isa::AluOp::Sub));
    assert(decode(r(32, 5)).aluop == static_cast<std::uint8_t>(isa::AluOp::RightShiftA));
    assert(decode(i(0x41f, 5)).aluop == static_cast<std::uint8_t>(isa::AluOp::RightShiftA));
    assert(decode(r(32, 1)).illegal && decode(r(2, 0)).illegal);
    assert(decode(i(0x20, 1)).illegal && decode(i(0x800, 5)).illegal);
    for (const auto imm : {0U, 1U, 0x7ffU, 0x800U, 0xfffU}) {
        assert(decode(i(imm, 0)).right == isa::sign_extend(imm, 11));
        for (std::uint32_t f = 0; f < 3; ++f) {
            const auto d = decode(s(imm, f));
            assert(!d.illegal && d.rd == 0 && d.memop == (5U + f));
            assert(d.format == isa::InstructionFormat::S && d.right == isa::sign_extend(imm, 11));
            assert(d.displacement_or_store_value == 0x87654321U);
        }
    }
    for (std::uint32_t f = 0; f < 8; ++f) {
        const auto d = decode(i(0xfff, f, 3));
        assert(d.illegal == (f == 3 || f >= 6));
        if (!d.illegal) assert(d.memop == (f & 3U) + 1U && d.right == 0xffffffffU);
        if (!d.illegal) assert(d.aluop == static_cast<std::uint8_t>(isa::AluOp::Add));
        assert(decode(s(0, f)).illegal == (f > 2));
        for (const auto imm : {0U, 2U, 0x7feU, 0x800U, 0xffeU, 0x1000U, 0x1ffeU}) {
            const auto branch = decode(b(imm, f));
            assert(branch.illegal == (f == 2 || f == 3));
            assert(branch.immediate == isa::sign_extend(imm, 12));
            assert(branch.rd == 0 && branch.left == 0x12345678U && branch.right == 0x87654321U);
            assert(branch.aluop == static_cast<std::uint8_t>(isa::AluOp::Sub));
        }
    }
    for (const auto imm : {0U, 2U, 0x7feU, 0x800U, 0xff000U, 0x100000U, 0x1ffffeU}) {
        const auto d = decode(j(imm));
        assert(!d.illegal && d.format == isa::InstructionFormat::J);
        assert(d.immediate == isa::sign_extend(imm, 20) && d.pc == 0x1000);
    }
    assert(decode(0xabcde1b7).right == 0xabcde000U); // LUI x3.
    assert(decode(0xabcde1b7).left == 0);
    assert(decode(0xabcde197).left == 0x1000); // AUIPC uses latched PC.
    assert(!decode(i(0xfff, 0, 0x67)).illegal);
    assert(decode(i(0, 1, 0x67)).illegal);
    for (const auto f : {1U, 2U, 3U, 5U, 6U, 7U}) {
        const auto d = decode(i(0x180, f, 0x73)); // SATP is writable.
        assert(!d.illegal && d.csr == 0x180 && d.rd == 3);
        assert(d.left == (f < 4 ? 0x12345678U : 1U));
        assert(decode(i(0xf14, f, 0x73)).illegal); // All nonzero sources write RO CSR.
    }
    for (const auto csr : {0xf14U, 0xc00U, 0xc01U, 0xc02U, 0xc80U, 0xc81U, 0xc82U}) {
        for (const auto f : {2U, 3U, 6U, 7U})
            assert(!decode((csr << 20U) | (f << 12U) | 0x73U).illegal);
        assert(decode((csr << 20U) | (1U << 12U) | 0x73U).illegal);
    }
    assert(decode(i(0x181, 2, 0x73)).illegal);
    assert(!decode(0x73).illegal && decode(0x73).kind == isa::InstructionKind::ecall);
    assert(!decode(0x100073).illegal && decode(0x100073).kind == isa::InstructionKind::alu);
    assert(decode(0x8073).illegal && decode(0x173).illegal);
    for (const auto operands : {0U, 1U << 15U, 2U << 20U, (1U << 15U) | (2U << 20U)}) {
        assert(decode(0x12000073U | operands).kind == isa::InstructionKind::sfence);
        assert(decode(0x12000073U | operands).format == isa::InstructionFormat::I);
    }
    assert(!decode(0x0ff0000f).illegal); // FENCE.
    assert(decode(0x100f).illegal); // FENCE.I is outside requested extensions.
    for (const auto amo : {0U, 1U, 2U, 3U, 4U, 8U, 12U, 16U, 20U, 24U, 28U}) {
        for (std::uint32_t order = 0; order < 4; ++order) {
            auto word = r((amo << 2U) | order, 2, 0x2f);
            if (amo == 2) word &= ~(31U << 20U); // LR requires rs2=x0.
            const auto d = decode(word);
            assert(!d.illegal && d.left == 0x12345678U && d.right == 0);
            assert(d.memop == (amo == 2 ? 3 : 7));
            assert(isa::decode_instruction(word, 0, hart, true, false).illegal);
        }
    }
    assert(decode(r(2U << 2U, 2, 0x2f)).illegal); // LR with nonzero rs2.
    assert(decode(r(5U << 2U, 2, 0x2f)).illegal);
    assert(decode(0).illegal && decode(0xffffffffU).illegal);
    assert(decode(0x13).left == 0 && decode(0x13).rd == 0); // Actual NOP is valid.

    isa::PipelineRegister<isa::PipelineInstruction> input, output;
    isa::DecodeStage stage(hart, input, output);
    isa::PipelineInstruction fetched;
    fetched.inst = i(0xfff, 0); fetched.pc = 0x1000; fetched.valid = true;
    input.write_next(fetched); input.latch(); stage.rising_edge();
    assert(!output.current().valid); // Decode remains invisible until falling.
    hart.write_register(1, 42); stage.falling_edge();
    assert(output.current().left == 0x12345678U); // Captured on rising.
    assert(hart.read_register(3) == 0); // Decode never writes destination registers.
    fetched.inst = 0xffffffffU; input.write_next(fetched); input.latch();
    stage.rising_edge(); assert(hart.status() == isa::HartStatus::running);
    stage.falling_edge(); assert(hart.status() == isa::HartStatus::illegal_instruction);
    assert(!output.current().valid); // Illegal input becomes an inert bubble.
    hart.restart(0x1000); fetched.inst = 0x13; input.write_next(fetched); input.latch();
    stage.rising_edge(); stage.falling_edge(); assert(output.current().valid);
    hart.park(isa::HartStatus::stopped); stage.rising_edge(); stage.falling_edge();
    assert(!output.current().valid && hart.status() == isa::HartStatus::stopped);

    // Fetch/decode integration proves AUIPC consumes its own PC, not PC+4.
    isa::Config config; config.cache_levels = 0;
    isa::Machine machine(16, 1); isa::MemorySystem memory(machine, config);
    auto bytes = machine.memory(0, 4);
    bytes[0] = std::byte{0x97}; bytes[1] = std::byte{0x11};
    bytes[2] = std::byte{0}; bytes[3] = std::byte{0};
    isa::FetchStage fetch(memory, 0, input);
    isa::DecodeStage integrated(machine.hart(0), input, output);
    fetch.rising_edge(); fetch.falling_edge(); integrated.rising_edge(); integrated.falling_edge();
    assert(output.current().left == 0 && output.current().right == 0x1000);
    assert(machine.hart(0).program_counter() == 4);

    // JALR must preserve register-relative operands, independently of its PC.
    const auto jalr = isa::decode_instruction(i(0xffc, 0, 0x67), 0x8000, hart);
    assert(jalr.format == isa::InstructionFormat::I && jalr.rd == 3);
    assert(jalr.left == hart.read_register(1) && jalr.right == 0xfffffffcU);
    for (std::uint32_t f = 0; f < 3; ++f)
        assert(decode(s(0, f)).aluop == static_cast<std::uint8_t>(isa::AluOp::Add));

    // Reserved OP, OP-IMM and LOAD encodings must still park the hart.
    const std::array excluded{r(2, 0), i(0x20, 1), i(0, 3, 0x03)};
    for (const auto word : excluded) {
        hart.restart(0x1000); fetched.inst = word;
        input.write_next(fetched); input.latch();
        stage.rising_edge(); assert(hart.status() == isa::HartStatus::running);
        stage.falling_edge();
        assert(hart.status() == isa::HartStatus::illegal_instruction);
        assert(!output.current().valid && output.current().memop == 0);
        assert(hart.read_register(3) == 0);
        hart.restart(0x1000); fetched.inst = i(1, 0); // Legal ADDI after restart.
        input.write_next(fetched); input.latch();
        stage.rising_edge(); stage.falling_edge();
        assert(hart.status() == isa::HartStatus::running && output.current().valid);
    }

    // Exact EBREAK is a valid NOP; nearby malformed encodings remain illegal.
    const auto ebreak = decode(0x00100073U);
    assert(ebreak.valid && !ebreak.illegal && ebreak.rd == 0 && ebreak.memop == 0);
    assert(!ebreak.writes_rd && !ebreak.uses_rs1 && !ebreak.uses_rs2);
    assert(ebreak.left == 0 && ebreak.right == 0 && ebreak.result == 0);
    assert(decode(0x001000f3U).illegal && decode(0x00108073U).illegal);
    const std::array<std::byte, 8> continuation{
        std::byte{0x73}, std::byte{0}, std::byte{0x10}, std::byte{0}, // EBREAK.
        std::byte{0x93}, std::byte{0x01}, std::byte{0x10}, std::byte{0}}; // ADDI x3,x0,1.
    memory.write(0, 4, continuation);
    for (std::uint32_t pc = 4; pc <= 8; pc += 4) {
        fetch.rising_edge(); fetch.falling_edge();
        integrated.rising_edge(); integrated.falling_edge();
        assert(machine.hart(0).status() == isa::HartStatus::running);
        assert(machine.hart(0).program_counter() == pc + 4);
        assert(output.current().valid && !output.current().illegal);
        if (pc == 4) assert(output.current().rd == 0 && !output.current().writes_rd);
        else assert(output.current().rd == 3 && output.current().right == 1);
    }
    assert(machine.hart(0).read_csr(isa::Csr::instret) == 3);

    // Literal machine words and expected constants avoid sharing immediate
    // reconstruction/sign extension logic between the decoder and its oracle.
    isa::Hart literal_hart(0);
    literal_hart.write_register(1, 0x11111111U);
    literal_hart.write_register(2, 0x22222222U);
    struct Vector {
        std::uint32_t word, immediate, left, right, store_or_displacement;
        isa::InstructionFormat format;
        std::uint8_t rd, memop;
    };
    constexpr std::array vectors{
        Vector{0xfff10093U, 0xffffffffU, 0x22222222U, 0xffffffffU, 0,
            isa::InstructionFormat::I, 1, 0}, // ADDI x1,x2,-1.
        Vector{0xfe20ae23U, 0xfffffffcU, 0x11111111U, 0xfffffffcU, 0x22222222U,
            isa::InstructionFormat::S, 0, 7}, // SW x2,-4(x1).
        Vector{0xfe208ee3U, 0xfffffffcU, 0x11111111U, 0x22222222U, 0xfffffffcU,
            isa::InstructionFormat::B, 0, 0}, // BEQ x1,x2,-4.
        Vector{0xffdff1efU, 0xfffffffcU, 0, 0, 0xfffffffcU,
            isa::InstructionFormat::J, 3, 0}, // JAL x3,-4.
        Vector{0xffc081e7U, 0xfffffffcU, 0x11111111U, 0xfffffffcU, 0,
            isa::InstructionFormat::I, 3, 0}, // JALR x3,-4(x1).
        Vector{0x800001b7U, 0x80000000U, 0, 0x80000000U, 0,
            isa::InstructionFormat::U, 3, 0}, // LUI x3,0x80000.
        Vector{0xfffff197U, 0xfffff000U, 0x1000, 0xfffff000U, 0,
            isa::InstructionFormat::U, 3, 0}}; // AUIPC x3,0xfffff.
    for (const auto& v : vectors) {
        const auto actual = isa::decode_instruction(v.word, 0x1000, literal_hart);
        assert(actual.valid && !actual.illegal && actual.inst == v.word && actual.pc == 0x1000);
        assert(actual.immediate == v.immediate && actual.format == v.format);
        assert(actual.left == v.left && actual.right == v.right);
        assert(actual.displacement_or_store_value == v.store_or_displacement);
        assert(actual.rd == v.rd && actual.memop == v.memop && actual.result == 0);
    }

    // Check every architectural source/destination index, including x0, while
    // proving pure decoding leaves the register file, PC, SATP, and status alone.
    literal_hart.set_program_counter(0x2000);
    literal_hart.write_csr(isa::Csr::satp, 0x12345);
    for (std::uint32_t reg = 0; reg < 32; ++reg)
        literal_hart.write_register(reg, 0xa0000000U + reg);
    for (std::uint32_t source = 0; source < 32; ++source) {
        for (std::uint32_t destination = 0; destination < 32; ++destination) {
            const auto other = 31U - source;
            const auto word = (other << 20U) | (source << 15U) | (destination << 7U) | 0x33U;
            const auto actual = isa::decode_instruction(word, 0x1000, literal_hart);
            assert(!actual.illegal && actual.rs1 == source && actual.rs2 == other);
            assert(actual.rd == destination && actual.funct3 == 0 && actual.funct7 == 0);
            assert(actual.left == (source == 0 ? 0 : 0xa0000000U + source));
            assert(actual.right == (other == 0 ? 0 : 0xa0000000U + other));
        }
    }
    for (std::uint32_t reg = 0; reg < 32; ++reg)
        assert(literal_hart.read_register(reg) == (reg == 0 ? 0 : 0xa0000000U + reg));
    assert(literal_hart.program_counter() == 0x2000);
    assert(literal_hart.read_csr(isa::Csr::satp) == 0x12345);
    assert(literal_hart.status() == isa::HartStatus::running);
}
