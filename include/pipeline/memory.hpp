#pragma once

#include "machine/cache.hpp"
#include "pipeline/pipeline.hpp"
#include <optional>

namespace isa {

// Owns the MEM/WB latch and holds EX/MEM while a data access is outstanding.
class MemoryStage final : public PipelineStage {
public:
    MemoryStage(MemorySystem& memory, std::size_t hart,
                const PipelineRegister<PipelineInstruction>& input,
                PipelineRegister<PipelineInstruction>& output, PipelineControl& control);

    void rising_edge() override;
    void falling_edge() override;

private:
    void access(PipelineInstruction& instruction, MemoryTiming& timing);

    MemorySystem& memory_;
    std::size_t hart_;
    const PipelineRegister<PipelineInstruction>& input_;
    PipelineRegister<PipelineInstruction>& output_;
    PipelineControl& control_;
    PipelineInstruction pending_{};
    std::size_t remaining_{};
    std::optional<HartStatus> fault_;
};

} // namespace isa
