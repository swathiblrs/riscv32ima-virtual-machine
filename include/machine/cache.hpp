// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Configurable cache hierarchy, MESI metadata, and atomic reservation support.
#pragma once
#include "config/config.hpp"
#include "machine/machine.hpp"
#include "machine/mmu.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace isa {
enum class MesiState : std::uint8_t { modified, exclusive, shared, invalid };

class Cache {
public:
    // Allocate sets, ways, and blocks from one validated cache configuration.
    explicit Cache(const CacheConfig& config);
    // Return one byte on a valid-tag hit and update replacement metadata.
    [[nodiscard]] std::optional<std::byte> read(std::uint64_t address);
    struct DirtyByte { std::uint64_t address; std::byte value; };
    struct Eviction {
        std::uint64_t block{};
        bool valid{};
        std::vector<DirtyByte> dirty;
    };
    [[nodiscard]] std::optional<std::byte> peek(std::uint64_t address) const;
    [[nodiscard]] std::vector<DirtyByte> take_dirty(std::uint64_t address);
    // Install a block and return the replaced line's dirty bytes.
    Eviction fill(std::uint64_t address, std::span<const std::byte> block, MesiState state);
    // Update a resident byte and its MESI/dirty state.
    void write(std::uint64_t address, std::byte value, MesiState state);
    // Mark a resident line invalid after another HART obtains ownership.
    void invalidate(std::uint64_t address);
    // Change MESI state for a resident line during a coherence transaction.
    void set_state(std::uint64_t address, MesiState state);
    // Query the state of a matching line, or Invalid on a miss.
    [[nodiscard]] MesiState state(std::uint64_t address) const;
private:
    struct Line { std::uint64_t tag{}, age{}, hits{}; std::vector<std::byte> data; MesiState state{MesiState::invalid}; std::vector<bool> dirty; };
    [[nodiscard]] std::size_t set_for(std::uint64_t address) const;
    [[nodiscard]] std::uint64_t tag_for(std::uint64_t address) const;
    [[nodiscard]] Line* find(std::uint64_t address);
    [[nodiscard]] const Line* find(std::uint64_t address) const;
    CacheConfig config_;
    std::size_t block_size_{}, set_count_{}, ways_{};
    std::vector<Line> lines_;
    std::uint64_t clock_{};
};

// Supplying timing also defers fault parking to the calling pipeline stage.
struct MemoryTiming {
    std::size_t cycles{1};
    std::size_t translation_cycles{};
    std::size_t contention_cycles{};
    [[nodiscard]] std::size_t total_cycles() const noexcept {
        return cycles + translation_cycles + contention_cycles;
    }
    HartStatus fault{HartStatus::access_fault};
};

class MemorySystem {
public:
    // Construct per-HART private caches/MMUs and the shared L3 cache.
    MemorySystem(Machine& machine, const Config& config);
    // Translate and read bytes through the configured hierarchy.
    [[nodiscard]] std::vector<std::byte> read(std::size_t hart, std::uint32_t address,
                                              std::size_t size, AccessType access,
                                              MemoryTiming* timing = nullptr);
    // Translate and write bytes while maintaining coherency.
    void write(std::size_t hart, std::uint32_t address, std::span<const std::byte> value,
               MemoryTiming* timing = nullptr);
    // Load a word and establish an LR reservation.
    [[nodiscard]] std::uint32_t load_reserved(std::size_t hart, std::uint32_t address,
                                              MemoryTiming* timing = nullptr);
    // Store a word only if this HART's reservation remains valid.
    [[nodiscard]] bool store_conditional(std::size_t hart, std::uint32_t address, std::uint32_t value,
                                         MemoryTiming* timing = nullptr);
    // Perform a synchronized atomic read-modify-write and return the prior word.
    [[nodiscard]] std::uint32_t atomic(std::size_t hart, std::uint32_t address,
                                      const std::function<std::uint32_t(std::uint32_t)>& operation,
                                      MemoryTiming* timing = nullptr);
    void sfence_vma(std::size_t hart, std::optional<std::uint32_t> address,
                    std::optional<std::uint16_t> asid);
    // Write dirty private data down before invalidating a dormant hart's caches.
    void park_hart(std::size_t hart);
    // Select the architectural HART paired with this memory-system slot.
    [[nodiscard]] Hart& hart(std::size_t index);
    [[nodiscard]] const Hart& hart(std::size_t index) const;
private:
    [[nodiscard]] std::uint64_t physical(std::size_t hart, std::uint32_t address, AccessType access,
                                         MemoryTiming* timing);
    void check(std::size_t hart, std::uint64_t address, std::size_t size, MemoryTiming* timing);
    [[nodiscard]] std::vector<std::byte> read_physical(std::size_t hart,
        std::uint64_t address, std::size_t size, MemoryTiming* timing);
    void write_physical(std::size_t hart, std::uint64_t address,
                        std::span<const std::byte> value, MemoryTiming* timing);
    void check_atomic_alignment(std::size_t hart, std::uint32_t address, MemoryTiming* timing);
    Cache& cache(std::size_t hart, std::size_t level);
    [[nodiscard]] std::uint64_t block_base(std::size_t level, std::uint64_t address) const;
    std::byte read_level(std::size_t hart, std::size_t level, std::uint64_t address,
                         MemoryTiming* timing);
    void write_level(std::size_t hart, std::size_t level, std::uint64_t address, std::byte value,
                     MemoryTiming* timing, bool demand_store = false);
    bool sync_peers(std::size_t owner, std::uint64_t start, std::size_t count, bool invalidate,
                    MemoryTiming* timing);
    void remove_sharer(std::size_t hart, std::size_t level, std::uint64_t block);
    // Directory keys are physical blocks, separately indexed for each private level.
    std::array<std::map<std::uint64_t, std::set<std::size_t>>, 2> directory_;
    Machine& machine_;
    Config config_;
    std::vector<Cache> l1_, l2_;
    Cache l3_;
    std::vector<Mmu> mmus_;
    std::vector<std::optional<std::uint64_t>> reservations_;
    std::mutex mutex_;
};
}  // namespace isa
