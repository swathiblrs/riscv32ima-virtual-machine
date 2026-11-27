// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Implements cache placement/replacement and the synchronized memory-access seam.
#include "machine/cache.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace isa {
namespace {
std::uint32_t word_from_bytes(std::span<const std::byte> bytes) {
    std::uint32_t word{};
    for (unsigned i = 0; i < bytes.size(); ++i)
        word |= std::to_integer<std::uint32_t>(bytes[i]) << (8U * i);
    return word;
}

std::array<std::byte, 4> word_bytes(std::uint32_t value) {
    std::array<std::byte, 4> bytes{};
    for (unsigned i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    return bytes;
}

std::unique_lock<std::mutex> lock_memory(std::mutex& mutex, MemoryTiming* timing) {
    if (!timing) return std::unique_lock(mutex);
    *timing = {};
    std::unique_lock lock(mutex, std::try_to_lock);
    if (!lock.owns_lock()) {
        lock.lock();
        timing->contention_cycles = 1; // At least one modeled cycle for lock contention.
    }
    return lock;
}
} // namespace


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
    for (Line& line : lines_) {
        line.data.resize(block_size_);
        if (config_.write_policy == WritePolicy::write_back) line.dirty.resize(block_size_);
    }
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

std::optional<std::byte> Cache::peek(std::uint64_t address) const {
    const auto* line = find(address);
    if (!line) return std::nullopt;
    return line->data[static_cast<std::size_t>(address % block_size_)];
}

std::vector<Cache::DirtyByte> Cache::take_dirty(std::uint64_t address) {
    std::vector<DirtyByte> bytes;
    if (auto* line = find(address)) {
        const auto start = line->tag * block_size_;
        for (std::size_t i = 0; i < line->dirty.size(); ++i) {
            if (line->dirty[i]) bytes.push_back({start + i, line->data[i]});
        }
        std::fill(line->dirty.begin(), line->dirty.end(), false);
    }
    return bytes;
}

// Prefer an invalid way; otherwise evict by LFU or the configured age policy.
Cache::Eviction Cache::fill(const std::uint64_t address, const std::span<const std::byte> block,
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
            if (config_.eviction_policy == EvictionPolicy::lfu && a.hits != b.hits)
                return a.hits < b.hits;
            return a.age < b.age;
        });
    }
    Eviction evicted;
    if (victim->state != MesiState::invalid) {
        evicted.block = victim->tag * block_size_;
        evicted.valid = true;
        evicted.dirty = take_dirty(evicted.block);
    }
    victim->tag = tag_for(address);
    victim->age = ++clock_;
    victim->hits = 1;
    victim->state = state;
    std::copy_n(block.begin(), std::min(block.size(), victim->data.size()), victim->data.begin());
    return evicted;
}

