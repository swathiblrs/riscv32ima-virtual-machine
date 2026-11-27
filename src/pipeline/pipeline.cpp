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
    explicit PhaseBarrier(const std::size_t parties, std::function<void()> complete)
        : parties_(parties), remaining_(parties), complete_(std::move(complete)) {}
    // Finish one phase and block without spinning until all five stages arrive.
    void arrive_and_wait() {
        std::unique_lock lock(mutex_);
        const auto generation = generation_;
        if (--remaining_ == 0) {
            if (complete_) complete_();
            remaining_ = parties_;
            ++generation_;
            ready_.notify_all();
        } else ready_.wait(lock, [this, generation] { return generation_ != generation; });
    }
private:
    const std::size_t parties_;
    std::size_t remaining_, generation_{};
    std::function<void()> complete_;
    std::mutex mutex_;
    std::condition_variable ready_;
};
} // namespace

PipelineClock::PipelineClock(std::array<PipelineStage*, 5> stages,
                             const std::uint64_t frequency_hz)
    : PipelineClock(std::vector<PipelineStage*>(stages.begin(), stages.end()),
                    frequency_hz, {}, {}) {}

PipelineClock::PipelineClock(std::vector<PipelineStage*> stages, std::uint64_t frequency_hz,
    std::function<void()> after_rising, std::function<void()> after_falling)
    : stages_(std::move(stages)), after_rising_(std::move(after_rising)),
      after_falling_(std::move(after_falling)), frequency_hz_(frequency_hz) {
    if (stages_.empty()) throw std::invalid_argument("empty pipeline");
    for (const auto* stage : stages_)
        if (!stage) throw std::invalid_argument("null stage");
}

void PipelineClock::run(std::size_t cycles) { run_clock(cycles, {}); }
void PipelineClock::run_until(const std::function<bool()>& finished) {
    run_clock(0, finished);
}

void PipelineClock::run_clock(std::size_t cycles, const std::function<bool()>& finished) {
    bool stopped = false;
    bool rising = true;
    std::size_t ticks = 0;
    const auto period = frequency_hz_ == 0 ? std::chrono::nanoseconds::zero()
        : std::chrono::nanoseconds{1'000'000'000LL / static_cast<std::int64_t>(frequency_hz_)};
    auto deadline = std::chrono::steady_clock::now();
    PhaseBarrier barrier(stages_.size(), [&] {
        if (rising) {
            if (after_rising_) after_rising_();
        } else {
            if (after_falling_) after_falling_();
            ++ticks;
            stopped = finished ? finished() : ticks >= cycles;
            if (period != std::chrono::nanoseconds::zero()) {
                deadline += period;
                std::this_thread::sleep_until(deadline);
            }
        }
        rising = !rising;
    });
    if ((!finished && cycles == 0) || (finished && finished())) return;
    std::vector<std::jthread> threads;
    threads.reserve(stages_.size());
    for (PipelineStage* stage : stages_) {
        threads.emplace_back([&, stage] {
            do {
                stage->rising_edge();
                barrier.arrive_and_wait();
                stage->falling_edge();
                barrier.arrive_and_wait();
            } while (!stopped);
        });
    }
}
} // namespace isa
