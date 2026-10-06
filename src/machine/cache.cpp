// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Implements cache placement/replacement and the synchronized memory-access seam.
#include "machine/cache.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace isa {

// Derive the cache geometry once so lookup needs only integer arithmetic.
Cache::Cache(const CacheConfig& config) : config_(config) {
    block_size_ = std::size_t{1} << config.block_exponent;  // cB stores log2(bytes).
    if (config.kind == CacheKind::direct_mapped) ways_ = 1;
    else if (config.kind == CacheKind::fully_associative) {
        ways_ = std::max<std::size_t>(1, static_cast<std::size_t>(config.size_bytes) / block_size_);
    } else ways_ = std::size_t{1} << config.ways_exponent;
    set_count_ = std::max<std::size_t>(
        1, static_cast<std::size_t>(config.size_bytes) / (block_size_ * ways_));
    lines_.resize(set_count_ * ways_);
    for (Line& line : lines_) line.data.resize(block_size_);
}

// Select a set and tag from the physical cache-block number.
std::size_t Cache::set_for(const std::uint64_t address) const {
    return static_cast<std::size_t>((address / block_size_) % set_count_);
}
std::uint64_t Cache::tag_for(const std::uint64_t address) const {
    return address / block_size_;
}

// Search only the selected set and ignore invalid MESI lines.
Cache::Line* Cache::find(const std::uint64_t address) {
    const std::size_t first = set_for(address) * ways_;  // One set's ways are contiguous.
    for (std::size_t way = 0; way < ways_; ++way) {
        Line& line = lines_[first + way];
        if (line.state != MesiState::invalid && line.tag == tag_for(address)) return &line;
    }
    return nullptr;
}
const Cache::Line* Cache::find(const std::uint64_t address) const {
    return const_cast<Cache*>(this)->find(address);
}

// A hit updates both LRU age and LFU count before returning the selected byte.
std::optional<std::byte> Cache::read(const std::uint64_t address) {
    Line* line = find(address);
    if (line == nullptr) return std::nullopt;
    ++clock_;
    if (config_.eviction_policy == EvictionPolicy::lru) line->age = clock_;  // FIFO keeps insertion age.
    if (config_.eviction_policy == EvictionPolicy::lfu) ++line->hits;        // LFU counts accesses.
    return line->data[static_cast<std::size_t>(address % block_size_)];
}

// Prefer an invalid way; otherwise evict by LFU or the configured age policy.
void Cache::fill(const std::uint64_t address, const std::span<const std::byte> block,
                 const MesiState state) {
    const std::size_t first = set_for(address) * ways_;
    Line* victim = nullptr;
    for (std::size_t way = 0; way < ways_; ++way) {
        if (lines_[first + way].state == MesiState::invalid) {
            victim = &lines_[first + way];
            break;
        }
    }
    if (victim == nullptr) {
        auto begin = lines_.begin() + static_cast<std::ptrdiff_t>(first);
        auto end = begin + static_cast<std::ptrdiff_t>(ways_);
        victim = &*std::min_element(begin, end, [this](const Line& a, const Line& b) {
            return config_.eviction_policy == EvictionPolicy::lfu ? a.hits < b.hits
                                                                   : a.age < b.age;
        });
    }
    victim->tag = tag_for(address);
    victim->age = ++clock_;
    victim->hits = 0;
    victim->state = state;
    victim->dirty = false;
    std::copy_n(block.begin(), std::min(block.size(), victim->data.size()), victim->data.begin());
}

// Update a resident line and preserve dirty state for write-back configurations.
void Cache::write(const std::uint64_t address, const std::byte value,
                  const MesiState state) {
    if (Line* line = find(address)) {
        line->data[static_cast<std::size_t>(address % block_size_)] = value;
        line->state = state;
        line->dirty = config_.write_policy == WritePolicy::write_back;  // WB retains dirty state.
        line->age = ++clock_;
    }
}

