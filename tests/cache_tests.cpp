// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies cached visibility, atomic reservations, and physical access faults.
#include "machine/cache.hpp"
#include <array>
#include <algorithm>
#include <cassert>
#include <cstring>
#include <thread>
#include <vector>

namespace {
void check_replacement() {
    const std::array block{std::byte{1}, std::byte{}, std::byte{}, std::byte{}};
    for (const auto kind : {isa::CacheKind::set_associative, isa::CacheKind::fully_associative}) {
        for (const auto policy : {isa::EvictionPolicy::fifo, isa::EvictionPolicy::lru,
                                  isa::EvictionPolicy::lfu}) {
            const isa::CacheConfig config{kind, 1, 8, 2, isa::WritePolicy::write_through, policy};
            isa::Cache cache(config);
            cache.fill(0, block, isa::MesiState::exclusive);
            cache.fill(4, block, isa::MesiState::exclusive);
            assert(cache.read(0) && cache.read(0));
            const auto evicted = cache.fill(8, block, isa::MesiState::exclusive);
            assert(evicted.valid && evicted.block == (policy == isa::EvictionPolicy::fifo ? 0U : 4U));
        }
    }
    // A hit on the oldest line makes it newest for LRU but not frequent for LFU.
    for (const auto policy : {isa::EvictionPolicy::lru, isa::EvictionPolicy::lfu}) {
        isa::Cache cache({isa::CacheKind::set_associative, 1, 8, 2,
                          isa::WritePolicy::write_through, policy});
        cache.fill(0, block, isa::MesiState::exclusive);
        cache.fill(4, block, isa::MesiState::exclusive);
        assert(cache.read(4) && cache.read(4) && cache.read(0));
        assert(cache.fill(8, block, isa::MesiState::exclusive).block ==
               (policy == isa::EvictionPolicy::lru ? 4U : 0U));
    }
}

void check_policies() {
    for (const auto policy : {isa::WritePolicy::write_through, isa::WritePolicy::write_back}) {
        isa::Config config;
        config.cache_levels = 2;
        config.caches[0] = {isa::CacheKind::direct_mapped, 0, 4, 2, policy};
        config.caches[1] = {isa::CacheKind::direct_mapped, 0, 8, 2, policy};
        isa::Machine machine(64, 1);
        std::ranges::fill(machine.memory(0, 64), std::byte{});
        isa::MemorySystem memory(machine, config);
        const std::array byte{std::byte{0x42}};
        isa::MemoryTiming timing;
        assert(memory.read(0, 0, 1, isa::AccessType::load, &timing).front() == std::byte{});
        assert(timing.total_cycles() == 3);
        static_cast<void>(memory.read(0, 4, 1, isa::AccessType::load));
        static_cast<void>(memory.read(0, 0, 1, isa::AccessType::load, &timing));
        assert(timing.total_cycles() == 2); // L2 hit refills L1.
        static_cast<void>(memory.read(0, 0, 1, isa::AccessType::load, &timing));
        assert(timing.total_cycles() == 1);
        memory.write(0, 12, byte); // Cold store: only write-back allocates.
        assert(memory.read(0, 12, 1, isa::AccessType::load, &timing).front() == byte.front());
        assert(timing.total_cycles() == (policy == isa::WritePolicy::write_back ? 1U : 3U));
        static_cast<void>(memory.read(0, 0, 1, isa::AccessType::load));
        memory.write(0, 0, byte);
        const auto write_back = policy == isa::WritePolicy::write_back;
        assert(machine.memory(0, 1).front() == (write_back ? std::byte{} : byte.front()));
        static_cast<void>(memory.read(0, 4, 1, isa::AccessType::load));
        assert(machine.memory(0, 1).front() == (write_back ? std::byte{} : byte.front()));
        static_cast<void>(memory.read(0, 8, 1, isa::AccessType::load));
        assert(machine.memory(0, 1).front() == byte.front());
    }
}

void check_coherence(isa::Coherency mode) {
    isa::Config config;
    config.coherency = mode;
    config.caches[0] = {isa::CacheKind::direct_mapped, 0, 16, 2, isa::WritePolicy::write_back};
    config.caches[1] = {isa::CacheKind::set_associative, 1, 32, 3, isa::WritePolicy::write_back};
    config.caches[2] = {isa::CacheKind::fully_associative, 0, 64, 4, isa::WritePolicy::write_back};
    isa::Machine machine(512, 2);
    std::ranges::fill(machine.memory(0, 512), std::byte{});
    isa::MemorySystem memory(machine, config);
    const std::array initial{std::byte{0x7f}};
    static_cast<void>(memory.read(1, 0, 1, isa::AccessType::load)); // Cache a stale copy.
    memory.write(0, 0, initial);
    assert(machine.memory(0, 1).front() == std::byte{});
    const auto observed = memory.read(1, 0, 1, isa::AccessType::load).front();
    if (mode == isa::Coherency::none) {
        assert(observed == std::byte{});
        return;
    }
    assert(observed == initial.front());

    // Compare interleaved accesses with a flat byte model through evictions.
    std::array<std::byte, 128> model{};
    model[0] = initial.front();
    std::uint32_t seed = 17;
    for (unsigned i = 0; i < 800; ++i) {
        seed = seed * 1664525U + 1013904223U;
        const auto hart = (seed >> 10U) & 1U;
        const auto address = (seed >> 16U) & 127U;
        if ((seed >> 30U) == 0) {
            assert(memory.read(hart, address, 1, isa::AccessType::load).front() == model[address]);
        } else {
            model[address] = static_cast<std::byte>(seed & 0xffU);
            memory.write(hart, address, std::span{model}.subspan(address, 1));
        }
    }
    for (std::size_t hart = 0; hart < 2; ++hart)
        assert(memory.read(hart, 0, model.size(), isa::AccessType::load) ==
               std::vector<std::byte>(model.begin(), model.end()));
}
} // namespace