// Update a resident line and preserve dirty state for write-back configurations.
void Cache::write(const std::uint64_t address, const std::byte value,
                  const MesiState state) {
    if (Line* line = find(address)) {
        line->data[static_cast<std::size_t>(address % block_size_)] = value;
        line->state = state;
        if (!line->dirty.empty()) line->dirty[static_cast<std::size_t>(address % block_size_)] = true;
        ++clock_;
        if (config_.eviction_policy == EvictionPolicy::lru) line->age = clock_;
        if (config_.eviction_policy == EvictionPolicy::lfu) ++line->hits;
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

void MemorySystem::sfence_vma(std::size_t hart, std::optional<std::uint32_t> address,
                              std::optional<std::uint16_t> asid) {
    std::lock_guard lock(mutex_);
    mmus_.at(hart).sfence_vma(address, asid);
}

void MemorySystem::park_hart(std::size_t hart) {
    std::lock_guard lock(mutex_);
    for (std::size_t level = 0; level < std::min<std::size_t>(2, config_.cache_levels); ++level) {
        const auto width = std::uint64_t{1} << config_.caches[level].block_exponent;
        for (std::uint64_t address = 0; address < machine_.memory_size(); address += width) {
            auto& target = cache(hart, level);
            for (const auto& byte : target.take_dirty(address))
                write_level(hart, level + 1, byte.address, byte.value, nullptr);
            target.invalidate(address);
            remove_sharer(hart, level, address);
        }
    }
    reservations_.at(hart).reset();
}

Hart& MemorySystem::hart(const std::size_t index) { return machine_.hart(index); }
const Hart& MemorySystem::hart(const std::size_t index) const { return machine_.hart(index); }

// Every access passes through address translation before caches or RAM.
std::uint64_t MemorySystem::physical(const std::size_t hart,
                                     const std::uint32_t address,
                                     const AccessType access, MemoryTiming* timing) {
    return mmus_.at(hart).translate(address, access, timing ? &timing->fault : nullptr,
                                    timing ? &timing->translation_cycles : nullptr,
                                    [&](std::uint64_t pte_address) {
        return word_from_bytes(read_physical(hart, pte_address, 4, timing));
    });
}

// An out-of-range physical access parks the requesting HART.
void MemorySystem::check(const std::size_t hart, const std::uint64_t address,
                         const std::size_t size, MemoryTiming* timing) {
    if (address > machine_.memory_size() || size > machine_.memory_size() - address) {
        if (timing) timing->fault = HartStatus::access_fault;
        else machine_.hart(hart).park(HartStatus::access_fault);
        throw std::out_of_range("physical access outside RAM");
    }
}

// Read L1 -> L2 -> L3 -> RAM and fill every enabled level on a miss.
std::vector<std::byte> MemorySystem::read(const std::size_t hart,
                                         const std::uint32_t address,
                                         const std::size_t size,
                                         const AccessType access, MemoryTiming* timing) {
    const auto lock = lock_memory(mutex_, timing);
    std::vector<std::byte> result;
    result.reserve(size);
    while (result.size() < size) {
        const auto va = address + static_cast<std::uint32_t>(result.size());
        const auto count = std::min(size - result.size(), std::size_t{4096U - (va & 4095U)});
        const auto pa = physical(hart, va, access, timing);
        check(hart, pa, count, timing);
        const auto part = read_physical(hart, pa, count, timing);
        result.insert(result.end(), part.begin(), part.end());
    }
    return result;
}

std::vector<std::byte> MemorySystem::read_physical(const std::size_t hart,
    const std::uint64_t translated, const std::size_t size, MemoryTiming* timing) {
    std::vector<std::byte> result(size);
    for (std::size_t offset = 0; offset < size; ++offset)
        result[offset] = read_level(hart, 0, translated + offset, timing);
    return result;
}

Cache& MemorySystem::cache(std::size_t hart, std::size_t level) {
    return level == 0 ? l1_[hart] : level == 1 ? l2_[hart] : l3_;
}

std::uint64_t MemorySystem::block_base(std::size_t level, std::uint64_t address) const {
    const auto width = std::uint64_t{1} << config_.caches[level].block_exponent;
    return address & ~(width - 1);
}

void MemorySystem::remove_sharer(std::size_t hart, std::size_t level, std::uint64_t block) {
    if (level >= directory_.size() || config_.coherency != Coherency::directory) return;
    auto& entries = directory_[level];
    if (auto it = entries.find(block); it != entries.end()) {
        it->second.erase(hart);
        if (it->second.empty()) entries.erase(it);
    }
}

// The seam mutex serializes both protocols. Directory mode visits only listed
// holders. Walk L1 before L2 so newer dirty bytes are propagated first.
bool MemorySystem::sync_peers(std::size_t owner, std::uint64_t start,
                              std::size_t count, bool invalidate, MemoryTiming* timing) {
    if (config_.coherency == Coherency::none) return false;
    bool shared = false;
    const auto end = start + count;
    for (std::size_t level = 0; level < std::min<std::size_t>(2, config_.cache_levels); ++level) {
        const auto width = std::uint64_t{1} << config_.caches[level].block_exponent;
        for (auto block = block_base(level, start); block < end; block += width) {
            const auto visit = [&](std::size_t peer) {
                if (peer == owner) return;
                auto& line_cache = cache(peer, level);
                if (line_cache.state(block) == MesiState::invalid) return;
                shared = true;
                for (const auto& byte : line_cache.take_dirty(block))
                    write_level(peer, level + 1, byte.address, byte.value, timing);
                if (invalidate) {
                    line_cache.invalidate(block);
                    remove_sharer(peer, level, block);
                } else {
                    line_cache.set_state(block, MesiState::shared);
                }
            };
            if (config_.coherency == Coherency::directory) {
                if (const auto it = directory_[level].find(block); it != directory_[level].end()) {
                    const auto holders = it->second; // Invalidation may remove directory entries.
                    for (const auto peer : holders) visit(peer);
                }
            } else {
                for (std::size_t peer = 0; peer < l1_.size(); ++peer) visit(peer);
            }
        }
    }
    return shared;
}

std::byte MemorySystem::read_level(std::size_t hart, std::size_t level,
                                   std::uint64_t address, MemoryTiming* timing) {
    if (timing) timing->cycles = std::max(timing->cycles, level + 1);
    if (level == config_.cache_levels)
        return machine_.memory(static_cast<std::size_t>(address), 1).front();

    auto& target = cache(hart, level);
    if (const auto hit = target.read(address)) return *hit;
    const auto start = block_base(level, address);
    const auto width = std::size_t{1} << config_.caches[level].block_exponent;
    const auto count = std::min(width, machine_.memory_size() - static_cast<std::size_t>(start));
    // L3 is shared and its clients snoop before reaching it. With L3 as the
    // last enabled level, any modified private owner has already intervened.
    const bool shared = level < 2 && sync_peers(hart, start, count, false, timing);
    const auto requested = read_level(hart, level + 1, address, timing);
    const auto ram = machine_.memory(static_cast<std::size_t>(start), count);
    std::vector<std::byte> data(ram.begin(), ram.end());
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t lower = level + 1; lower < config_.cache_levels; ++lower) {
            if (const auto byte = cache(hart, lower).peek(start + i)) {
                data[i] = *byte;
                break;
            }
        }
    }
    const auto eviction = target.fill(address, data, shared ? MesiState::shared : MesiState::exclusive);
    if (eviction.valid) {
        remove_sharer(hart, level, eviction.block);
        for (const auto& byte : eviction.dirty)
            write_level(hart, level + 1, byte.address, byte.value, timing);
    }
    if (level < directory_.size() && config_.coherency == Coherency::directory)
        directory_[level][start].insert(hart);
    return requested;
}

