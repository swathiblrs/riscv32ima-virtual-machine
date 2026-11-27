#include "pipeline/memory.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>

namespace isa {
namespace {

unsigned access_width(std::uint8_t memop) {
    const auto width = memop & 3U;
    if (width == 0) throw std::invalid_argument("missing load/store width");
    return 1U << (width - 1U);
}

std::uint32_t atomic_replacement(std::uint8_t funct5, std::uint32_t old, std::uint32_t operand) {
    const auto a = std::bit_cast<std::int32_t>(old);
    const auto b = std::bit_cast<std::int32_t>(operand);
    switch (funct5) {
    case 0: return old + operand;
    case 1: return operand;
    case 4: return old ^ operand;
    case 8: return old | operand;
    case 12: return old & operand;
    case 16: return a < b ? old : operand;
    case 20: return a > b ? old : operand;
    case 24: return std::min(old, operand);
    case 28: return std::max(old, operand);
    default: throw std::invalid_argument("unknown atomic operation");
    }
}

} // namespace

MemoryStage::MemoryStage(MemorySystem& memory, std::size_t hart,
    const PipelineRegister<PipelineInstruction>& input,
    PipelineRegister<PipelineInstruction>& output, PipelineControl& control)
    : memory_(memory), hart_(hart), input_(input), output_(output), control_(control) {
    static_cast<void>(memory_.hart(hart_));
}

void MemoryStage::access(PipelineInstruction& p, MemoryTiming& timing) {
    const auto address = p.result;
    const auto operand = p.displacement_or_store_value;
    switch (p.kind) {
    case InstructionKind::load: {
        const auto size = access_width(p.memop);
        const auto bytes = memory_.read(hart_, address, size, AccessType::load, &timing);
        std::uint32_t value{};
        for (unsigned i = 0; i < size; ++i)
            value |= std::to_integer<std::uint32_t>(bytes[i]) << (8U * i);
        p.result = p.funct3 < 2 ? sign_extend(value, 8U * size - 1U) : value;
        break;
    }
    case InstructionKind::store: {
        const auto size = access_width(p.memop);
        std::array<std::byte, 4> bytes{};
        for (unsigned i = 0; i < size; ++i)
            bytes[i] = static_cast<std::byte>((operand >> (8U * i)) & 0xffU);
        memory_.write(hart_, address, std::span{bytes}.first(size), &timing);
        break;
    }
    case InstructionKind::atomic: {
        const auto funct5 = static_cast<std::uint8_t>(p.funct7 >> 2U);
        if (funct5 == 2) p.result = memory_.load_reserved(hart_, address, &timing);
        else if (funct5 == 3)
            p.result = memory_.store_conditional(hart_, address, operand, &timing) ? 0U : 1U;
        else p.result = memory_.atomic(hart_, address, [=](std::uint32_t old) {
            return atomic_replacement(funct5, old, operand);
        }, &timing);
        break;
    }
    default: break;
    }
}

void MemoryStage::rising_edge() {
    fault_.reset();
    if (remaining_ == 0) {
        pending_ = input_.current();
        MemoryTiming timing;
        if (pending_.valid && !pending_.illegal && !pending_.fetch_fault) {
            try {
                access(pending_, timing);
            } catch (const std::invalid_argument&) {
                fault_ = HartStatus::illegal_instruction;
            } catch (const std::out_of_range&) {
                fault_ = timing.fault;
            } catch (const std::runtime_error&) {
                fault_ = timing.fault;
            }
        } else if (!(control_.precise_faults && pending_.valid &&
                     (pending_.illegal || pending_.fetch_fault))) {
            pending_ = {};
        }
        // Issue the memory transaction once. Only its result publication waits.
        remaining_ = fault_ ? 0 : timing.total_cycles() - 1;
        control_.memory_stall = remaining_ != 0;
    } else {
        --remaining_;
        control_.memory_stall = remaining_ != 0;
    }
    control_.memory_fault = fault_.has_value();
    if (fault_ && control_.precise_faults) {
        pending_.fetch_fault = true;
        pending_.fault_status = *fault_;
    }
    output_.write_next(control_.memory_stall || (fault_ && !control_.precise_faults)
        ? PipelineInstruction{} : pending_);
}

void MemoryStage::falling_edge() {
    output_.latch();
    if (fault_ && !control_.precise_faults) memory_.hart(hart_).park(*fault_);
}

} // namespace isa
