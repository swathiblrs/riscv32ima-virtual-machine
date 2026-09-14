// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies cached visibility, atomic reservations, and physical access faults.
#include "machine/cache.hpp"
#include <array>
#include <cassert>
#include <cstring>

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
}
