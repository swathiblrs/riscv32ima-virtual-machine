#include "pipeline/decode.hpp"
#include "pipeline/execute.hpp"

namespace isa {
// Extract register fields and reconstruct immediates explicitly. Legality checks
// include reserved funct fields so malformed encodings cannot alias valid ops.
PipelineInstruction decode_instruction(const std::uint32_t word,
    const std::uint32_t pc, const Hart& hart, const bool enable_m,
    const bool enable_a) {
    PipelineInstruction d{};
    d.inst = word; d.pc = pc; d.predicted_pc = pc + 4U; d.valid = true;
    d.rd = static_cast<std::uint8_t>((word >> 7U) & 31U);
    d.rs1 = static_cast<std::uint8_t>((word >> 15U) & 31U);
    d.rs2 = static_cast<std::uint8_t>((word >> 20U) & 31U);
    d.funct3 = static_cast<std::uint8_t>((word >> 12U) & 7U);
    d.funct7 = static_cast<std::uint8_t>(word >> 25U);
    const auto f = d.funct3;
    const auto op = word & 127U;
    const auto set_op = [&d](AluOp alu) { d.aluop = static_cast<std::uint8_t>(alu); };
    d.immediate = sign_extend(word >> 20U, 11);
    switch (op) {
    case 0x37: case 0x17: // U: LUI is 0+imm; AUIPC uses this instruction's PC.
        d.format = InstructionFormat::U;
        d.writes_rd = true; d.right = sign_extend(word & 0xfffff000U, 31);
        d.immediate = d.right; d.left = op == 0x17 ? pc : 0; break;
    case 0x6f: // J immediate is 20|10:1|11|19:12, with implicit low zero.
        d.format = InstructionFormat::J;
        d.kind = InstructionKind::jal; d.writes_rd = true;
        d.immediate = sign_extend(((word >> 31U) << 20U) |
            (((word >> 21U) & 1023U) << 1U) | (((word >> 20U) & 1U) << 11U) |
            (word & 0xff000U), 20);
        d.displacement_or_store_value = d.immediate; break;
    case 0x67:
        d.kind = InstructionKind::jalr; d.writes_rd = d.uses_rs1 = true;
        d.right = d.immediate; d.illegal = f != 0; break;
    case 0x63:
        d.format = InstructionFormat::B;
        d.kind = InstructionKind::branch; d.uses_rs1 = d.uses_rs2 = true;
        d.immediate = sign_extend(((word >> 31U) << 12U) |
            (((word >> 7U) & 1U) << 11U) | (((word >> 25U) & 63U) << 5U) |
            (((word >> 8U) & 15U) << 1U), 12);
        d.displacement_or_store_value = d.immediate;
        set_op(AluOp::Sub); d.illegal = f == 2 || f == 3; break;
    case 0x03:
        set_op(AluOp::Add); // LOAD always computes base + signed offset.
        d.kind = InstructionKind::load; d.uses_rs1 = d.writes_rd = true;
        d.right = d.immediate; d.illegal = !(f <= 2 || f == 4 || f == 5);
        d.memop = static_cast<std::uint8_t>((f & 3U) + 1U); break;
    case 0x23:
        set_op(AluOp::Add); // STORE uses the same address-generation path.
        d.format = InstructionFormat::S;
        d.kind = InstructionKind::store; d.uses_rs1 = d.uses_rs2 = true;
        d.immediate = sign_extend(((word >> 25U) << 5U) | ((word >> 7U) & 31U), 11);
        d.right = d.immediate; d.displacement_or_store_value = hart.read_register(d.rs2);
        d.memop = static_cast<std::uint8_t>(4U | (f + 1U)); d.illegal = f > 2; break;
    case 0x13: case 0x33: {
        d.format = op == 0x33 ? InstructionFormat::R : InstructionFormat::I;
        d.uses_rs1 = d.writes_rd = true; d.uses_rs2 = op == 0x33;
        d.right = op == 0x13 ? d.immediate : hart.read_register(d.rs2);
        if (op == 0x33 && d.funct7 == 1) {
            d.illegal = !enable_m; // funct3 selects the multiply variant in execute.
            constexpr AluOp mops[]{AluOp::Mul, AluOp::Mul, AluOp::Mul, AluOp::Mul,
                AluOp::Div, AluOp::DivU, AluOp::Rem, AluOp::RemU};
            set_op(mops[f]); break;
        }
        constexpr AluOp ops[]{AluOp::Add, AluOp::LeftShift, AluOp::Sub,
            AluOp::Sub, AluOp::Xor, AluOp::RightShiftL, AluOp::Or, AluOp::And};
        set_op(ops[f]); // Checkpoint 5 requires SLT[U]/SLTI[U], using SUB flags.
        if (f == 2 || f == 3) d.comparison = f == 2 ? Comparison::signed_less : Comparison::unsigned_less;
        if (op == 0x33) {
            d.illegal = d.illegal || !(d.funct7 == 0 || (d.funct7 == 32 && (f == 0 || f == 5)));
            if (d.funct7 == 32) set_op(f == 0 ? AluOp::Sub : AluOp::RightShiftA);
        } else if (f == 1 || f == 5) {
            d.illegal = !(d.funct7 == 0 || (f == 5 && d.funct7 == 32));
            d.right &= 31U;
            if (d.funct7 == 32) set_op(AluOp::RightShiftA);
        }
        break;
    }
    case 0x2f: {
        d.format = InstructionFormat::R;
        d.kind = InstructionKind::atomic; d.uses_rs1 = d.writes_rd = true;
        const auto amo = word >> 27U;
        d.uses_rs2 = amo != 2;
        d.memop = static_cast<std::uint8_t>(amo == 2 ? 3 : 7);
        d.displacement_or_store_value = hart.read_register(d.rs2);
        d.illegal = !enable_a || f != 2 || !(amo == 0 || amo == 1 || amo == 2 ||
            amo == 3 || amo == 4 || amo == 8 || amo == 12 || amo == 16 ||
            amo == 20 || amo == 24 || amo == 28) || (amo == 2 && d.rs2 != 0);
        break;
    }
    case 0x73:
        if (word == 0x00000073U) { d.kind = InstructionKind::ecall; break; }
        if (word == 0x00100073U) break; // TA: EBREAK is inert, with no CSR/trap action.
        if ((word & 0xfe007fffU) == 0x12000073U) {
            // SYSTEM remains I-type; SFENCE additionally consumes the rs2 field.
            d.kind = InstructionKind::sfence; d.uses_rs1 = d.uses_rs2 = true; break;
        }
        d.kind = InstructionKind::csr; d.csr = static_cast<std::uint16_t>(word >> 20U);
        d.writes_rd = true; d.uses_rs1 = f < 4;
        d.left = f >= 4 ? d.rs1 : hart.read_register(d.rs1);
        d.illegal = !(f == 1 || f == 2 || f == 3 || f == 5 || f == 6 || f == 7);
        // Only SATP and the specified counter/ID CSRs exist in this machine.
        switch (static_cast<Csr>(d.csr)) {
        case Csr::satp: break;
        case Csr::cycle: case Csr::cycleh: case Csr::time: case Csr::timeh:
        case Csr::instret: case Csr::instreth: case Csr::mhartid:
            // CSRRW[I] always writes; CSRRS/CSRRC suppress writes for rs1=x0
            // (or zimm=0), regardless of the run-time contents of another GPR.
            d.illegal = d.illegal || (f & 3U) == 1 || d.rs1 != 0;
            break;
        default: d.illegal = true; break;
        }
        break;
    case 0x0f:
        d.kind = InstructionKind::fence;
        d.illegal = f != 0; break;
    default: d.illegal = true; break;
    }
    if (d.uses_rs1) d.left = hart.read_register(d.rs1);
    if (d.uses_rs2 && d.kind != InstructionKind::store && d.kind != InstructionKind::atomic)
        d.right = hart.read_register(d.rs2);
    if (!d.writes_rd) d.rd = 0;
    return d;
}

// Capture references once; all architectural reads occur in rising_edge.
DecodeStage::DecodeStage(Hart& hart, const PipelineRegister<PipelineInstruction>& input,
    PipelineRegister<PipelineInstruction>& output, const bool enable_m, const bool enable_a,
    PipelineControl* control, const PipelineRegister<PipelineInstruction>* executing,
    const PipelineRegister<PipelineInstruction>* writeback)
    : hart_(hart), input_(input), output_(output), enable_m_(enable_m), enable_a_(enable_a),
      control_(control), executing_(executing), writeback_(writeback) {}

// A parked HART or invalid input produces an inert bubble without reading operands.
void DecodeStage::rising_edge() {
    const auto& input = input_.current();
    // With shared control, fetch alone owns running/parked observation during
    // rising; decode consumes its valid/bubble marker without a status race.
    auto decoded = input.valid && input.fetch_fault ? input
        : (control_ != nullptr || hart_.status() == HartStatus::running) && input.valid
        ? decode_instruction(input.inst, input.pc, hart_, enable_m_, enable_a_)
        : PipelineInstruction{};
    decoded.predicted_pc = input.predicted_pc;
    decoded.predicted_taken = input.predicted_taken;
    held_ = output_.current();
    if (writeback_) {
        bypass_writeback(decoded, writeback_->current());
        // Preserve values retiring while the memory stage holds this instruction.
        bypass_writeback(held_, writeback_->current());
    }
    illegal_pending_ = decoded.illegal;
    if (control_) {
        const bool pending_load = executing_ &&
            (executing_->current().kind == InstructionKind::load ||
             executing_->current().kind == InstructionKind::atomic);
        control_->decode_stall = pending_load && depends_on(decoded, executing_->current());
        control_->decode_fault = illegal_pending_ && !control_->precise_faults;
    }
    output_.write_next(decoded.illegal && !(control_ && control_->precise_faults)
        ? PipelineInstruction{} : decoded);
}

// Barrier ordering ensures no stage observes a partly decoded instruction.
void DecodeStage::falling_edge() {
    if (control_) {
        if (control_->memory_fault) {
            output_.write_next({}); output_.latch(); return;
        }
        if (control_->memory_stall) {
            output_.write_next(held_); output_.latch(); return;
        }
        // Older control recovery overrides both a data stall and a wrong-path
        // illegal decode. A stalled EX keeps its DE input while EM gets a bubble.
        if (control_->redirect || control_->execute_fault) {
            output_.write_next({}); output_.latch(); return;
        }
        if (control_->execute_stall) {
            output_.write_next(held_); output_.latch(); return;
        }
        if (control_->decode_stall || control_->serialize) {
            output_.write_next({}); output_.latch(); return;
        }
    }
    output_.latch();
    if (illegal_pending_ && !(control_ && control_->precise_faults)) hart_.park(HartStatus::illegal_instruction);
}
} // namespace isa
