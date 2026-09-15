# RV32IMA Virtual Machine

## Open the project

Open Terminal and enter the project directory:

```sh
cd "/Users/swathibs/Desktop/projects/Computer Organisation Project"
```

Confirm that you are in the correct directory:

```sh
pwd
ls
```

The file list should include `CMakeLists.txt`, `include`, `src`, and `tests`.

## Compile

Compile the program with Apple Clang:

```sh
clang++ -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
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

Successful compilation returns to the terminal prompt without displaying an
error. Confirm that the executable exists:

```sh
ls -l isa
```

## Run

Run the program with its default machine configuration:

```sh
./isa -i program.elf
```

Expected output:

```text
RV32IMA machine: 4 HART(s), 1048576 bytes RAM, input program.elf
```

Run with two HARTs, 512 KiB of RAM, and the MMU disabled:

```sh
./isa -i program.elf -harts 2 -mem 512K -mmu off
```

Expected output:

```text
RV32IMA machine: 2 HART(s), 524288 bytes RAM, input program.elf
```

The lines under "Expected output" are examples printed by the program. Do not
copy those lines back into Terminal as commands.

## Run all tests

Compile and run the five test programs:

```sh
mkdir -p test-build

for test in config machine pipeline mmu cache; do
  clang++ -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
    -Werror -pthread -Iinclude \
    src/config/config.cpp \
    src/machine/branch_predictor.cpp \
    src/machine/cache.cpp \
    src/machine/machine.cpp \
    src/machine/mmu.cpp \
    src/pipeline/pipeline.cpp \
    tests/${test}_tests.cpp \
    -o test-build/${test}_tests || exit 1

  ./test-build/${test}_tests || exit 1
  echo "${test}_tests: PASS"
done
```

Expected output:

```text
config_tests: PASS
machine_tests: PASS
pipeline_tests: PASS
mmu_tests: PASS
cache_tests: PASS
```

## Optional CMake workflow

If CMake is installed, the equivalent commands are:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
./build/isa -i program.elf
```
