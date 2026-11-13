// Swathi Bangalore Satish (NetID: sbangal1), 2026-10-06
// Declares the Part III instruction-fetch stage and its fetch/decode latch.
#pragma once

#include "machine/cache.hpp"
#include "pipeline/pipeline.hpp"

#include <cstddef>
#include <optional>

namespace isa {

class FetchStage final : public PipelineStage {
public:
    // Bind one HART to the shared memory seam and its fetch/decode latch.
    FetchStage(MemorySystem& memory, std::size_t hart_index,
               PipelineRegister<PipelineInstruction>& output,
               PipelineControl* control = nullptr);

    // Read and prepare one instruction while all current latches are stable.
    void rising_edge() override;

    // Publish the prepared instruction for decode on the falling edge.
    void falling_edge() override;

private:
    MemorySystem& memory_;
    std::size_t hart_index_{};
    Hart& hart_;
    PipelineRegister<PipelineInstruction>& output_;
    PipelineControl* control_{};
    std::uint32_t next_pc_{};
    bool fetched_{};
    std::optional<HartStatus> pending_fault_{};
};

}  // namespace isa
