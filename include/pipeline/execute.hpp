#pragma once
#include "pipeline/pipeline.hpp"
#include <optional>

namespace isa {
struct AluResult {
    std::uint32_t value{};
    Nzcv flags{};
};

// Evaluate exactly the thirteen assigned operations, independent of instruction
// encoding. Shifts mask to five bits; signed division handles both RV32 corners.
[[nodiscard]] AluResult evaluate_alu(AluOp operation, std::uint32_t left,
                                    std::uint32_t right, std::uint8_t funct3 = 0);
// Interpret SUB flags for BEQ/BNE/BLT/BGE/BLTU/BGEU; reject reserved funct3.
[[nodiscard]] bool branch_condition(std::uint8_t funct3, const Nzcv& flags);

struct BranchResolution {
    bool valid{}, taken{}, mispredicted{};
    std::uint32_t target{}, next_pc{};
};
struct ExecutionResult {
    PipelineInstruction instruction{};
    BranchResolution branch{};
    bool stalled{}, illegal{};
    std::optional<HartStatus> fault{};
};

// An in-flight producer must be valid, actually write, and never target x0.
[[nodiscard]] bool writes_register(const PipelineInstruction& instruction) noexcept;
// Check only real register sources; immediate and unused instruction bits do
// not create false dependencies. Used by decode for its one-cycle load stall.
[[nodiscard]] bool depends_on(const PipelineInstruction& consumer,
                              const PipelineInstruction& producer) noexcept;
// Substitute a completed WB result during decode, before that result leaves
// the pipeline. This also handles WB's same-cycle falling-edge GPR write.
void bypass_writeback(PipelineInstruction& decoded,
                      const PipelineInstruction& writeback) noexcept;
// Forward from stable EX/MEM and MEM/WB inputs, execute, and resolve control.
// An unavailable nearer load/atomic/CSR value stalls instead of using stale WB.
[[nodiscard]] ExecutionResult execute_instruction(
    const PipelineInstruction& instruction,
    const PipelineInstruction& ex_mem = {}, const PipelineInstruction& mem_wb = {});

class ExecuteStage final : public PipelineStage {
public:
    // The output's current value is the near EX/MEM forwarding source. MEM/WB
    // must contain completed results. Share control with this HART's fetch and
    // decode and run all three under the same two-phase PipelineClock.
    ExecuteStage(Hart& hart, const PipelineRegister<PipelineInstruction>& input,
                 PipelineRegister<PipelineInstruction>& output,
                 const PipelineRegister<PipelineInstruction>& writeback,
                 PipelineControl& control);
    // Read only current latches and prepare result/recovery signals privately.
    void rising_edge() override;
    // Publish EX/MEM, train the predictor, and apply an execute fault, if any.
    void falling_edge() override;
    // Inspect the last resolved outcome after the falling barrier (or run()).
    [[nodiscard]] const ExecutionResult& outcome() const noexcept;
private:
    Hart& hart_;
    const PipelineRegister<PipelineInstruction>& input_;
    PipelineRegister<PipelineInstruction>& output_;
    const PipelineRegister<PipelineInstruction>& writeback_;
    PipelineControl& control_;
    ExecutionResult pending_{};
};
} // namespace isa
