// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies predictor history, double buffering, barriers, and dormant fetch.
#include "machine/branch_predictor.hpp"
#include "pipeline/pipeline.hpp"
#include <array>
#include <atomic>
#include <cassert>

class Stage final : public isa::PipelineStage {
public:
    void rising_edge() override { ++rises; }
    void falling_edge() override { ++falls; }
    std::atomic_size_t rises{};
    std::atomic_size_t falls{};
};

int main() {
    isa::PipelineRegister<isa::PipelineInstruction> latch;
    isa::PipelineInstruction next;
    next.inst = 42;
    latch.write_next(next);
    assert(latch.current().inst == 0x00000013U);
    latch.latch();
    assert(latch.current().inst == 42);

    std::array<Stage, 5> storage;
    std::array<isa::PipelineStage*, 5> stages{};
    for (std::size_t i = 0; i < stages.size(); ++i) stages[i] = &storage[i];
    isa::PipelineClock(stages).run(20);
    for (const Stage& stage : storage) {
        assert(stage.rises == 20);
        assert(stage.falls == 20);
    }

    isa::BranchPredictor predictor(2, 0);
    assert(!predictor.predict(0x100));
    predictor.update(0x100, true);
    assert(!predictor.predict(0x100));
    predictor.update(0x100, true);
    assert(predictor.predict(0x100));
    isa::BranchPredictor disabled(0, 3);
    assert(!disabled.predict(0x100));

    isa::Hart hart(0);
    isa::PipelineRegister<isa::PipelineInstruction> fetch_latch;
    isa::FetchFoundationStage fetch(hart, fetch_latch,
        [](const std::uint32_t) { return 0xDEADBEEFU; });
    hart.park(isa::HartStatus::stopped);
    fetch.rising_edge();
    fetch.falling_edge();
    assert(fetch_latch.current().inst == 0x00000013U);
}