int main() {
    check_replacement();
    check_policies();
    check_coherence(isa::Coherency::snoop);
    check_coherence(isa::Coherency::directory);
    check_coherence(isa::Coherency::none);
    isa::Config config;
    config.cache_levels = 3;
    config.mmu = isa::Toggle::off;
    isa::Machine machine(4096, 2, false);
    isa::MemorySystem memory(machine, config);

    const std::array<std::byte, 4> input{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4}};
    memory.write(0, 32, input);
    assert(memory.read(1, 32, 4, isa::AccessType::load) ==
           std::vector<std::byte>(input.begin(), input.end()));

    std::uint32_t initial = 7;
    memory.write(0, 64, std::as_bytes(std::span{&initial, 1}));
    assert(memory.load_reserved(0, 64) == 7);
    assert(memory.store_conditional(0, 64, 9));
    assert(memory.load_reserved(0, 64) == 9);
    memory.write(1, 64, std::as_bytes(std::span{&initial, 1}));
    assert(!memory.store_conditional(0, 64, 10));

    const auto old = memory.atomic(0, 64, [](const std::uint32_t value) { return value + 5; });
    assert(old == 7);
    assert(memory.load_reserved(0, 64) == 12);

    bool fault = false;
    try { static_cast<void>(memory.read(0, 4095, 2, isa::AccessType::load)); }
    catch (...) { fault = true; }
    assert(fault);
    assert(machine.hart(0).status() == isa::HartStatus::access_fault);

    // Concurrent AMOs must never lose an update.
    isa::Machine atomic_machine(4096, 2, false);
    isa::MemorySystem atomic_memory(atomic_machine, config);
    std::uint32_t zero = 0;
    atomic_memory.write(0, 128, std::as_bytes(std::span{&zero, 1}));
    std::vector<std::jthread> workers;
    for (std::size_t worker = 0; worker < 4; ++worker) {
        workers.emplace_back([&atomic_memory, worker] {
            for (std::size_t count = 0; count < 250; ++count) {
                static_cast<void>(atomic_memory.atomic(
                    worker % 2, 128, [](const std::uint32_t value) { return value + 1; }));
            }
        });
    }
    workers.clear();  // jthread destruction joins every worker before verification.
    assert(atomic_memory.load_reserved(0, 128) == 1000);

    // Reservations are architectural and must invalidate even with -cC none.
    isa::Config no_coherence = config;
    no_coherence.coherency = isa::Coherency::none;
    isa::Machine reservation_machine(4096, 2, false);
    isa::MemorySystem reservation_memory(reservation_machine, no_coherence);
    reservation_memory.write(0, 256, std::as_bytes(std::span{&zero, 1}));
    static_cast<void>(reservation_memory.load_reserved(0, 256));
    reservation_memory.write(1, 256, std::as_bytes(std::span{&initial, 1}));
    assert(!reservation_memory.store_conditional(0, 256, 10));
}
