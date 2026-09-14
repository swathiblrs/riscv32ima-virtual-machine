// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Implements Part I physical machine and per-HART architectural state.
#include "machine/machine.hpp"

#include <chrono>
#include <stdexcept>

namespace isa {

namespace {

// Return one half of a 64-bit architectural counter.
std::uint32_t counter_half(const std::uint64_t value, const bool high) noexcept {
    return static_cast<std::uint32_t>(high ? value >> 32U : value);
}

}  // namespace

Hart::Hart(const std::uint32_t id, const bool mmu_enabled,
           const std::size_t predictor_rows,
           const std::uint8_t default_prediction)
    : hart_id_(id), mmu_enabled_(mmu_enabled),
      branch_predictor_(predictor_rows, default_prediction) {
    for (std::size_t index = 0; index < registers_.size(); ++index) {
        if (index != 2) registers_[index] = 0U;  // x2 remains explicitly uninitialized.
    }
}

std::uint32_t Hart::read_register(const std::size_t index) const {
    if (index >= registers_.size()) {
        throw std::out_of_range("register index is outside x0-x31");
    }
    if (index == 0) return 0U;  // x0 is hardwired to zero.
    if (!registers_[index]) throw std::logic_error("register has not been initialized");
    return *registers_[index];
}

void Hart::write_register(const std::size_t index, const std::uint32_t value) {
    if (index >= registers_.size()) {
        throw std::out_of_range("register index is outside x0-x31");
    }
    if (index != 0) {  // Writes to x0 are silently discarded.
        registers_[index] = value;
    }
}

std::uint32_t Hart::program_counter() const noexcept { return pc_; }

void Hart::set_program_counter(const std::uint32_t value) noexcept { pc_ = value; }

std::uint32_t Hart::read_csr(const Csr csr) const {
    switch (csr) {
        case Csr::satp: return satp_;
        case Csr::cycle: return counter_half(cycle_, false);
        case Csr::time: {
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now).count();
            return counter_half(static_cast<std::uint64_t>(seconds), false);
        }
        case Csr::instret: return counter_half(instret_, false);
        case Csr::cycleh: return counter_half(cycle_, true);
        case Csr::timeh: {
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now).count();
            return counter_half(static_cast<std::uint64_t>(seconds), true);
        }
        case Csr::instreth: return counter_half(instret_, true);
        case Csr::mhartid: return hart_id_;
    }
    throw std::invalid_argument("unknown CSR");
}

void Hart::write_csr(const Csr csr, const std::uint32_t value) {
    if (csr == Csr::satp) {
        satp_ = mmu_enabled_ ? value : 0U;  // -mmu off hardwires SATP to zero.
        return;
    }
    if (csr == Csr::mhartid) {
        hart_id_ = value;
        return;
    }
    park(HartStatus::illegal_instruction);  // A read-only CSR write stops this HART.
    throw std::invalid_argument("CSR is read-only");
}

void Hart::set_cycle(const std::uint64_t value) noexcept { cycle_ = value; }
void Hart::set_time(const std::uint64_t value) noexcept { time_ = value; }
void Hart::set_instret(const std::uint64_t value) noexcept { instret_ = value; }
void Hart::tick_cycle() noexcept { if (status_ == HartStatus::running) ++cycle_; }
void Hart::retire_instruction() noexcept { if (status_ == HartStatus::running) ++instret_; }
HartStatus Hart::status() const noexcept { return status_; }
void Hart::park(const HartStatus reason) noexcept { status_ = reason; }
void Hart::restart(const std::uint32_t pc) noexcept { pc_ = pc; status_ = HartStatus::running; }
BranchPredictor& Hart::branch_predictor() noexcept { return branch_predictor_; }
const BranchPredictor& Hart::branch_predictor() const noexcept { return branch_predictor_; }

Machine::Machine(const std::size_t memory_size, const std::size_t hart_count,
                 const bool mmu_enabled, const std::size_t predictor_rows,
                 const std::uint8_t default_prediction)
    : memory_size_(memory_size),
      memory_(memory_size == 0 ? nullptr : new std::byte[memory_size]),  // Leave RAM uninitialized.
      harts_() {
    if (hart_count == 0) {
        throw std::invalid_argument("machine must contain at least one HART");
    }
    harts_.reserve(hart_count);
    for (std::size_t index = 0; index < hart_count; ++index) {
        harts_.emplace_back(static_cast<std::uint32_t>(index), mmu_enabled,
                            predictor_rows, default_prediction);  // Index becomes mhartid.
    }
}

std::size_t Machine::memory_size() const noexcept { return memory_size_; }

std::span<std::byte> Machine::memory(const std::size_t address, const std::size_t size) {
    if (address > memory_size_ || size > memory_size_ - address) {
        throw std::out_of_range("memory access is outside physical RAM");
    }
    if (size == 0) {
        return {};
    }
    return {memory_.get() + address, size};
}

std::span<const std::byte> Machine::memory(
    const std::size_t address, const std::size_t size) const {
    if (address > memory_size_ || size > memory_size_ - address) {
        throw std::out_of_range("memory access is outside physical RAM");
    }
    if (size == 0) {
        return {};
    }
    return {memory_.get() + address, size};
}

Hart& Machine::hart(const std::size_t index) { return harts_.at(index); }
const Hart& Machine::hart(const std::size_t index) const { return harts_.at(index); }
std::size_t Machine::hart_count() const noexcept { return harts_.size(); }

}  // namespace isa
