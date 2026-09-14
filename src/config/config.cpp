// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Parses defaults, configuration files, and command-line overrides.
#include "config/config.hpp"

#include <charconv>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <utility>
#include <vector>

namespace isa {

namespace {

using Entries = std::vector<std::pair<std::string, std::string>>;

// Parse the entire token as an unsigned integer; partial conversions are errors.
std::uint64_t parse_unsigned(
    const std::string_view text, const std::string_view key) {
    std::uint64_t result{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), result);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw ConfigError("invalid value for " + std::string(key) + ": " + std::string(text));
    }
    return result;
}

// Apply binary suffixes to memory sizes and decimal suffixes to frequencies.
std::uint64_t parse_scaled(
    std::string_view text, const std::uint64_t base, const std::string_view key) {
    std::uint64_t multiplier = 1;
    if (!text.empty()) {
        const char suffix = text.back();
        if (suffix == 'K' || suffix == 'M' || suffix == 'G') {
            text.remove_suffix(1);
            multiplier = suffix == 'K' ? base : suffix == 'M' ? base * base : base * base * base;  // K/M/G scale.
        }
    }
    const std::uint64_t number = parse_unsigned(text, key);
    if (number > std::numeric_limits<std::uint64_t>::max() / multiplier) {
        throw ConfigError("value for " + std::string(key) + " is too large");
    }
    return number * multiplier;
}

// Accept only the assignment's case-sensitive on/off spelling.
Toggle parse_toggle(const std::string_view value, const std::string_view key) {
    if (value == "on") return Toggle::on;
    if (value == "off") return Toggle::off;
    throw ConfigError("invalid value for " + std::string(key) + ": " + std::string(value));
}

// Decode the three policies shared by caches and the TLB.
EvictionPolicy parse_eviction(const std::string_view value, const std::string_view key) {
    if (value == "fifo") return EvictionPolicy::fifo;
    if (value == "lru") return EvictionPolicy::lru;
    if (value == "lfu") return EvictionPolicy::lfu;
    throw ConfigError("invalid value for " + std::string(key) + ": " + std::string(value));
}

// Decode direct, fully associative, or 2^N-way set-associative organization.
CacheKind parse_cache_kind(
    const std::string_view value, std::uint8_t& ways, const std::string_view key) {
    ways = 0;
    if (value == "dm") return CacheKind::direct_mapped;
    if (value == "fa") return CacheKind::fully_associative;
    if (value.starts_with("sa,")) {
        const std::uint64_t exponent = parse_unsigned(value.substr(3), key);
        if (exponent > 63) throw ConfigError("set-associative exponent must be 0..63");
        ways = static_cast<std::uint8_t>(exponent);
        return CacheKind::set_associative;
    }
    throw ConfigError("invalid value for " + std::string(key) + ": " + std::string(value));
}

// Convert a one-based cache key suffix into the zero-based configuration array.
std::size_t cache_index(const std::string_view key) {
    return static_cast<std::size_t>(key.back() - '1');
}

// Validate and apply one non-file configuration key to typed storage.
void apply_entry(Config& config, const std::string_view key, const std::string_view value) {
    if (key == "m") config.rv32m = parse_toggle(value, key);  // Keys omit the command-line dash.
    else if (key == "a") config.rv32a = parse_toggle(value, key);
    else if (key == "mem") {
        config.memory_bytes = parse_scaled(value, 1024, key);
        if (config.memory_bytes == 0) throw ConfigError("mem must be greater than zero");
    }
    else if (key == "harts") {
        const auto count = parse_unsigned(value, key);
        if (count < 1 || count > 16) throw ConfigError("harts must be in the range 1..16");
        config.hart_count = static_cast<std::uint8_t>(count);
    } else if (key == "hz") {
        config.frequency_hz = parse_scaled(value, 1000, key);
        if (config.frequency_hz == 0) throw ConfigError("hz must be greater than zero");
    } else if (key == "cL") {
        const auto levels = parse_unsigned(value, key);
        if (levels > 3) throw ConfigError("cL must be in the range 0..3");
        config.cache_levels = static_cast<std::uint8_t>(levels);
    } else if (key == "c1" || key == "c2" || key == "c3") {
        auto& cache = config.caches[cache_index(key)];
        cache.kind = parse_cache_kind(value, cache.ways_exponent, key);
    } else if (key == "cS1" || key == "cS2" || key == "cS3") {
        config.caches[cache_index(key)].size_bytes = parse_scaled(value, 1024, key);
        if (config.caches[cache_index(key)].size_bytes == 0)
            throw ConfigError("cache size must be greater than zero");
    } else if (key == "cB1" || key == "cB2" || key == "cB3") {
        const auto exponent = parse_unsigned(value, key);
        if (exponent > 63) throw ConfigError("cache block exponent must be 0..63");
        config.caches[cache_index(key)].block_exponent = static_cast<std::uint8_t>(exponent);
    } else if (key == "cW1" || key == "cW2" || key == "cW3") {
        if (value == "wb") config.caches[cache_index(key)].write_policy = WritePolicy::write_back;
        else if (value == "wt") config.caches[cache_index(key)].write_policy = WritePolicy::write_through;
        else throw ConfigError("invalid value for " + std::string(key) + ": " + std::string(value));
    } else if (key == "cE1" || key == "cE2" || key == "cE3") {
        config.caches[cache_index(key)].eviction_policy = parse_eviction(value, key);
    } else if (key == "cC") {
        if (value == "none") config.coherency = Coherency::none;
        else if (value == "snoop") config.coherency = Coherency::snoop;
        else if (value == "dir") config.coherency = Coherency::directory;
        else throw ConfigError("invalid value for cC: " + std::string(value));
    } else if (key == "bp") config.branch_predictor_rows = parse_unsigned(value, key);
    else if (key == "bpD") {
        const auto prediction = parse_unsigned(value, key);
        if (prediction > 3) throw ConfigError("bpD must be in the range 0..3");
        config.default_prediction = static_cast<std::uint8_t>(prediction);
    } else if (key == "mmu") config.mmu = parse_toggle(value, key);
    else if (key == "tlb") config.tlb_slots = parse_unsigned(value, key);
    else if (key == "tlbE") config.tlb_eviction = parse_eviction(value, key);
    else throw ConfigError("unknown configuration key: " + std::string(key));
}

