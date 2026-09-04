// Swathi BS, 2026-09-03
// Runs one thread per pipeline stage and synchronizes twice per clock cycle.
#include "pipeline/pipeline.hpp"
#include <stdexcept>
#include <thread>
#include <vector>

namespace isa {
PipelineClock::PipelineClock(std::array<PipelineStage*, 5> stages) : stages_(stages) {
    for (const auto* stage : stages_) if (stage == nullptr) throw std::invalid_argument("null stage");
}

void PipelineClock::run(const std::size_t cycles) {
    std::barrier phase_barrier(static_cast<std::ptrdiff_t>(stages_.size()));
    std::vector<std::jthread> threads;
    threads.reserve(stages_.size());
    for (PipelineStage* stage : stages_) {
        threads.emplace_back([stage, cycles, &phase_barrier] {
            for (std::size_t cycle = 0; cycle < cycles; ++cycle) {
                stage->rising_edge();
                phase_barrier.arrive_and_wait();
                stage->falling_edge();
                phase_barrier.arrive_and_wait();
            }
        });
    }
}
}  // namespace isa
