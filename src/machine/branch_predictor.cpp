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

// Four-byte instruction addresses use every row, including non-power-of-two sizes.
// Callers check for a disabled (empty) table before taking the modulo.
std::size_t BranchPredictor::index_for(const std::uint32_t pc) const noexcept {
    return static_cast<std::size_t>(pc >> 2U) % rows_.size();
}

// A colliding PC is a miss even when another row is still empty.
std::optional<std::uint8_t> BranchPredictor::history(const std::uint32_t pc) const {
    if (rows_.empty()) return std::nullopt;
    const Row& row = rows_[index_for(pc)];
    if (row.valid && row.pc == pc) return row.history;
    return std::nullopt;
}

// The high bit separates not-taken states 0/1 from taken states 2/3.
bool BranchPredictor::predict(const std::uint32_t pc) {
    if (rows_.empty()) return false;  // -bp 0 disables prediction.
    if (const auto found = history(pc)) return (*found & 0b10U) != 0;
    Row& row = rows_[index_for(pc)];  // Direct-mapped collision replaces this row.
    row = {pc, default_, true};
    return (default_ & 0b10U) != 0;
}

// Shift rather than saturate because the assignment explicitly requires history.
void BranchPredictor::update(const std::uint32_t pc, const bool taken) {
    if (rows_.empty()) return;
    // Resolution may arrive after a collision evicted this PC. Reinstall its
    // default history first, then shift in the resolved outcome exactly once.
    static_cast<void>(predict(pc));
    Row& row = rows_[index_for(pc)];
    const auto outcome = static_cast<unsigned>(taken);
    const auto old_history = static_cast<unsigned>(row.history);
    row.history = static_cast<std::uint8_t>(((old_history << 1U) | outcome) & 0b11U);
}
}  // namespace isa
