// Swathi Bangalore Satish (NetID: sbangal1), 2026-10-06
// Implements Part III fetch through MMU/cache/RAM with explicit little endian.
#include "pipeline/fetch.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace isa {

namespace {

constexpr std::uint32_t nop_instruction = 0x00000013U;
constexpr std::uint32_t opcode_mask = 0x7FU;
constexpr std::uint32_t branch_opcode = 0x63U;
constexpr std::uint32_t jal_opcode = 0x6FU;
constexpr std::uint32_t jalr_opcode = 0x67U;

// Assemble the four fetched bytes explicitly so host byte order is irrelevant.
std::uint32_t little_endian_word(const std::vector<std::byte>& bytes) {
    if (bytes.size() != 4) {
        throw std::invalid_argument("instruction fetch must return four bytes");
    }
    return std::to_integer<std::uint32_t>(bytes[0]) |
           (std::to_integer<std::uint32_t>(bytes[1]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[2]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[3]) << 24U);
}

}  // namespace

// Resolve the HART once; Machine::hart validates the configured HART index.
FetchStage::FetchStage(MemorySystem& memory, const std::size_t hart_index,
                       PipelineRegister<PipelineInstruction>& output, PipelineControl* control)
    : memory_(memory), hart_index_(hart_index),
      hart_(memory.hart(hart_index)), output_(output), control_(control) {}

// Fetch only a running HART. A successful fetch advances architectural fetch
// state on falling. Standalone faults park immediately; clocked speculative
// faults travel as markers so an older branch can squash them before parking.
void FetchStage::rising_edge() {
    PipelineInstruction next{};  // A bubble until memory supplies a word and its PC.
    fetched_ = false;
    pending_fault_.reset();
    next_pc_ = hart_.program_counter();
    if (hart_.status() != HartStatus::running) {
        next.inst = nop_instruction;  // A parked HART performs no memory access.
        output_.write_next(next);
        return;
    }

    const std::uint32_t pc = hart_.program_counter();
    MemoryTiming timing;
    try {
        const auto bytes = memory_.read(hart_index_, pc, 4, AccessType::fetch,
                                        control_ ? &timing : nullptr);
        next.inst = little_endian_word(bytes);
        next.pc = pc;
        next.valid = true;
        next.predicted_pc = pc + 4U;

        // Recognize branches and both jump forms before full operand decode.
        // Shared control enables prediction and execute-stage recovery; the
        // standalone earlier-checkpoint API keeps the sequential placeholder.
        const auto opcode = next.inst & opcode_mask;
        if (opcode == branch_opcode || opcode == jal_opcode || opcode == jalr_opcode) {
            const bool predicted = hart_.branch_predictor().predict(pc);
            // The standalone checkpoint 3/4 API retains its sequential behavior.
            // A clocked checkpoint 5 pipeline uses direction plus direct targets;
            // JALR remains sequential because its register target is not in BTB.
            if (control_ && hart_.branch_predictor().enabled()) {
                next.predicted_taken = opcode == branch_opcode ? predicted : opcode == jal_opcode;
                if (next.predicted_taken) {
                    const auto word = next.inst;
                    const auto immediate = opcode == branch_opcode
                        ? sign_extend(((word >> 31U) << 12U) | (((word >> 7U) & 1U) << 11U) |
                            (((word >> 25U) & 63U) << 5U) | (((word >> 8U) & 15U) << 1U), 12)
                        : sign_extend(((word >> 31U) << 20U) | (((word >> 21U) & 1023U) << 1U) |
                            (((word >> 20U) & 1U) << 11U) | (word & 0xff000U), 20);
                    next.predicted_pc = pc + immediate;
                }
            }
        }

        next_pc_ = next.predicted_pc;
        fetched_ = true;
    } catch (const std::out_of_range&) {
        next.inst = nop_instruction;  // Physical bounds checks park as access_fault.
        if (control_) pending_fault_ = timing.fault;
    } catch (const std::runtime_error&) {
        next.inst = nop_instruction;  // MMU translation parks as instruction_page_fault.
        if (control_) pending_fault_ = timing.fault;
    }
    if (control_ && pending_fault_) {
        // Do not park on a speculative address: an older branch may still be
        // in decode. EX commits this marker only if recovery did not squash it.
        next = {};
        next.pc = pc; next.valid = true; next.fetch_fault = true;
        next.fault_status = *pending_fault_;
    }
    output_.write_next(next);
}

// The double-buffered register makes the fetched instruction visible only
// after every stage has completed its rising-edge work for the same cycle.
void FetchStage::falling_edge() {
    if (control_) {
        if (control_->memory_fault) {
            output_.write_next({}); output_.latch(); return;
        }
        if (control_->memory_stall) return;
        if (control_->redirect) {
            output_.write_next({}); output_.latch();
            hart_.set_program_counter(control_->redirect_pc);
            if (fetched_) { hart_.retire_instruction(); hart_.tick_cycle(); }
            return;
        }
        if (control_->execute_stall) return;
        if (control_->execute_fault || control_->decode_fault) {
            output_.write_next({}); output_.latch(); return;
        }
        if (control_->decode_stall || control_->serialize) return;
    }
    output_.latch();
    if (fetched_) {
        hart_.set_program_counter(next_pc_);
        hart_.retire_instruction();
        hart_.tick_cycle();
    }
}

}  // namespace isa
