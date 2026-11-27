#pragma once

#include "pipeline/pipeline.hpp"
#include <functional>

namespace isa {

struct WritebackServices {
    std::function<void(std::uint32_t)> exit;
    std::function<void(std::uint8_t)> putchar;
    std::function<int()> getchar;
    std::function<bool(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t)> start;
    std::function<void()> stop;
    std::function<std::uint32_t(std::uint32_t)> status;
};

// Capture stable MEM/WB on rising and publish the destination register on falling.
class WritebackStage final : public PipelineStage {
public:
    WritebackStage(Hart& hart, const PipelineRegister<PipelineInstruction>& input);
    void rising_edge() override;
    void falling_edge() override;
    [[nodiscard]] const PipelineInstruction& pending() const noexcept { return pending_; }
    // Called at the rising rendezvous, in hart-id order, with stable GPRs.
    void dispatch_ecall(const WritebackServices& services);
    void set_return(std::uint32_t value);
    void set_csr_result(std::uint32_t value);
    void discard() noexcept { pending_ = {}; }
private:
    Hart& hart_;
    const PipelineRegister<PipelineInstruction>& input_;
    PipelineInstruction pending_{};
};

} // namespace isa
