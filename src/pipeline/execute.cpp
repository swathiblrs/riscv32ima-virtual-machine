#include "pipeline/execute.hpp"
#include <bit>
#include <stdexcept>

namespace isa {
// Dispatch uses aluop alone. Unsigned 32-bit arithmetic wraps deliberately;
// the wide add retains bit 32 and computes both arithmetic carry conventions.
AluResult evaluate_alu(const AluOp operation, const std::uint32_t a,
                       const std::uint32_t b, const std::uint8_t funct3) {
    AluResult out{};
    const auto shift = b & 31U;
    const auto sa = std::bit_cast<std::int32_t>(a);
    const auto sb = std::bit_cast<std::int32_t>(b);
    switch (operation) {
    case AluOp::Add: case AluOp::Sub: {
        const bool subtract = operation == AluOp::Sub;
        const auto addend = subtract ? static_cast<std::uint32_t>(~b) : b;
        const auto wide = std::uint64_t{a} + std::uint64_t{addend} +
                          static_cast<std::uint64_t>(subtract);
        out.value = static_cast<std::uint32_t>(wide);
        out.flags.carry = ((wide >> 32U) & 1U) != 0;
        const auto signs = subtract ? (a ^ b) : ~(a ^ b);
        out.flags.overflow = ((signs & (a ^ out.value)) >> 31U) != 0;
        break;
    }
    case AluOp::Mul: {
        // Sign-extend only signed operands. Unsigned multiplication preserves
        // the two's-complement product bits modulo 2^64.
        const auto left = funct3 == 1 || funct3 == 2
            ? static_cast<std::uint64_t>(sa) : std::uint64_t{a};
        const auto right = funct3 == 1
            ? static_cast<std::uint64_t>(sb) : std::uint64_t{b};
        const auto product = left * right;
        out.value = static_cast<std::uint32_t>(funct3 == 0 ? product : product >> 32U);
        break;
    }
    case AluOp::Div:
        if (b == 0) out.value = 0xffffffffU;
        else if (a == 0x80000000U && b == 0xffffffffU) out.value = a;
        else out.value = static_cast<std::uint32_t>(sa / sb);
        break;
    case AluOp::DivU: out.value = b == 0 ? 0xffffffffU : a / b; break;
    case AluOp::Rem:
        if (b == 0) out.value = a;
        else if (a == 0x80000000U && b == 0xffffffffU) out.value = 0;
        else out.value = static_cast<std::uint32_t>(sa % sb);
        break;
    case AluOp::RemU: out.value = b == 0 ? a : a % b; break;
    case AluOp::LeftShift: out.value = a << shift; break;
    case AluOp::RightShiftL: out.value = a >> shift; break;
    case AluOp::RightShiftA: {
        // Construct sign fill using unsigned bits, without host signed shifts.
        const auto sign = 0U - (a >> 31U);
        const auto fill = shift == 0 ? 0U : sign << (32U - shift);
        out.value = (a >> shift) | fill;
        break;
    }
    case AluOp::Or: out.value = a | b; break;
    case AluOp::Xor: out.value = a ^ b; break;
    case AluOp::And: out.value = a & b; break;
    default: throw std::invalid_argument("unknown ALU operation");
    }
    out.flags.negative = (out.value >> 31U) != 0;
    out.flags.zero = out.value == 0;
    // C/V remain false for non-additive operations; no previous flags leak in.
    return out;
}

// The six conditions use only flags produced by SUB, including overflow cases.
bool branch_condition(const std::uint8_t f, const Nzcv& flags) {
    switch (f) {
    case 0: return flags.zero;
    case 1: return !flags.zero;
    case 4: return flags.negative != flags.overflow;
    case 5: return flags.negative == flags.overflow;
    case 6: return !flags.carry;
    case 7: return flags.carry;
    default: throw std::invalid_argument("reserved branch condition");
    }
}

// A bubble, fault, store, branch, or x0 write must never forward a value.
bool writes_register(const PipelineInstruction& p) noexcept {
    return p.valid && !p.illegal && !p.fetch_fault && p.writes_rd && p.rd != 0;
}

// Dependencies use decoded source-use bits rather than raw immediate bit fields.
bool depends_on(const PipelineInstruction& consumer,
                const PipelineInstruction& producer) noexcept {
    return consumer.valid && writes_register(producer) &&
        ((consumer.uses_rs1 && consumer.rs1 == producer.rd) ||
         (consumer.uses_rs2 && consumer.rs2 == producer.rd));
}

// WB's completed data can be used in decode even before its GPR write on falling.
void bypass_writeback(PipelineInstruction& d, const PipelineInstruction& wb) noexcept {
    if (!writes_register(wb)) return;
    if (d.uses_rs1 && d.rs1 == wb.rd) d.left = wb.result;
    if (d.uses_rs2 && d.rs2 == wb.rd) {
        if (d.kind == InstructionKind::store || d.kind == InstructionKind::atomic)
            d.displacement_or_store_value = wb.result;
        else d.right = wb.result;
    }
}

namespace {
struct Operand { std::uint32_t value{}; bool wait{}; };

// The nearer match wins even when its data is not ready. Never fall back to an
// older WB value for the same register, and never forward a LOAD's address.
Operand forwarded(const std::uint8_t source, const std::uint32_t fallback,
                  const PipelineInstruction& near, const PipelineInstruction& far) {
    if (source == 0) return {};
    if (writes_register(near) && near.rd == source) {
        const bool ready = near.kind == InstructionKind::alu ||
            near.kind == InstructionKind::jal || near.kind == InstructionKind::jalr;
        return {near.result, !ready};
    }
    if (writes_register(far) && far.rd == source) return {far.result, false};
    return {fallback, false};
}
} // namespace

// Pure execute consumes stable latches and never changes registers, PC, memory,
// or prediction state. Branch recovery is prepared for the falling phase.
ExecutionResult execute_instruction(const PipelineInstruction& input,
    const PipelineInstruction& near, const PipelineInstruction& far) {
    ExecutionResult out{};
    if (!input.valid) return out;
    if (input.fetch_fault) { out.fault = input.fault_status; return out; }
    if (input.illegal) { out.illegal = true; return out; }
    auto p = input;
    Operand left{p.left, false}, right{p.right, false};
    if (p.uses_rs1) left = forwarded(p.rs1, p.left, near, far);
    if (p.uses_rs2) {
        const bool store = p.kind == InstructionKind::store || p.kind == InstructionKind::atomic;
        right = forwarded(p.rs2, store ? p.displacement_or_store_value : p.right, near, far);
        if (store) p.displacement_or_store_value = right.value;
        else p.right = right.value;
    }
    if (left.wait || right.wait) { out.stalled = true; return out; }
    p.left = left.value;
    try {
        const auto result = evaluate_alu(static_cast<AluOp>(p.aluop), p.left, p.right, p.funct3);
        p.result = result.value;
        p.flags = result.flags;
        // Comparisons are a post-ALU interpretation of SUB's flags. No extra
        // ALU enum or opcode-based ALU dispatch is needed for SLT/SLTU.
        if (p.comparison != Comparison::none) {
            p.result = static_cast<std::uint32_t>(p.comparison == Comparison::signed_less
                ? p.flags.negative != p.flags.overflow : !p.flags.carry);
        }
        if (p.kind == InstructionKind::branch || p.kind == InstructionKind::jal ||
            p.kind == InstructionKind::jalr) {
            auto& branch = out.branch;
            branch.valid = true;
            branch.taken = p.kind == InstructionKind::branch ? branch_condition(p.funct3, p.flags) : true;
            branch.target = p.kind == InstructionKind::jalr ? result.value & ~1U
                : p.pc + p.displacement_or_store_value;
            branch.next_pc = branch.taken ? branch.target : p.pc + 4U;
            branch.mispredicted = branch.taken != p.predicted_taken || branch.next_pc != p.predicted_pc;
            if (p.kind != InstructionKind::branch) p.result = p.pc + 4U; // Link address.
        }
    } catch (const std::invalid_argument&) {
        out.branch = {}; out.illegal = true; return out; // Never throw from a stage thread.
    }
    out.instruction = p;
    return out;
}

// Bind this HART's four latch boundaries and the per-HART phase-control packet.
ExecuteStage::ExecuteStage(Hart& hart, const PipelineRegister<PipelineInstruction>& input,
    PipelineRegister<PipelineInstruction>& output,
    const PipelineRegister<PipelineInstruction>& writeback, PipelineControl& control)
    : hart_(hart), input_(input), output_(output), writeback_(writeback), control_(control) {}

// Only current latches are read. EX's signals are consumed by F/D after the
// compute barrier; they do not modify any other stage's latch during rising.
void ExecuteStage::rising_edge() {
    const auto system = [](const PipelineInstruction& p) {
        return p.valid && (p.kind == InstructionKind::ecall || p.kind == InstructionKind::csr ||
                           p.kind == InstructionKind::sfence || p.kind == InstructionKind::fence);
    };
    control_.serialize = system(input_.current()) || system(output_.current()) ||
                         system(writeback_.current());
    pending_ = execute_instruction(input_.current(), output_.current(), writeback_.current());
    if (control_.precise_faults && (pending_.illegal || pending_.fault)) {
        pending_.instruction = input_.current();
        pending_.instruction.fetch_fault = pending_.fault.has_value();
        pending_.instruction.illegal = pending_.illegal;
        if (pending_.fault) pending_.instruction.fault_status = *pending_.fault;
    }
    control_.execute_stall = pending_.stalled;
    control_.execute_fault = pending_.illegal || pending_.fault.has_value();
    control_.redirect = pending_.branch.valid && pending_.branch.mispredicted;
    control_.redirect_pc = pending_.branch.next_pc;
    output_.write_next(pending_.instruction);
}

// Predictor writes are phase-separated from fetch's rising-edge lookups.
void ExecuteStage::falling_edge() {
    if (control_.memory_fault) {
        output_.write_next({}); output_.latch(); return;
    }
    if (control_.memory_stall) return;
    output_.latch();
    if (pending_.branch.valid) hart_.branch_predictor().update(pending_.instruction.pc, pending_.branch.taken);
    if (control_.precise_faults) return;
    if (pending_.fault) hart_.park(*pending_.fault);
    else if (pending_.illegal) hart_.park(HartStatus::illegal_instruction);
}

// Caller must wait for the falling barrier (PipelineClock::run joins threads).
const ExecutionResult& ExecuteStage::outcome() const noexcept { return pending_; }
} // namespace isa
