// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Verifies Part I defaults, validation, file syntax, and precedence.
#include "config/config.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

isa::Config parse(std::initializer_list<const char*> arguments) {
    return isa::parse_config(
        static_cast<int>(arguments.size()), arguments.begin());
}

template <typename Function>
void expect_error(Function function) {
    bool rejected = false;
    try {
        function();
    } catch (const isa::ConfigError&) {
        rejected = true;
    }
    assert(rejected);
}

}  // namespace

int main() {
    const isa::Config defaults = parse({"isa", "-i", "program.elf"});
    assert(defaults.input_file == "program.elf");
    assert(defaults.memory_bytes == 1024U * 1024U);
    assert(defaults.hart_count == 4);
    assert(defaults.frequency_hz == 100);
    assert(defaults.cache_levels == 3);
    assert(defaults.branch_predictor_rows == 64);
    assert(defaults.mmu == isa::Toggle::on);

    const isa::Config boundaries = parse({
        "isa", "-i", "p.elf", "-harts", "16", "-mem", "2G", "-hz", "10M",
        "-cL", "0", "-bpD", "3", "-mmu", "off", "-c2", "sa,4"});
    assert(boundaries.hart_count == 16);
    assert(boundaries.memory_bytes == UINT64_C(2) * 1024U * 1024U * 1024U);
    assert(boundaries.frequency_hz == UINT64_C(10'000'000));
    assert(boundaries.caches[1].kind == isa::CacheKind::set_associative);
    assert(boundaries.caches[1].ways_exponent == 4);

    const auto path = std::filesystem::temp_directory_path() / "isa-config-test.conf";
    {
        std::ofstream file(path);
        file << "# comment\n harts 2\nmem 512K # inline\nharts 3\na off\n";
    }
    const std::string path_text = path.string();
    const char* file_arguments[] = {
        "isa", "-f", path_text.c_str(), "-i", "p.elf", "-harts", "5"};
    const isa::Config precedence = isa::parse_config(7, file_arguments);
    assert(precedence.memory_bytes == 512U * 1024U);
    assert(precedence.hart_count == 5);
    assert(precedence.rv32a == isa::Toggle::off);
    std::filesystem::remove(path);

    {
        std::ofstream file(path);
        file << "i forbidden.elf\n";
    }
    expect_error([&] {
        isa::Config config;
        isa::apply_config_file(config, path);
    });
    std::filesystem::remove(path);

    expect_error([] { static_cast<void>(parse({"isa"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i", "x", "-harts", "0"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i", "x", "-bpD", "4"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i", "x", "-unknown", "1"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i", "x", "-mem", "0"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i", "x", "-hz", "0"})); });
    expect_error([] { static_cast<void>(parse({"isa", "-i", "x", "-cS1", "0"})); });
}
