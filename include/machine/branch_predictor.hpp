// Swathi BS, 2026-09-03
// Per-HART branch target buffer using the required two-bit shift history.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace isa {
class BranchPredictor {
public:
    BranchPredictor(std::size_t rows, std::uint8_t default_history);
    [[nodiscard]] bool predict(std::uint32_t pc);
    void update(std::uint32_t pc, bool taken);
    [[nodiscard]] std::optional<std::uint8_t> history(std::uint32_t pc) const;
private:
    struct Row { std::uint32_t pc{}; std::uint8_t history{}; bool valid{}; };
    std::vector<Row> rows_;
    std::uint8_t default_{};
    std::size_t replacement_{};
};
}  // namespace isa
