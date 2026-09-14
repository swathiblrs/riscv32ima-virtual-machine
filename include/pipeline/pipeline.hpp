// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Defines the five-stage instruction latch and deterministic two-phase clock.
#pragma once
#include "machine/machine.hpp"
#include <array>
#include <barrier>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace isa {
struct PipelineInstruction {
    std::uint32_t inst{0x00000013U};
    std::uint32_t left{};
    std::uint32_t right{};
    std::uint32_t result{};
    std::uint32_t displacement_or_store_value{};
    std::uint8_t rd{};
    std::uint8_t memop{};
    std::uint8_t aluop{};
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
    // Run every stage in its own thread for a fixed number of cycles.
    void run(std::size_t cycles);
private:
    std::array<PipelineStage*, 5> stages_;
    std::uint64_t frequency_hz_{};
};

class FetchFoundationStage final : public PipelineStage {
public:
    // Bind fetch to one HART and its fetch/decode output latch.
    FetchFoundationStage(Hart& hart, PipelineRegister<PipelineInstruction>& output,
                         std::function<std::uint32_t(std::uint32_t)> fetch);
    // Fetch a real word only for running HARTs; parked HARTs inject the required NOP.
    void rising_edge() override;
    // Publish the fetched instruction on the falling edge.
    void falling_edge() override;
private:
    Hart& hart_;
    PipelineRegister<PipelineInstruction>& output_;
    std::function<std::uint32_t(std::uint32_t)> fetch_;
    PipelineInstruction next_{};
};
}  // namespace isa
