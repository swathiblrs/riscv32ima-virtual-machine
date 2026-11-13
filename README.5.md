# Build Instructions

Student: Swathi Bangalore Satish  
NetID: sbangal1

**Requirements**

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses only the C++ standard library and has no external dependencies.

**Build with CMake**

1. Extract `checkpoint5.zip` and open a terminal in the extracted directory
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

This builds `build/isa` and runs all eight test suites. Test executables are
created in `build/tests/`. Use `CXX=g++ sh tests/run_tests.sh` to select another
C++23 compiler. Assertions remain active in optimized test builds.

# Run Instructions

1. Run all tests with the CMake build:

   ```sh
   ctest --test-dir build --output-on-failure
   ```

   Expected result:

   ```text
   100% tests passed, 0 tests failed out of 8
   ```

2. Run the checkpoint 5 execute tests directly:

   ```sh
   ./build/execute_tests
   ```

   For the shell build, use `./build/tests/execute_tests`. A successful direct
   test returns exit code 0 without output; a failed assertion returns nonzero.

3. Verify an optimized build:

   ```sh
   cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
   cmake --build build-release
   ctest --test-dir build-release --output-on-failure
   ```

4. Load a valid 32-bit, little-endian RISC-V executable with the existing CLI:

   ```sh
   ./build/isa -i program.elf
   ./build/isa -i program.elf -harts 2 -mem 512K -mmu off
   ```

   Replace `program.elf` with the input ELF path. A successful load prints the
   HART count, RAM size, loaded segment count, and ELF entry point.

**Checkpoint 5 Scope**

The execute tests exercise the production fetch/decode/execute stages in five
clocked threads. Test doubles provide completed load results and writeback so
forwarding, stalling and branch recovery can be checked before Parts VI/VII.
The production memory and writeback stages are later checkpoints. The CLI still
loads ELF files; it does not yet run an ELF through the complete machine.

The Part V rubric requires SLT/SLTU results. These and their immediate forms
use SUB plus NZCV flags; the ALU enum still contains exactly thirteen operations.
MUL, MULH, MULHSU, and MULHU share Mul and use decoded funct3 to select the result. Earlier checkpoint documents describe
their historical submissions; current behavior is documented in `RUBRIC.5.md`.

The default and Release CMake builds, shell tests, and CLI load checks passed
on Debian 13.7 (aarch64) with GCC 14.2.0 and CMake 3.31.6. Verification details and
stage-wiring instructions are in `docs/CHECKPOINT5_NOTES.md`.

**Submission Contents**

Submit exactly three files: `checkpoint5.zip`, `README.5.md`, and `RUBRIC.5.md`.
The ZIP contains the complete project source, tests, and documentation. Generated
binaries, build directories, and Git history are excluded.
