#include "machine/machine.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

int main() {
    isa::Machine machine(64, 2);

    machine.hart(0).write_register(0, 99);
    assert(machine.hart(0).read_register(0) == 0);
    machine.hart(0).write_register(1, 42);
    assert(machine.hart(0).read_register(1) == 42);
    assert(machine.hart(1).read_csr(isa::Csr::mhartid) == 1);

    machine.hart(0).set_cycle(UINT64_C(0x123456789ABCDEF0));
    assert(machine.hart(0).read_csr(isa::Csr::cycle) == UINT32_C(0x9ABCDEF0));
    assert(machine.hart(0).read_csr(isa::Csr::cycleh) == UINT32_C(0x12345678));

    assert(isa::sign_extend(0b0111, 3) == 7);
    assert(isa::sign_extend(0b1000, 3) == UINT32_C(0xFFFFFFF8));
    assert(isa::sign_extend(UINT32_C(0x80000000), 31) == UINT32_C(0x80000000));

    machine.memory(63, 1).front() = std::byte{0x2A};
    assert(machine.memory(63, 1).front() == std::byte{0x2A});

    bool rejected = false;
    try {
        static_cast<void>(machine.memory(63, 2));
    } catch (const std::out_of_range&) {
        rejected = true;
    }
    assert(rejected);
}
