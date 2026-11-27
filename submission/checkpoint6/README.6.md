# Build Instructions

Student: Swathi Bangalore Satish  
NetID: sbangal1

**Requirements**

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library and has no external dependencies.

**Build with CMake**

1. Extract `checkpoint6.zip` and open a terminal in the extracted directory
   containing `CMakeLists.txt`.
2. Build the program and tests:

   ```sh
   cmake -S . -B build -DBUILD_TESTING=ON
   cmake --build build
   ```

The executable is created at `build/isa`.

**Build without CMake**

1. From the extracted project root, run:

   ```sh
   sh tests/run_tests.sh
   ```

This builds `build/isa` and runs all nine test suites. Test executables are
created in `build/tests/`. Use `CXX=g++ sh tests/run_tests.sh` to select another
C++23 compiler. Assertions remain active in optimized test builds.

# Run Instructions

1. Load a valid 32-bit, little-endian RISC-V executable:

   ```sh
   ./build/isa -i program.elf
   ```

   Replace `program.elf` with the input ELF path. A successful load prints the
   HART count, RAM size, loaded segment count, and ELF entry point.

2. Run with custom settings:

   ```sh
   ./build/isa -i program.elf -harts 2 -mem 512K -mmu off
   ```

Checkpoint 6 adds the memory pipeline stage. The CLI loads the ELF. The
pipeline tests use a writeback probe to check register results.

**Test**

With the CMake build, run:

```sh
ctest --test-dir build --output-on-failure
```

Expected result:

```text
100% tests passed, 0 tests failed out of 9
```

Verified on Debian 13.7 (aarch64), GCC 14.2.0, and CMake 3.31.6.
All nine suites pass in default and Release CMake builds and with the shell
build. Both ELF examples pass on Debian, and the shell build passes on macOS.

Run the memory stage test directly with:

```sh
./build/memory_tests
```

For the shell build, use `./build/tests/memory_tests`. A successful direct test
returns exit code 0 without output. A failed assertion returns nonzero.

Tests cover loads, stores, atomics, page faults, and memory stalls. A load
that misses L1, L2, and L3 stalls for three cycles. Page walks and lock
contention have separate modeled costs. Write-back store misses allocate
a line, and write-through store misses bypass that cache level. The test
ELF sets up page tables and SATP. Code references are in `RUBRIC.6.md`.

**Submission Contents**

Submit exactly three files: `checkpoint6.zip`, `README.6.md`, and `RUBRIC.6.md`.
The ZIP includes source, tests, and documentation. Generated binaries, build
directories, and Git history are excluded.
