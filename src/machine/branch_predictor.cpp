// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Implements branch prediction without changing architectural machine state.
#include "machine/branch_predictor.hpp"
#include <stdexcept>

namespace isa {
// Reject impossible history values while allowing zero rows to disable the BTB.
BranchPredictor::BranchPredictor(const std::size_t rows, const std::uint8_t history)
    : rows_(rows), default_(history) {  // Each HART owns one fixed-size table.
    if (history > 3) throw std::invalid_argument("branch history must be 0..3");
}

// Search by branch PC because the assignment defines the address as the BTB key.
std::optional<std::uint8_t> BranchPredictor::history(const std::uint32_t pc) const {
    for (const Row& row : rows_) if (row.valid && row.pc == pc) return row.history;
    return std::nullopt;
}

// The high bit separates not-taken states 0/1 from taken states 2/3.
bool BranchPredictor::predict(const std::uint32_t pc) {
    if (rows_.empty()) return false;  // -bp 0 disables prediction.
    if (const auto found = history(pc)) return (*found & 0b10U) != 0;
    Row& row = rows_[replacement_++ % rows_.size()];  // Deterministic FIFO replacement.
    row = {pc, default_, true};
    return (default_ & 0b10U) != 0;
}

// Shift rather than saturate because the assignment explicitly requires history.
void BranchPredictor::update(const std::uint32_t pc, const bool taken) {
    if (rows_.empty()) return;
    for (Row& row : rows_) {
        if (row.valid && row.pc == pc) {
            const auto outcome = static_cast<unsigned>(taken);  // Avoid mixing bool with bit arithmetic.
            const auto old_history = static_cast<unsigned>(row.history);
            row.history = static_cast<std::uint8_t>(((old_history << 1U) | outcome) & 0b11U);  // Keep two outcomes.
            return;
        }
    }
    static_cast<void>(predict(pc));
    update(pc, taken);
}
}  // namespace isa
