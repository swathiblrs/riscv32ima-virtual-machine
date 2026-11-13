// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Runs one thread per pipeline stage and synchronizes twice per clock cycle.
#include "pipeline/pipeline.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace isa {
namespace {
// Reusable barrier with an explicit mutex publication edge. Every arriving
// thread releases its phase's writes; the last arrival and all awakened peers
// acquire them before advancing. This makes both latches and recovery signals
// visible across phases using only standard synchronization primitives.
class PhaseBarrier {
public:
    explicit PhaseBarrier(const std::size_t parties) : parties_(parties), remaining_(parties) {}
    // Finish one phase and block without spinning until all five stages arrive.
    void arrive_and_wait() {
        std::unique_lock lock(mutex_);
        const auto generation = generation_;
        if (--remaining_ == 0) {
            remaining_ = parties_;
            ++generation_;
            ready_.notify_all();
        } else ready_.wait(lock, [this, generation] { return generation_ != generation; });
    }
private:
    const std::size_t parties_;
    std::size_t remaining_, generation_{};
    std::mutex mutex_;
    std::condition_variable ready_;
};
} // namespace

PipelineClock::PipelineClock(std::array<PipelineStage*, 5> stages,
                             const std::uint64_t frequency_hz)
    : stages_(stages), frequency_hz_(frequency_hz) {
    for (const auto* stage : stages_) if (stage == nullptr) throw std::invalid_argument("null stage");
}

void PipelineClock::run(const std::size_t cycles) {
    PhaseBarrier phase_barrier(stages_.size()); // Five-stage rendezvous and publication.
    std::vector<std::jthread> threads;
    threads.reserve(stages_.size());
    for (PipelineStage* stage : stages_) {
        threads.emplace_back([this, stage, cycles, &phase_barrier] {
            const auto period = frequency_hz_ == 0 ? std::chrono::nanoseconds::zero()
                : std::chrono::nanoseconds{1'000'000'000LL / static_cast<std::int64_t>(frequency_hz_)};
            auto deadline = std::chrono::steady_clock::now();
            for (std::size_t cycle = 0; cycle < cycles; ++cycle) {
                stage->rising_edge();                 // Compute from current latches.
                phase_barrier.arrive_and_wait();      // Finish all computation before timing/latching.
                if (period != std::chrono::nanoseconds::zero()) {
                    deadline += period;
                    std::this_thread::sleep_until(deadline);
                }
                stage->falling_edge();                // Publish each stage's next latch.
                phase_barrier.arrive_and_wait();      // Keep every stage on the same cycle.
            }
        });
    }
}
}  // namespace isa
