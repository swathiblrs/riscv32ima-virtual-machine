#pragma once

#include "config/config.hpp"
#include "machine/cache.hpp"
#include <cstdint>
#include <functional>
#include <memory>

namespace isa {

// Input returns one unsigned byte or -1 without waiting for a character.
struct HostIo {
    std::function<int()> read_character;
    std::function<void(std::uint8_t)> write_character;
};

class Runtime {
public:
    Runtime(Machine& machine, const Config& config, HostIo io);
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    // A zero limit runs until exit or every hart parks. Tests can bound execution.
    int run(std::size_t maximum_cycles = 0);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace isa
