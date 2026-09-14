# RV32IMA Virtual Machine

A C++23 virtual-machine project for the 32-bit RISC-V
RV32IMA(Zicsr)(Zicntr) instruction set. The completed machine will load a
32-bit little-endian RISC-V ELF executable and process its instructions through
fetch, decode, execute, memory, and writeback stages.

This repository is under active development for a course assignment. It is not
yet a complete RISC-V emulator.

## Current Part I status

The current implementation provides:

- typed configuration defaults for every required switch;
- case-sensitive command-line parsing and validation;
- configuration-file parsing with comments and blank lines;
- last-value-wins handling for duplicate configuration keys;
- precedence of command line over configuration file over defaults;
- rejection of `f`, `i`, and `o` inside configuration files;
- configurable physical RAM and multiple HART objects;
- 32 fixed-width integer registers per HART with enforced `x0` behavior;
- an explicitly uninitialized stack pointer (`x2`) until startup writes it;
- per-HART program counter and required CSR storage;
- branch-free 32-bit sign extension;
- HART running, stopped, access-fault, page-fault, and illegal-instruction states;
- SATP hardwiring when the MMU is disabled;
- a per-HART branch predictor with the required two-bit shift history;
- SV32 two-level page-table walking, permission checks, and all four
  address/ASID forms of TLB invalidation;
- double-buffered pipeline registers;
- a five-thread, barrier-synchronized, frequency-paced pipeline clock;
- configurable per-HART L1/L2 caches and a shared L3 cache;
- cache placement, replacement, write policies, and MESI invalidation;
- an MMU/TLB-to-cache-to-RAM memory seam;
- LR/SC reservations and locked atomic read-modify-write operations; and
- dormant-HART fetch behavior that freezes execution and emits a NOP without
  reading memory.

Part II ELF loading is intentionally outside this submission milestone.

## Requirements

- A compiler with C++23 support
- CMake 3.20 or newer
- A build system supported by CMake

The project uses only the C++ standard library and has no external runtime
dependencies.

On macOS, verify the tools are available:

```sh
clang++ --version
cmake --version
```

If CMake is missing and Homebrew is installed, install it with:

```sh
brew install cmake
```

## Quick start

Clone the repository and enter its directory:

```sh
git clone https://github.com/swathiblrs/riscv32ima-virtual-machine.git
cd riscv32ima-virtual-machine
```

If the repository is already on the computer, open Terminal and enter the
existing project directory instead:

```sh
cd "/Users/swathibs/Desktop/projects/Computer Organisation Project"
```

### 1. Build

Configure and compile from the repository root:

```sh
cmake -S . -B build
cmake --build build
```

The resulting executable is `build/isa` for a single-configuration generator.
Multi-configuration generators may place it in a configuration subdirectory.

### 2. Run the tests

Run every registered test and print details if a test fails:

```sh
ctest --test-dir build --output-on-failure
```

A successful run should end with output similar to:

```text
100% tests passed, 0 tests failed out of 5
```

### 3. Run the program

An input ELF path is required:

```sh
./build/isa -i program.elf
```

Expected Part I output is similar to:

```text
RV32IMA machine: 4 HART(s), 1048576 bytes RAM, input program.elf
```

Part I validates and records the input path but does not open the ELF yet, so
`program.elf` may be a placeholder until the Part II loader is implemented.

Run with custom machine settings:

```sh
./build/isa -i program.elf -harts 2 -mem 512K -hz 1000 -mmu off
```

Expected output:

```text
RV32IMA machine: 2 HART(s), 524288 bytes RAM, input program.elf
```

### Direct Clang fallback

If CMake cannot be installed, build the executable directly with Apple Clang:

```sh
clang++ -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
  -Werror -pthread -Iinclude \
  src/config/config.cpp \
  src/machine/branch_predictor.cpp \
  src/machine/cache.cpp \
  src/machine/machine.cpp \
  src/machine/mmu.cpp \
  src/pipeline/pipeline.cpp \
  src/main.cpp \
  -o isa
```

Then run it from the repository root:

```sh
./isa -i program.elf
```

The CMake workflow is preferred because it also builds and registers all tests.

## Configuration

Configuration may come from built-in defaults, an optional file, and command
line switches. The precedence is:

