// Swathi BS, 2026-09-14
// Configurable cache hierarchy, MESI metadata, and atomic reservation support.
#pragma once
#include "config/config.hpp"
#include "machine/machine.hpp"
#include "machine/mmu.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace isa {
enum class MesiState : std::uint8_t { modified, exclusive, shared, invalid };

class Cache {
public:
    explicit Cache(const CacheConfig& config);
    [[nodiscard]] std::optional<std::byte> read(std::uint64_t address);
    void fill(std::uint64_t address, std::span<const std::byte> block, MesiState state);
    void write(std::uint64_t address, std::byte value, MesiState state);
    void invalidate(std::uint64_t address);
    [[nodiscard]] MesiState state(std::uint64_t address) const;
private:
    struct Line { std::uint64_t tag{}, age{}, hits{}; std::vector<std::byte> data; MesiState state{MesiState::invalid}; bool dirty{}; };
    [[nodiscard]] std::size_t set_for(std::uint64_t address) const;
    [[nodiscard]] std::uint64_t tag_for(std::uint64_t address) const;
    [[nodiscard]] Line* find(std::uint64_t address);
    [[nodiscard]] const Line* find(std::uint64_t address) const;
    CacheConfig config_;
    std::size_t block_size_{}, set_count_{}, ways_{};
    std::vector<Line> lines_;
    std::uint64_t clock_{};
};

class MemorySystem {
public:
    MemorySystem(Machine& machine, const Config& config);
    [[nodiscard]] std::vector<std::byte> read(std::size_t hart, std::uint32_t address,
                                              std::size_t size, AccessType access);
    void write(std::size_t hart, std::uint32_t address, std::span<const std::byte> value);
    [[nodiscard]] std::uint32_t load_reserved(std::size_t hart, std::uint32_t address);
    [[nodiscard]] bool store_conditional(std::size_t hart, std::uint32_t address, std::uint32_t value);
    [[nodiscard]] std::uint32_t atomic(std::size_t hart, std::uint32_t address,
                                      const std::function<std::uint32_t(std::uint32_t)>& operation);
private:
    [[nodiscard]] std::uint64_t physical(std::size_t hart, std::uint32_t address, AccessType access);
    void check(std::size_t hart, std::uint64_t address, std::size_t size);
    void invalidate_others(std::size_t owner, std::uint64_t address);
    Machine& machine_;
    Config config_;
    std::vector<Cache> l1_, l2_;
    Cache l3_;
    std::vector<Mmu> mmus_;
    std::vector<std::optional<std::uint64_t>> reservations_;
    std::mutex mutex_;
};
}  // namespace isa