// Demand stores allocate at write-back levels and bypass write-through misses.
// Internal writebacks update resident lines or continue toward RAM.
void MemorySystem::write_level(std::size_t hart, std::size_t level,
                                std::uint64_t address, std::byte value, MemoryTiming* timing, bool demand_store) {
    for (; level < config_.cache_levels; ++level) {
        if (timing) timing->cycles = std::max(timing->cycles, level + 1);
        auto& target = cache(hart, level);
        const bool write_back = config_.caches[level].write_policy == WritePolicy::write_back;
        if (target.state(address) == MesiState::invalid) {
            if (!demand_store || !write_back) continue;
            static_cast<void>(read_level(hart, level, address, timing));
            sync_peers(hart, address, 1, true, timing);
        }
        target.write(address, value, MesiState::modified);
        if (write_back) return;
    }
    if (timing) timing->cycles = std::max(timing->cycles, level + 1);
    machine_.memory(static_cast<std::size_t>(address), 1).front() = value;
}

// Serialize RAM, cache metadata, and reservation changes as one transaction.
void MemorySystem::write(const std::size_t hart, const std::uint32_t address,
                         std::span<const std::byte> value, MemoryTiming* timing) {
    const auto lock = lock_memory(mutex_, timing);
    struct Segment { std::uint64_t address; std::size_t count; };
    std::vector<Segment> segments;
    // Validate every translated page before making any portion of a store visible.
    for (std::size_t offset = 0; offset < value.size();) {
        const auto va = address + static_cast<std::uint32_t>(offset);
        const auto count = std::min(value.size() - offset, std::size_t{4096U - (va & 4095U)});
        const auto pa = physical(hart, va, AccessType::store, timing);
        check(hart, pa, count, timing);
        segments.push_back({pa, count});
        offset += count;
    }
    for (const auto& segment : segments) {
        write_physical(hart, segment.address, value.first(segment.count), timing);
        value = value.subspan(segment.count);
    }
}

void MemorySystem::write_physical(const std::size_t hart, const std::uint64_t translated,
                                  const std::span<const std::byte> value, MemoryTiming* timing) {
    for (std::size_t offset = 0; offset < value.size(); ++offset) {
        const auto address = translated + offset;
        sync_peers(hart, address, 1, true, timing);
        write_level(hart, 0, address, value[offset], timing, true);
        for (auto& reservation : reservations_) {
            if (reservation == (address & ~std::uint64_t{3})) reservation.reset();
        }
    }
}

void MemorySystem::check_atomic_alignment(std::size_t hart, std::uint32_t address,
                                          MemoryTiming* timing) {
    if ((address & 3U) == 0) return;
    if (timing) timing->fault = HartStatus::access_fault;
    else machine_.hart(hart).park(HartStatus::access_fault);
    throw std::out_of_range("misaligned atomic word access");
}

// The load and reservation must occur under the same lock.
std::uint32_t MemorySystem::load_reserved(std::size_t hart, std::uint32_t address,
                                          MemoryTiming* timing) {
    const auto lock = lock_memory(mutex_, timing);
    check_atomic_alignment(hart, address, timing);
    const auto pa = physical(hart, address, AccessType::load, timing);
    check(hart, pa, 4, timing);
    const auto word = word_from_bytes(read_physical(hart, pa, 4, timing));
    reservations_[hart] = pa;
    return word;
}

// An SC attempt consumes the reservation. Test and write are indivisible.
bool MemorySystem::store_conditional(std::size_t hart, std::uint32_t address,
                                     std::uint32_t value, MemoryTiming* timing) {
    const auto lock = lock_memory(mutex_, timing);
    const auto reservation = reservations_[hart];
    reservations_[hart].reset();
    check_atomic_alignment(hart, address, timing);
    const auto pa = physical(hart, address, AccessType::store, timing);
    check(hart, pa, 4, timing);
    if (reservation != pa) return false;
    write_physical(hart, pa, word_bytes(value), timing);
    return true;
}

std::uint32_t MemorySystem::atomic(std::size_t hart, std::uint32_t address,
    const std::function<std::uint32_t(std::uint32_t)>& operation, MemoryTiming* timing) {
    const auto lock = lock_memory(mutex_, timing);
    check_atomic_alignment(hart, address, timing);
    const auto pa = physical(hart, address, AccessType::store, timing);
    check(hart, pa, 4, timing);
    const auto previous = word_from_bytes(read_physical(hart, pa, 4, timing));
    write_physical(hart, pa, word_bytes(operation(previous)), timing);
    return previous;
}

}  // namespace isa
