#pragma once
#include "config/config.hpp"
#include "pipeline/pipeline.hpp"

namespace isa {
// Decode one word without architectural side effects. Invalid encodings are
// tagged illegal so a speculative instruction can be squashed before parking.
[[nodiscard]] PipelineInstruction decode_instruction(
    std::uint32_t instruction, std::uint32_t pc, const Hart& hart,
    bool enable_m = true, bool enable_a = true);

class DecodeStage final : public PipelineStage {
public:
    // Bind stable fetch input and private decode output for one HART.
    DecodeStage(Hart& hart, const PipelineRegister<PipelineInstruction>& input,
                PipelineRegister<PipelineInstruction>& output,
                bool enable_m = true, bool enable_a = true,
                PipelineControl* control = nullptr,
                const PipelineRegister<PipelineInstruction>* executing = nullptr,
                const PipelineRegister<PipelineInstruction>* writeback = nullptr);
    // Read operands on rising and prepare an illegal-instruction parking request.
    void rising_edge() override;
    // Publish the completed decode latch only on falling.
    void falling_edge() override;
private:
    Hart& hart_;
    const PipelineRegister<PipelineInstruction>& input_;
    PipelineRegister<PipelineInstruction>& output_;
    bool enable_m_, enable_a_;
    PipelineInstruction held_{};
    bool illegal_pending_{};
    PipelineControl* control_{};
    const PipelineRegister<PipelineInstruction>* executing_{};
    const PipelineRegister<PipelineInstruction>* writeback_{};
};
} // namespace isa
