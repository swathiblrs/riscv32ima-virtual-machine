# RV32IMA Virtual Machine

## Requirements

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library.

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

`RUBRIC.1.md` uses Markdown tables. In Visual Studio Code, open the file and
press **Command+Shift+V** on macOS (**Ctrl+Shift+V** on Windows or Linux) to see
the rendered tables. To open the source and preview side by side, press
**Command+K**, then **V** on macOS (**Ctrl+K**, then **V** on Windows or Linux).

## Project structure

```text
Computer Organisation Project/
├── BUILD.md
├── CMakeLists.txt
├── README.md
├── RUBRIC.1.md
├── docs/                         reserved for project documentation
├── include/
│   ├── config/
│   │   └── config.hpp
│   ├── elf/                      reserved for Part II
│   ├── machine/
│   │   ├── branch_predictor.hpp
│   │   ├── cache.hpp
│   │   ├── machine.hpp
│   │   └── mmu.hpp
│   └── pipeline/
│       └── pipeline.hpp
├── src/
│   ├── config/
│   │   └── config.cpp
│   ├── elf/                      reserved for Part II
│   ├── machine/
│   │   ├── branch_predictor.cpp
│   │   ├── cache.cpp
│   │   ├── machine.cpp
│   │   └── mmu.cpp
│   ├── pipeline/
│   │   └── pipeline.cpp
│   └── main.cpp
└── tests/
    ├── cache_tests.cpp
    ├── config_tests.cpp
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
