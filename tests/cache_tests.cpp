// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies cached visibility, atomic reservations, and physical access faults.
#include "machine/cache.hpp"
#include <array>
#include <cassert>
#include <cstring>
#include <thread>
#include <vector>

int main() {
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