// Coherency invalidates matching private copies without exposing line storage.
void Cache::invalidate(const std::uint64_t address) {
    if (Line* line = find(address)) line->state = MesiState::invalid;
}
void Cache::set_state(const std::uint64_t address, const MesiState state) {
    if (Line* line = find(address)) line->state = state;
}
MesiState Cache::state(const std::uint64_t address) const {
    if (const Line* line = find(address)) return line->state;
    return MesiState::invalid;
}

// Construct private L1/L2 caches, one shared L3, and one MMU per HART.
MemorySystem::MemorySystem(Machine& machine, const Config& config)
    : machine_(machine), config_(config), l3_(config.caches[2]),
      reservations_(machine.hart_count()) {
    for (std::size_t hart = 0; hart < machine.hart_count(); ++hart) {
        l1_.emplace_back(config.caches[0]);
        l2_.emplace_back(config.caches[1]);
        mmus_.emplace_back(machine, machine.hart(hart),
                           static_cast<std::size_t>(config.tlb_slots),
                           config.tlb_eviction, config.mmu == Toggle::on);
    }
}

Hart& MemorySystem::hart(const std::size_t index) { return machine_.hart(index); }
const Hart& MemorySystem::hart(const std::size_t index) const { return machine_.hart(index); }

// Every access passes through address translation before caches or RAM.
std::uint64_t MemorySystem::physical(const std::size_t hart,
                                     const std::uint32_t address,
                                     const AccessType access) {
    return mmus_.at(hart).translate(address, access);
}

// An out-of-range physical access parks the requesting HART.
void MemorySystem::check(const std::size_t hart, const std::uint64_t address,
                         const std::size_t size) {
    if (address > machine_.memory_size() || size > machine_.memory_size() - address) {
        machine_.hart(hart).park(HartStatus::access_fault);
        throw std::out_of_range("physical access outside RAM");
    }
}

// Read L1 -> L2 -> L3 -> RAM and fill every enabled level on a miss.
std::vector<std::byte> MemorySystem::read(const std::size_t hart,
                                         const std::uint32_t address,
                                         const std::size_t size,
                                         const AccessType access) {
    std::lock_guard lock(mutex_);  // Serialize shared L3, RAM, and coherence state.
    const std::uint64_t translated = physical(hart, address, access);
    check(hart, translated, size);
    std::vector<std::byte> result(size);
    for (std::size_t offset = 0; offset < size; ++offset) {
        const std::uint64_t current = translated + offset;
        std::optional<std::byte> found;
        if (config_.cache_levels > 0) found = l1_[hart].read(current);
        if (!found && config_.cache_levels > 1) found = l2_[hart].read(current);  // Private L2.
        if (!found && config_.cache_levels > 2) found = l3_.read(current);        // Shared L3.
        result[offset] = found ? *found
                               : machine_.memory(static_cast<std::size_t>(current), 1).front();
        for (std::size_t level = 0; level < config_.cache_levels; ++level) {
            const std::size_t block_size = std::size_t{1} << config_.caches[level].block_exponent;
            const std::uint64_t start = current & ~static_cast<std::uint64_t>(block_size - 1);
            const std::size_t count = std::min<std::size_t>(block_size, machine_.memory_size() - start);
            Cache& cache = level == 0 ? l1_[hart] : level == 1 ? l2_[hart] : l3_;
            if (cache.state(current) == MesiState::invalid) {
                bool shared = false;
                if (level < 2 && config_.coherency != Coherency::none) {
                    for (std::size_t other = 0; other < l1_.size(); ++other) {
                        if (other == hart) continue;
                        Cache& peer = level == 0 ? l1_[other] : l2_[other];
                        if (peer.state(current) != MesiState::invalid) {
                            peer.set_state(current, MesiState::shared);  // Downgrade the prior owner.
                            shared = true;
                        }
                    }
                }
                cache.fill(current, machine_.memory(static_cast<std::size_t>(start), count),
                           shared ? MesiState::shared : MesiState::exclusive);
            }
        }
    }
    return result;
}