// Collect CLI values first so the optional file can be applied before CLI overrides.
Entries collect_cli(const int argc, const char* const argv[], std::filesystem::path& file) {
    Entries entries;
    for (int index = 1; index < argc; index += 2) {
        const std::string_view argument{argv[index]};
        if (!argument.starts_with('-') || argument.size() == 1) {
            throw ConfigError("invalid switch: " + std::string(argument));
        }
        if (index + 1 >= argc) throw ConfigError("missing value for switch " + std::string(argument));
        const std::string key{argument.substr(1)};
        const std::string value{argv[index + 1]};
        if (key == "f") file = value;  // Read the file only after CLI syntax is validated.
        else if (key == "i" || key == "o") entries.emplace_back(key, value);
        else {
            Config validation;
            apply_entry(validation, key, value);
            entries.emplace_back(key, value);
        }
    }
    return entries;
}

}  // namespace

// Parse top-to-bottom so later duplicate keys replace earlier values naturally.
void apply_config_file(Config& config, const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw ConfigError("cannot open configuration file: " + path.string());

    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        const std::size_t comment = line.find('#');
        if (comment != std::string::npos) line.erase(comment);  // Strip inline/full-line comments.
        std::istringstream fields(line);
        std::string key;
        std::string value;
        std::string extra;
        if (!(fields >> key)) continue;
        if (!(fields >> value) || (fields >> extra)) {
            throw ConfigError(path.string() + ':' + std::to_string(line_number) +
                              ": expected one key and one value");
        }
        if (key == "f" || key == "i" || key == "o") {
            throw ConfigError(path.string() + ':' + std::to_string(line_number) +
                              ": key " + key + " is forbidden in configuration files");
        }
        try {
            apply_entry(config, key, value);
        } catch (const ConfigError& error) {
            throw ConfigError(path.string() + ':' + std::to_string(line_number) + ": " + error.what());
        }
    }
}

// Enforce the required defaults < file < command-line precedence sequence.
Config parse_config(const int argc, const char* const argv[]) {
    Config config;
    std::filesystem::path config_file;
    const Entries cli_entries = collect_cli(argc, argv, config_file);
    if (!config_file.empty()) apply_config_file(config, config_file);

    for (const auto& [key, value] : cli_entries) {
        if (key == "i") config.input_file = value;
        else if (key == "o") config.output_file = value;
        else apply_entry(config, key, value);
    }
    if (config.input_file.empty()) throw ConfigError("required switch -i was not provided");
    return config;
}

// Keep fatal-error help synchronized with the switches recognized above.
void print_usage(std::ostream& output, const std::string_view program_name) {
    output << "Usage: " << program_name << " -i ELF_FILE [switch value ...]\n"
           << "  -f FILE  configuration file       -o FILE  output file (default -)\n"
           << "  -m on|off  -a on|off  -mem SIZE  -harts 1..16  -hz RATE\n"
           << "  -cL 0..3  -c1/-c2/-c3 dm|sa,N|fa  -cS1/-cS2/-cS3 SIZE\n"
           << "  -cB1/-cB2/-cB3 N  -cW1/-cW2/-cW3 wb|wt\n"
           << "  -cE1/-cE2/-cE3 fifo|lru|lfu  -cC none|snoop|dir\n"
           << "  -bp ROWS  -bpD 0..3  -mmu on|off  -tlb SLOTS  -tlbE fifo|lru|lfu\n";
}

}  // namespace isa
