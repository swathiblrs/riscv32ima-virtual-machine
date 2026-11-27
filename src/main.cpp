// Swathi Bangalore Satish (NetID: sbangal1)
// Load an ELF and run every hart through the five-stage pipeline.
#include "config/config.hpp"
#include "elf/elf_loader.hpp"
#include "runtime/runtime.hpp"

#include <cerrno>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <unistd.h>

int main(const int argc, const char* const argv[]) {
    try {
        const isa::Config config = isa::parse_config(argc, argv);
        isa::Machine machine(
            static_cast<std::size_t>(config.memory_bytes), config.hart_count,
            config.mmu == isa::Toggle::on,
            static_cast<std::size_t>(config.branch_predictor_rows),
            config.default_prediction);
        static_cast<void>(isa::load_elf(config.input_file, machine));
        std::ofstream file;
        std::ostream* output = &std::cout;
        if (config.output_file != "-") {
            file.open(config.output_file, std::ios::binary);
            if (!file) throw std::runtime_error("cannot open output file");
            output = &file;
        }
        isa::HostIo io;
        io.read_character = [] {
            pollfd descriptor{STDIN_FILENO, POLLIN, 0};
            int ready;
            do { ready = ::poll(&descriptor, 1, 0); } while (ready < 0 && errno == EINTR);
            if (ready <= 0 || (descriptor.revents & (POLLIN | POLLHUP)) == 0) return -1;
            unsigned char byte{};
            return ::read(STDIN_FILENO, &byte, 1) == 1 ? static_cast<int>(byte) : -1;
        };
        io.write_character = [output](std::uint8_t character) {
            output->put(static_cast<char>(character));
            output->flush();
            if (!*output) throw std::runtime_error("output write failed");
        };
        isa::Runtime runtime(machine, config, std::move(io));
        return runtime.run();
    } catch (const isa::ConfigError& error) {
        std::cerr << "error: " << error.what() << '\n';
        isa::print_usage(std::cerr, argc > 0 ? argv[0] : "isa");
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
