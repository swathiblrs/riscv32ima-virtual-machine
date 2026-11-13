// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Declares physical RAM plus per-HART registers, counters, CSRs, and status.
#pragma once

#include "machine/branch_predictor.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <span>
#include <vector>

namespace isa {

// Architectural CSR addresses used by the machine foundation.
enum class Csr : std::uint16_t {
    satp = 0x180,
    cycle = 0xC00,
    time = 0xC01,
    instret = 0xC02,
    cycleh = 0xC80,
    timeh = 0xC81,
    instreth = 0xC82,
    mhartid = 0xF14,
};

enum class HartStatus : std::uint8_t {
    running,
    stopped,
    access_fault,
    instruction_page_fault,
    load_page_fault,
    store_page_fault,
    illegal_instruction,
};

// Sign-extend the bits from sign_bit down to bit zero into a 32-bit value.
[[nodiscard]] constexpr std::uint32_t sign_extend(
    const std::uint32_t value, const unsigned sign_bit) noexcept {
    const auto mask = std::uint32_t{1} << sign_bit;
    return (value ^ mask) - mask;
}

class Hart {
public:
    // Initialize one HART with its hardware ID and MMU wiring policy.
    explicit Hart(std::uint32_t id, bool mmu_enabled = true,
                  std::size_t predictor_rows = 64,
                  std::uint8_t default_prediction = 0);

    // Read x0 as zero and validate the architectural register index.
    [[nodiscard]] std::uint32_t read_register(std::size_t index) const;
    // Discard x0 writes and validate the architectural register index.
    void write_register(std::size_t index, std::uint32_t value);

    // Return or replace this HART's 32-bit instruction address.
    [[nodiscard]] std::uint32_t program_counter() const noexcept;
    void set_program_counter(std::uint32_t value) noexcept;

    // Read an explicitly numbered CSR, including halves of 64-bit counters.
    [[nodiscard]] std::uint32_t read_csr(Csr csr) const;
    // Write a writable CSR or park the HART for an illegal read-only write.
    void write_csr(Csr csr, std::uint32_t value);
    [[nodiscard]] std::uint64_t address_space_generation() const noexcept { return satp_generation_; }

    // Counter setters support deterministic initialization and tests.
    void set_cycle(std::uint64_t value) noexcept;
    void set_time(std::uint64_t value) noexcept;
    void set_instret(std::uint64_t value) noexcept;
    // Advance counters only while this HART is running.
    void tick_cycle() noexcept;
    void retire_instruction() noexcept;
    // Query or change the observable execution/parking state.
    [[nodiscard]] HartStatus status() const noexcept;
    void park(HartStatus reason) noexcept;
    void restart(std::uint32_t pc) noexcept;
    // Give fetch one predictor owned exclusively by this HART.
    [[nodiscard]] BranchPredictor& branch_predictor() noexcept;
    [[nodiscard]] const BranchPredictor& branch_predictor() const noexcept;

private:
    std::array<std::uint32_t, 32> registers_{};  // TA-approved zero initialization; startup sets x2 later.
    std::uint32_t pc_{};
    std::uint32_t hart_id_{};
    std::uint32_t satp_{};
    std::uint64_t satp_generation_{};
    std::uint64_t cycle_{};
    std::uint64_t time_{};
    std::uint64_t instret_{};
    bool mmu_enabled_{true};
    HartStatus status_{HartStatus::running};
    BranchPredictor branch_predictor_;
};

class Machine {
public:
    // Allocate uninitialized RAM and the configured number of HARTs.
    Machine(std::size_t memory_size, std::size_t hart_count, bool mmu_enabled = true,
            std::size_t predictor_rows = 64,
            std::uint8_t default_prediction = 0);

    // Report the physical allocation size in bytes.
    [[nodiscard]] std::size_t memory_size() const noexcept;
    // Return checked mutable or read-only physical-memory views.
    [[nodiscard]] std::span<std::byte> memory(std::size_t address, std::size_t size);
    [[nodiscard]] std::span<const std::byte> memory(
        std::size_t address, std::size_t size) const;

    // Select a HART with vector bounds validation.
    [[nodiscard]] Hart& hart(std::size_t index);
    [[nodiscard]] const Hart& hart(std::size_t index) const;
    // Report the configured number of HARTs.
    [[nodiscard]] std::size_t hart_count() const noexcept;

private:
    std::size_t memory_size_{};
    std::unique_ptr<std::byte[]> memory_;
    std::vector<Hart> harts_;
    mutable std::shared_mutex memory_mutex_;
};

}  // namespace isa
