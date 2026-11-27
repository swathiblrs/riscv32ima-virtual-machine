#pragma once
#include <cstdint>

namespace isa {
// Per-HART recovery signals, computed on rising and consumed only on falling.
// Decode, execute, and memory each own their stage signals. The clock's first
// barrier finishes every writer before fetch/decode inspect these signals;
// its second barrier finishes every reader before the next rising edge.
struct PipelineControl {
    bool decode_stall{}, decode_fault{};
    bool execute_stall{}, execute_fault{}, redirect{};
    std::uint32_t redirect_pc{};
    bool memory_stall{}, memory_fault{};
    bool serialize{};
    bool precise_faults{};
};
} // namespace isa
