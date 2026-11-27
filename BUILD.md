# Build Instructions

From the project root (the directory containing `CMakeLists.txt`), compile the
default program with CMake:

```sh
cmake -S . -B build
cmake --build build
```

The executable is created at `build/isa`. Run it with:

```sh
./build/isa -i program.elf
```

`program.elf` must be a 32-bit, little-endian RISC-V executable ELF file.

To compile without CMake, use a C++23 compiler from the project root:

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
  src/pipeline/decode.cpp \
  src/pipeline/execute.cpp \
  src/pipeline/memory.cpp \
  src/pipeline/writeback.cpp \
  src/runtime/runtime.cpp \
  src/pipeline/pipeline.cpp \
  src/main.cpp \
  -o isa
```

This project requires a C++23 compiler and POSIX thread support.
