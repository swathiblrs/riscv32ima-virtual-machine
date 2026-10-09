# Checkpoint 3 Build and Run Instructions

Student: Swathi Bangalore Satish  
NetID: sbangal1

## Requirements

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library and has no external dependencies.

## Build with CMake

Extract the project ZIP, open a terminal in the extracted
`Computer Organisation Project` directory, and run:

```sh
cmake -S . -B build
cmake --build build
```

The executable is created at `build/isa`.

## Run

Run the machine with a valid 32-bit, little-endian RISC-V ELF executable:

```sh
./build/isa -i program.elf
```

Replace `program.elf` with the path to the ELF file being tested. A successful
load prints the configured HART count, RAM size, number of loaded segments, and
ELF entry point.

## Test

Build and run all included tests with:

```sh
ctest --test-dir build --output-on-failure
```

The expected result is six passing test executables and no failed tests.

## Build without CMake

From the extracted project directory, a C++23 compiler can build the program
directly:

```sh
c++ -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
  -Werror -pthread -Iinclude \
  src/config/config.cpp \
  src/elf/elf_loader.cpp \
  src/machine/branch_predictor.cpp \
  src/machine/cache.cpp \
  src/machine/machine.cpp \
  src/machine/mmu.cpp \
  src/pipeline/fetch.cpp \
  src/pipeline/pipeline.cpp \
  src/main.cpp \
  -o isa
```

Then run:

```sh
./isa -i program.elf
```
