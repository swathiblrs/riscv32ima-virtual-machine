// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Per-HART branch target buffer using the required two-bit shift history.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace isa {
class BranchPredictor {
public:
    // Create a fixed-size BTB; zero rows disables prediction.
    BranchPredictor(std::size_t rows, std::uint8_t default_history);
    // Predict from the high history bit; misses/collisions reset to the default.
    [[nodiscard]] bool predict(std::uint32_t pc);
    // Shift the actual outcome into the required two-bit history.
    void update(std::uint32_t pc, bool taken);
    // Return history only if the indexed row's PC tag matches.
    [[nodiscard]] std::optional<std::uint8_t> history(std::uint32_t pc) const;
    // Zero rows means fetch must use a sequential (not-taken) prediction.
    [[nodiscard]] bool enabled() const noexcept { return !rows_.empty(); }
private:
    struct Row { std::uint32_t pc{}; std::uint8_t history{}; bool valid{}; };
    std::vector<Row> rows_;
    std::uint8_t default_{};
    // Drop the two instruction-alignment bits before indexing any nonempty table.
    [[nodiscard]] std::size_t index_for(std::uint32_t pc) const noexcept;
};
}  // namespace isa
