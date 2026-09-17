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

For Part I, `program.elf` is recorded as the input path but does not need to
exist yet because ELF loading belongs to Part II.

To compile without CMake, use a C++23 compiler from the project root:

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

This project requires a C++23 compiler and POSIX thread support.
