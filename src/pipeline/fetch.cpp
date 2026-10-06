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
                       PipelineRegister<PipelineInstruction>& output)
    : memory_(memory), hart_index_(hart_index),
      hart_(memory.hart(hart_index)), output_(output) {}

// Fetch only a running HART. A successful fetch advances architectural fetch
// state; a memory or translation fault has already parked the HART and instead
// sends a harmless bubble downstream without advancing the PC or counter.
void FetchStage::rising_edge() {
    PipelineInstruction next{};  // Every field except inst remains zero in Part III.
    if (hart_.status() != HartStatus::running) {
        next.inst = nop_instruction;  // A parked HART performs no memory access.
        output_.write_next(next);
        return;
    }

    const std::uint32_t pc = hart_.program_counter();
    try {
        const auto bytes = memory_.read(hart_index_, pc, 4, AccessType::fetch);
        next.inst = little_endian_word(bytes);

        // A conditional branch is recognizable from its seven-bit opcode.
        // Its PC is the table key; decode/execute will later consume/update it.
        if ((next.inst & opcode_mask) == branch_opcode) {
            static_cast<void>(hart_.branch_predictor().predict(pc));
        }

        hart_.set_program_counter(pc + 4U);
        hart_.retire_instruction();
    } catch (const std::out_of_range&) {
        next.inst = nop_instruction;  // Physical bounds checks park as access_fault.
    } catch (const std::runtime_error&) {
        next.inst = nop_instruction;  // MMU translation parks as instruction_page_fault.
    }
    output_.write_next(next);
}

// The double-buffered register makes the fetched instruction visible only
// after every stage has completed its rising-edge work for the same cycle.
void FetchStage::falling_edge() { output_.latch(); }

}  // namespace isa
