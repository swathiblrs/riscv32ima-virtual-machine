// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Defines the five-stage instruction latch and deterministic two-phase clock.
#pragma once
#include "machine/machine.hpp"
#include "pipeline/control.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace isa {
// The assignment's ALU repertoire; comparisons are SUB plus NZCV tests.
enum class AluOp : std::uint8_t {
    Add, Sub, Mul, Div, DivU, Rem, RemU, LeftShift, RightShiftA,
    RightShiftL, Or, Xor, And
};

// Instruction categories retain information needed after operands are decoded.
enum class InstructionKind : std::uint8_t {
    alu, load, store, branch, jal, jalr, csr, ecall, sfence, fence, atomic
};
enum class InstructionFormat : std::uint8_t { R, I, S, B, U, J };
enum class Comparison : std::uint8_t { none, signed_less, unsigned_less };

// Subtraction carry means no borrow. These flags travel with the instruction.
struct Nzcv {
    bool negative{}, zero{}, carry{}, overflow{};
};

struct PipelineInstruction {
    std::uint32_t inst{0x00000013U};
    std::uint32_t left{};
    std::uint32_t right{};
    std::uint32_t result{};
    std::uint32_t displacement_or_store_value{};
    std::uint8_t rd{};
    std::uint8_t memop{};
    std::uint8_t aluop{};
    std::uint32_t pc{};  // Address of this instruction, never the speculative PC.
    std::uint32_t immediate{};
    std::uint8_t rs1{}, rs2{}, funct3{}, funct7{};
    std::uint16_t csr{};
    InstructionKind kind{InstructionKind::alu};
    InstructionFormat format{InstructionFormat::I};
    bool uses_rs1{}, uses_rs2{}, writes_rd{}, illegal{};
    bool valid{};  // False distinguishes a pipeline bubble from an actual NOP.
    Nzcv flags{};
    Comparison comparison{Comparison::none};
    bool predicted_taken{};
    std::uint32_t predicted_pc{};
    bool fetch_fault{}; // Speculative faults travel to EX so older branches can squash them.
    HartStatus fault_status{HartStatus::access_fault};
};

template <typename Value>
class PipelineRegister {
public:
    // Stages may observe only the value latched on the prior falling edge.
    [[nodiscard]] const Value& current() const noexcept { return current_; }
    // Rising-edge work writes private next state without changing current state.
    void write_next(const Value& value) noexcept { next_ = value; }
    // The falling edge is the only operation that publishes next state.
    void latch() noexcept { current_ = next_; }
private:
    Value current_{};
    Value next_{};
};

class PipelineStage {
public:
    virtual ~PipelineStage() = default;
    // Compute from stable current state during the rising phase.
    virtual void rising_edge() = 0;
    // Publish next state during the falling phase.
    virtual void falling_edge() = 0;
};

class PipelineClock {
public:
    // Validate exactly five stages and optionally configure real-time pacing.
    explicit PipelineClock(std::array<PipelineStage*, 5> stages,
                           std::uint64_t frequency_hz = 0);
    PipelineClock(std::vector<PipelineStage*> stages, std::uint64_t frequency_hz,
                  std::function<void()> after_rising, std::function<void()> after_falling);
    void run_until(const std::function<bool()>& finished);
    // Run every stage in its own thread for a fixed number of cycles.
    void run(std::size_t cycles);
private:
    void run_clock(std::size_t cycles, const std::function<bool()>& finished);
    std::vector<PipelineStage*> stages_;
    std::function<void()> after_rising_, after_falling_;
    std::uint64_t frequency_hz_{};
};

}  // namespace isa
