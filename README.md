# RV32IMA Virtual Machine

## Requirements

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library.

## Download

Clone the repository and enter its root directory:

```sh
git clone https://github.com/swathiblrs/riscv32ima-virtual-machine.git
cd riscv32ima-virtual-machine
```

If the project has already been downloaded, open a terminal in the directory
that contains `CMakeLists.txt`.

## Build

```sh
cmake -S . -B build
cmake --build build
```

## Test

```sh
ctest --test-dir build --output-on-failure
```

Expected result:

```text
100% tests passed, 0 tests failed out of 5
```

The test suite covers configuration and precedence, machine memory, registers,
CSRs, sign extension, the MMU, caches, atomic operations, and pipeline
synchronization.

## Run

Run with the default configuration:

```sh
./build/isa -i program.elf
```

Expected output:

```text
RV32IMA machine: 4 HART(s), 1048576 bytes RAM, input program.elf
```

Run with custom settings:

```sh
./build/isa -i program.elf -harts 2 -mem 512K -mmu off
```

Expected output:

```text
RV32IMA machine: 2 HART(s), 524288 bytes RAM, input program.elf
```

Part I records the required input path but does not load the ELF file. ELF
loading will be implemented in Part II, so `program.elf` can be a placeholder when
testing Part I.

## Build without CMake

If CMake is unavailable, compile directly from the repository root:

```sh
c++ -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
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

Run the directly compiled executable with:

```sh
./isa -i program.elf
```
