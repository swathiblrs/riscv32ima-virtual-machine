# RV32IMA Virtual Machine

## Requirements

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library.

Checkpoint 6 adds the memory stage, load/store and atomic transactions,
per-level cache write policies, directory coherence, and stalls for memory
latency. See `README.6.md` and `RUBRIC.6.md` for the submission instructions
and rubric defense. The CLI loads ELF files. The stage tests exercise memory
operations with a writeback probe.

## Submission contents

Submitted the complete project source as a ZIP file. Include the files and folders
shown below, but exclude generated files such as `build/`, `test-build/`,
`isa`, object files, and `.DS_Store`.

## Open the submitted project

Extract the submitted ZIP file. Open a terminal in the extracted project root,
which is the directory containing `CMakeLists.txt`.

Confirm that the expected files are present:

```sh
ls
```

## Viewing the rubric

The `RUBRIC.*.md` files use Markdown tables. In Visual Studio Code, open one and
press **Command+Shift+V** on macOS (**Ctrl+Shift+V** on Windows or Linux) to see
the rendered tables. To open the source and preview side by side, press
**Command+K**, then **V** on macOS (**Ctrl+K**, then **V** on Windows or Linux).

## Project structure

```text
Computer Organisation Project/
├── BUILD.md
├── CMakeLists.txt
├── README.md
├── README.3.md
├── RUBRIC.1.md
├── RUBRIC.2.md
├── RUBRIC.3.md
├── docs/                         reserved for project documentation
├── include/
│   ├── config/
│   │   └── config.hpp
│   ├── elf/
│   │   └── elf_loader.hpp
│   ├── machine/
│   │   ├── branch_predictor.hpp
│   │   ├── cache.hpp
│   │   ├── machine.hpp
│   │   └── mmu.hpp
│   └── pipeline/
│       ├── fetch.hpp
│       └── pipeline.hpp
├── src/
│   ├── config/
│   │   └── config.cpp
│   ├── elf/
│   │   └── elf_loader.cpp
│   ├── machine/
│   │   ├── branch_predictor.cpp
│   │   ├── cache.cpp
│   │   ├── machine.cpp
│   │   └── mmu.cpp
│   ├── pipeline/
│   │   ├── fetch.cpp
│   │   └── pipeline.cpp
│   └── main.cpp
└── tests/
    ├── cache_tests.cpp
    ├── config_tests.cpp
    ├── elf_tests.cpp
    ├── fixtures/                 reserved for test inputs
    ├── integration/              reserved for integration tests
    ├── machine_tests.cpp
    ├── mmu_tests.cpp
    ├── pipeline_tests.cpp
    └── unit/                     reserved unit-test organization
```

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
100% tests passed, 0 tests failed out of 9
```

The test suite covers configuration and precedence, ELF validation and loading,
machine memory, registers, CSRs, sign extension, the MMU, caches, atomic
operations, instruction fetch, branch prediction, and pipeline synchronization.
Decoder tests additionally cover all six instruction formats, operands, ALU
selection, system/atomic encodings, extension controls, and illegal instructions.

If CMake is unavailable, build and run the full suite with:

```sh
sh tests/run_tests.sh
```

## Run

Run with a 32-bit, little-endian RISC-V executable:

```sh
./build/isa -i program.elf
```

Expected output:

```text
RV32IMA machine: 4 HART(s), 1048576 bytes RAM, loaded N segment(s), entry 0xADDRESS, input program.elf
```

`N` is the number of `PT_LOAD` segments and `ADDRESS` is the ELF entry point.

Run with custom settings:

```sh
./build/isa -i program.elf -harts 2 -mem 512K -mmu off
```

Expected output:

```text
RV32IMA machine: 2 HART(s), 524288 bytes RAM, loaded N segment(s), entry 0xADDRESS, input program.elf
```

## Build without CMake

If CMake is unavailable, compile directly from the repository root:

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
  src/pipeline/pipeline.cpp \
  src/main.cpp \
  -o isa
```

Run the directly compiled executable with:

```sh
./isa -i program.elf
```
