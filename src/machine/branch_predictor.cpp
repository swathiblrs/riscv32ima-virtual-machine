// Swathi BS, 2026-09-03
// Implements branch prediction without changing architectural machine state.
#include "machine/branch_predictor.hpp"
#include <stdexcept>

namespace isa {
BranchPredictor::BranchPredictor(const std::size_t rows, const std::uint8_t history)
    : rows_(rows), default_(history) {
    if (history > 3) throw std::invalid_argument("branch history must be 0..3");
}

std::optional<std::uint8_t> BranchPredictor::history(const std::uint32_t pc) const {
    for (const Row& row : rows_) if (row.valid && row.pc == pc) return row.history;
    return std::nullopt;
}

bool BranchPredictor::predict(const std::uint32_t pc) {
    if (rows_.empty()) return false;
    if (const auto found = history(pc)) return (*found & 0b10U) != 0;
    Row& row = rows_[replacement_++ % rows_.size()];
    row = {pc, default_, true};
    return (default_ & 0b10U) != 0;
}

void BranchPredictor::update(const std::uint32_t pc, const bool taken) {
    if (rows_.empty()) return;
    for (Row& row : rows_) {
        if (row.valid && row.pc == pc) {
            const auto outcome = static_cast<unsigned>(taken);
            const auto old_history = static_cast<unsigned>(row.history);
            row.history = static_cast<std::uint8_t>(((old_history << 1U) | outcome) & 0b11U);
            return;
        }
    }
    static_cast<void>(predict(pc));
    update(pc, taken);
}
}  // namespace isa
