// Swathi Bangalore Satish (NetID: sbangal1), 2026-09-14
// Declares validated Part I command-line and configuration-file settings.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <string_view>

namespace isa {

enum class Toggle { off, on };
enum class CacheKind { direct_mapped, set_associative, fully_associative };
enum class WritePolicy { write_back, write_through };
enum class EvictionPolicy { fifo, lru, lfu };
enum class Coherency { none, snoop, directory };

struct CacheConfig {
    CacheKind kind{CacheKind::direct_mapped};
    std::uint8_t ways_exponent{};
    std::uint64_t size_bytes{};
    std::uint8_t block_exponent{};
    WritePolicy write_policy{WritePolicy::write_through};
    EvictionPolicy eviction_policy{EvictionPolicy::fifo};
};

struct Config {
    std::filesystem::path input_file;
    std::string output_file{"-"};
    Toggle rv32m{Toggle::on};
    Toggle rv32a{Toggle::on};
    std::uint64_t memory_bytes{1024U * 1024U};
    std::uint8_t hart_count{4};
    std::uint64_t frequency_hz{100};
    std::uint8_t cache_levels{3};
    std::array<CacheConfig, 3> caches{{
        {CacheKind::direct_mapped, 0, 1024, 4, WritePolicy::write_through,
         EvictionPolicy::fifo},
        {CacheKind::set_associative, 3, 2048, 5, WritePolicy::write_through,
         EvictionPolicy::lru},
        {CacheKind::fully_associative, 0, 4096, 6, WritePolicy::write_back,
         EvictionPolicy::lfu},
    }};
    Coherency coherency{Coherency::snoop};
    std::uint64_t branch_predictor_rows{64};
    std::uint8_t default_prediction{0};
    Toggle mmu{Toggle::on};
    std::uint64_t tlb_slots{8};
    EvictionPolicy tlb_eviction{EvictionPolicy::lru};
};

class ConfigError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Parse defaults, an optional configuration file, and CLI overrides in that order.
[[nodiscard]] Config parse_config(int argc, const char* const argv[]);

// Parse a configuration file into an existing configuration object.
void apply_config_file(Config& config, const std::filesystem::path& path);

// Print the accepted switches and their defaults.
void print_usage(std::ostream& output, std::string_view program_name);

}  // namespace isa
