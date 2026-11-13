# Build Instructions

Student: Swathi Bangalore Satish  
NetID: sbangal1

**Requirements**

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library and has no external dependencies.

**Build with CMake**

1. Extract `checkpoint4.zip` and open a terminal in the extracted directory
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

This builds `build/isa` and runs all seven test suites. Test executables are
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

Checkpoint 4 adds the decoder as a pipeline stage tested through its API. The
CLI loads the ELF; full instruction execution and writeback are later parts.

**Test**

With the CMake build, run:

```sh
ctest --test-dir build --output-on-failure
```

Expected result:

```text
100% tests passed, 0 tests failed out of 7
```

Verified on Debian GNU/Linux 13 (aarch64), GCC 14.2.0, and CMake 3.31.6.
All seven suites pass in default and Release builds and with the shell build.

Run the decoder test directly with:

```sh
./build/decode_tests
```

For the shell build, use `./build/tests/decode_tests`. A successful direct test
returns exit code 0 without output; a failed assertion returns nonzero.

Tests cover instruction formats, immediates, register operands, ALU selection,
phase timing, extension controls, system/atomic decoding, illegal parking,
EBREAK as a NOP, and the checkpoint 3 predictor corrections. The course-specific
instruction subset and code references are in `RUBRIC.4.md` and
`docs/CHECKPOINT4_NOTES.md`. Verification results are recorded in
`docs/CHECKPOINT4_AUDIT.md`.

**Submission Contents**

Submit exactly three files: `checkpoint4.zip`, `README.4.md`, and `RUBRIC.4.md`.
The ZIP includes source, tests, and documentation. Generated binaries, build
directories, and Git history are excluded.