// A writer invalidates other private copies and every matching LR reservation.
void MemorySystem::invalidate_others(const std::size_t owner,
                                     const std::uint64_t address) {
    if (config_.coherency != Coherency::none) {  // Only cache traffic is optional.
        for (std::size_t hart = 0; hart < l1_.size(); ++hart) {
            if (hart != owner) {
                l1_[hart].invalidate(address);
                l2_[hart].invalidate(address);
            }
        }
    }
    // LR/SC correctness is architectural and cannot be disabled with coherency.
    for (auto& reservation : reservations_) {
        if (reservation && *reservation == address) reservation.reset();
    }
}

// Serialize RAM, cache metadata, and reservation changes as one transaction.
void MemorySystem::write(const std::size_t hart, const std::uint32_t address,
                         const std::span<const std::byte> value) {
    std::lock_guard lock(mutex_);
    const std::uint64_t translated = physical(hart, address, AccessType::store);
    check(hart, translated, value.size());
    for (std::size_t offset = 0; offset < value.size(); ++offset) {
        const std::uint64_t current = translated + offset;
        machine_.memory(static_cast<std::size_t>(current), 1).front() = value[offset];  // Backing RAM.
        if (config_.cache_levels > 0) l1_[hart].write(current, value[offset], MesiState::modified);
        if (config_.cache_levels > 1) l2_[hart].write(current, value[offset], MesiState::modified);
        if (config_.cache_levels > 2) l3_.write(current, value[offset], MesiState::modified);
        invalidate_others(hart, current);
    }
}

// LR reads a word and records its translated physical address.
std::uint32_t MemorySystem::load_reserved(const std::size_t hart,
                                          const std::uint32_t address) {
    const auto bytes = read(hart, address, 4, AccessType::load);
    std::uint32_t value{};
    std::memcpy(&value, bytes.data(), 4);
    std::lock_guard lock(mutex_);
    reservations_[hart] = physical(hart, address, AccessType::load);
    return value;
}

// SC writes only when no intervening write invalidated this HART's reservation.
bool MemorySystem::store_conditional(const std::size_t hart,
                                     const std::uint32_t address,
                                     const std::uint32_t value) {
    const std::uint64_t translated = physical(hart, address, AccessType::store);
    {
        std::lock_guard lock(mutex_);
        if (!reservations_[hart] || *reservations_[hart] != translated) return false;  // SC fails.
        reservations_[hart].reset();
    }
    write(hart, address, std::as_bytes(std::span{&value, 1}));
    return true;
}

// Reuse LR/SC ownership rules for an indivisible read-modify-write operation.
std::uint32_t MemorySystem::atomic(
    const std::size_t hart, const std::uint32_t address,
    const std::function<std::uint32_t(std::uint32_t)>& operation) {
    std::lock_guard lock(mutex_);  // Hold one lock across the complete AMO transaction.
    const std::uint64_t translated = physical(hart, address, AccessType::store);
    check(hart, translated, sizeof(std::uint32_t));
    std::uint32_t previous{};
    std::memcpy(&previous,
                machine_.memory(static_cast<std::size_t>(translated), sizeof(previous)).data(),
                sizeof(previous));
    const std::uint32_t replacement = operation(previous);
    const auto bytes = std::as_bytes(std::span{&replacement, 1});
    for (std::size_t offset = 0; offset < bytes.size(); ++offset) {
        const std::uint64_t current = translated + offset;
        machine_.memory(static_cast<std::size_t>(current), 1).front() = bytes[offset];
        if (config_.cache_levels > 0) l1_[hart].write(current, bytes[offset], MesiState::modified);
        if (config_.cache_levels > 1) l2_[hart].write(current, bytes[offset], MesiState::modified);
        if (config_.cache_levels > 2) l3_.write(current, bytes[offset], MesiState::modified);
        invalidate_others(hart, current);
    }
    return previous;
}

}  // namespace isa
