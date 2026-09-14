// Swathi BS, 2026-09-03
// Defines the five-stage instruction latch and deterministic two-phase clock.
#pragma once
#include <array>
#include <barrier>
#include <cstddef>
#include <cstdint>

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
    [[nodiscard]] const Value& current() const noexcept { return current_; }
    void write_next(const Value& value) noexcept { next_ = value; }
    void latch() noexcept { current_ = next_; }
private:
    Value current_{};
    Value next_{};
};

class PipelineStage {
public:
    virtual ~PipelineStage() = default;
    virtual void rising_edge() = 0;
    virtual void falling_edge() = 0;
};

class PipelineClock {
public:
    explicit PipelineClock(std::array<PipelineStage*, 5> stages,
                           std::uint64_t frequency_hz = 0);
    void run(std::size_t cycles);
private:
    std::array<PipelineStage*, 5> stages_;
    std::uint64_t frequency_hz_{};
};
}  // namespace isa
