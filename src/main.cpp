// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Validates Part I configuration and constructs the requested virtual machine.
#include "config/config.hpp"
#include "machine/machine.hpp"

#include <iostream>

int main(const int argc, const char* const argv[]) {
    try {
        const isa::Config config = isa::parse_config(argc, argv);
        isa::Machine machine(
            static_cast<std::size_t>(config.memory_bytes), config.hart_count,
            config.mmu == isa::Toggle::on,
            static_cast<std::size_t>(config.branch_predictor_rows),
            config.default_prediction);
        std::cout << "RV32IMA machine: " << machine.hart_count() << " HART(s), "
                  << machine.memory_size() << " bytes RAM, input "
                  << config.input_file.string() << '\n';
        return 0;
    } catch (const isa::ConfigError& error) {
        std::cerr << "error: " << error.what() << '\n';
        isa::print_usage(std::cerr, argc > 0 ? argv[0] : "isa");
        return 1;
    }
}
