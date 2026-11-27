# Build Instructions

Student: Swathi Bangalore Satish  
NetID: sbangal1

**Requirements**

- CMake 3.20 or newer
- A C++23 compiler
- POSIX thread support

The project uses the C++ standard library and POSIX platform interfaces.
It has no third-party runtime dependencies.

**Build with CMake**

1. Extract `riscv32ima-virtual-machine-final.zip` and open a terminal in the extracted directory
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

This builds `build/isa` and runs all ten test suites. Test executables are
created in `build/tests/`. Use `CXX=g++ sh tests/run_tests.sh` to select another
C++23 compiler. Assertions remain active in optimized test builds.

# Run Instructions

1. Load a valid 32-bit, little-endian RISC-V executable:

   ```sh
   ./build/isa -i program.elf
   ```

   Replace `program.elf` with the input ELF path. The program runs through
   the pipeline and prints the characters produced by its putchar calls.

2. Run with custom settings:

   ```sh
   ./build/isa -i program.elf -harts 2 -mem 512K -mmu off
   ```

The CLI executes the ELF through the pipeline. Guest putchar output goes
to standard output. Use `-o output.txt` to redirect it to a file. The
guest exit call sets the host process exit status. All-stopped termination
returns 0, and termination with faulted harts returns 1. Set `-hz 1M` for a
higher clock frequency when testing.

The ELF startup code sets up the stack and any page tables. All configured
harts begin at the ELF entry point and can park themselves with stop_hart.

**Test**

With the CMake build, run:

```sh
ctest --test-dir build --output-on-failure
```

Expected result:

```text
100% tests passed, 0 tests failed out of 10
```

Verified on Debian 13.7 (aarch64), GCC 14.2.0, and CMake 3.31.6.
All ten suites pass in default and Release builds and with the shell build.

Run the writeback test directly with:

```sh
./build/writeback_tests
```

For the shell build, use `./build/tests/writeback_tests`. A successful direct test
returns exit code 0 without output; a failed assertion returns nonzero.

Tests cover register commits, system-call returns, all hart-status codes,
restart at a translated entry PC, older-instruction preservation on faults,
and ordered input/output from multiple harts.

To run the CLI integration checks with Python 3:

```sh
python3 tests/cli_tests.py build/isa
```

These checks generate temporary RV32 ELF files and verify output, exit
status, output-file redirection, multi-hart boot, input, EOF, and an open input pipe with no character available.

Run the official course ELF programs with Python 3:

```sh
python3 tests/course_elf_tests.py build/isa tests/course_elf
```

Expected result:

```text
40/40 official ELF configurations passed
```

This includes the 38 configurations listed by the TA and the supplied
pipeline_multihart test with two and three harts. Its code waits for hart 1,
so it requires at least two harts. The helper checks exact output bytes,
including newlines, and the process exit code.

For a single official test:

```sh
./build/isa -i tests/course_elf/smoke.elf -harts 1 -hz 1M
echo $?
```

Expected output is A, followed by an exit status of 7. The smoke program
prints no newline.

To check a Release build:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-release
ctest --test-dir build-release --output-on-failure
python3 tests/course_elf_tests.py build-release/isa tests/course_elf
```

The official ELF checks passed on macOS and Debian 13.7 (aarch64). They
passed on Debian in default and Release CMake builds and with the shell
build.

**Submission Contents**

Submit `riscv32ima-virtual-machine-final.zip`. It contains the full project
source, CMake build files, tests, course ELF inputs, and build/run instructions
in this README. Earlier checkpoint documents describe their own submissions.
