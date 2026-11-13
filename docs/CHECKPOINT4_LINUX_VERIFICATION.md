# Checkpoint 4 Linux Verification

Date: October 25, 2026

## Environment

- Debian GNU/Linux 13 (trixie), aarch64, in a temporary Linux VM.
- GCC/G++ 14.2.0 (Debian 14.2.0-19).
- CMake and CTest 3.31.6.
- C++23, POSIX threads, and the project's strict warning flags with `-Werror`.

The VM had two CPUs, 2 GiB RAM, and an 8 GiB disk. No host folders were mounted.
Only the submission ZIP, verification script, and generated ELF fixture were
copied into the VM. The ZIP was extracted into a new directory before building.
The VM was stopped and deleted after verification.

## Default CMake Build

From the extracted project root:

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_CXX_FLAGS=-Werror
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

Result: the library, CLI and seven tests compile successfully. CTest reports:

```text
100% tests passed, 0 tests failed out of 7
```

## Release CMake Build

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_CXX_FLAGS=-Werror -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build-release -j2
ctest --test-dir build-release --output-on-failure
strings build-release/decode_tests | grep -Fq 'actual.immediate == v.immediate'
```

Result: all seven tests pass. The assertion expression is present in the Release
binary, confirming that tests retain assertions despite the Release NDEBUG flag.

## Shell Build and CLI Check

```sh
sh tests/run_tests.sh
./build/isa -i /tmp/checkpoint4-smoke.elf
```

Result: all seven suites pass with the documented shell alternative. The CLI
returns exit code 0 and reports four HARTs, 1,048,576 bytes RAM, one loaded segment,
and entry point 0x1000. The generated fixture is a valid ELF32 little-endian
RISC-V executable containing one PT_LOAD segment with a four-byte NOP at 0x1000
and an eight-byte memory size, exercising normal loading and zero-fill.

## Source and Packaging

The source used in the VM matches the current CMakeLists.txt, src/, include/,
and tests/ files byte for byte. Their combined SHA-256 is:

```text
9d2978de6c32a85c18ec4b67e947243e427b38813b24bcb748761188f2191217
```

The digest is calculated over sorted relative paths followed by a NUL byte,
file bytes, and another NUL byte. The final ZIP refresh updates documentation;
its source files are checked against this same verified source snapshot.

## Additional macOS Verification

Default and Release CMake/CTest builds also pass all seven suites on macOS
with Apple Clang 17 and CMake 4.4.4. All seven Release compile commands place
`-UNDEBUG` after `-DNDEBUG`; the decoder binary retains its assertion expression.
The earlier macOS AddressSanitizer/UndefinedBehaviorSanitizer checks also passed.

Linux aarch64 is verified; Linux x86_64 has not been tested. No full instruction
execution is claimed: this checkpoint's CLI loads ELF files, while decoder
behavior is checked through the stage API and tests.