```text
command line > configuration file > built-in defaults
```

For example:

```sh
./build/isa -f machine.conf -i program.elf -harts 2 -mem 512K
```

The input file is accepted by the Part I configuration layer, but ELF loading
will be added in Part II.

### Command-line switches

| Switch | Default | Accepted value |
| --- | --- | --- |
| `-f` | none | Configuration-file path |
| `-i` | required | Input ELF path |
| `-o` | `-` | Output path or `-` for standard output |
| `-m` | `on` | `on` or `off` |
| `-a` | `on` | `on` or `off` |
| `-mem` | `1M` | Bytes with optional binary `K`, `M`, or `G` suffix |
| `-harts` | `4` | Integer from 1 through 16 |
| `-hz` | `100` | Hertz with optional decimal `K`, `M`, or `G` suffix |
| `-cL` | `3` | Cache levels from 0 through 3 |
| `-c1`, `-c2`, `-c3` | `dm`, `sa,3`, `fa` | `dm`, `sa,N`, or `fa` |
| `-cS1`, `-cS2`, `-cS3` | `1K`, `2K`, `4K` | Bytes with optional binary suffix |
| `-cB1`, `-cB2`, `-cB3` | `4`, `5`, `6` | Cache-block power-of-two exponent |
| `-cW1`, `-cW2`, `-cW3` | `wt`, `wt`, `wb` | `wt` or `wb` |
| `-cE1`, `-cE2`, `-cE3` | `fifo`, `lru`, `lfu` | `fifo`, `lru`, or `lfu` |
| `-cC` | `snoop` | `none`, `snoop`, or `dir` |
| `-bp` | `64` | Branch-predictor row count; 0 disables it |
| `-bpD` | `0` | Default two-bit prediction from 0 through 3 |
| `-mmu` | `on` | `on` or `off` |
| `-tlb` | `8` | TLB slot count; 0 disables it |
| `-tlbE` | `lru` | `fifo`, `lru`, or `lfu` |

All switches and values are case-sensitive. An unknown switch, invalid value,
missing switch value, inaccessible configuration file, or missing `-i` is a
fatal configuration error.

### Configuration files

Configuration files use a key and value separated by whitespace. Keys omit the
command-line dash. Blank lines are ignored, and `#` begins a comment. If a key
appears repeatedly, its final value wins.

```text
harts 2
m on
a off
mem 512K       # 524,288 bytes
hz 10M
c1 dm
c2 sa,4
c3 fa
mmu on
tlb 32
```

The `f`, `i`, and `o` keys are forbidden in configuration files. Input, output,
and configuration-file paths must be supplied on the command line.

## Testing coverage

To repeat the complete test suite at any time:

```sh
ctest --test-dir build --output-on-failure
```

The tests cover configuration defaults, valid and boundary values, size
suffixes, malformed input, unknown switches, duplicate file keys, forbidden
file keys, precedence, memory bounds, registers, CSRs, sign extension, SV32,
TLB fences, branch prediction, cache visibility, LR/SC, atomics, pipeline
barriers, and dormant-HART fetch behavior.

## Source layout

```text
include/config/     configuration declarations
include/machine/    machine and HART declarations
src/config/         configuration definitions
src/machine/        machine and HART definitions
include/pipeline/   pipeline latch and stage declarations
src/pipeline/       two-phase clock and dormant-fetch foundation
src/main.cpp        command-line entry point
tests/              automated tests and future fixtures
```

Declarations and definitions are kept in separate `.hpp` and `.cpp` files.
Architectural state uses fixed-width integer types rather than host-sized
`int` or `long` types.

## Course submission notes

GitHub is used for version control, but the assignment submission must be made
through Canvas. Before submitting Part I:

1. Complete every required Part I subsystem and remove debugging code.
2. Add a commented header containing the author's name, date, and synopsis to
   each submitted source file.
3. Comment every function and important implementation decision.
4. Create `RUBRIC.1.md` from the Canvas rubric.
5. Justify each claimed score with exact filenames and line numbers.
6. Complete the Canvas rubric self-assessment.
7. Upload only the files requested for Part I and verify the uploaded copies.

Later submissions must use the corresponding `RUBRIC.X.md` filename, where
`X` is the project part number.
