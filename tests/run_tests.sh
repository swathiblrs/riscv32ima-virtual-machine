#!/bin/sh
# Build the shared implementation once, then compile and run every test.
# Run from the project root; all generated artifacts stay inside build/tests.
set -eu
mkdir -p build/tests
compiler=${CXX:-c++}
for source in src/config/*.cpp src/elf/*.cpp src/machine/*.cpp src/pipeline/*.cpp src/runtime/*.cpp; do
    object="build/tests/$(basename "$source" .cpp).o"
    "$compiler" -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
        -Werror -pthread -Iinclude -c "$source" -o "$object"
done
for source in tests/*_tests.cpp; do
    binary="build/tests/$(basename "$source" .cpp)"
    "$compiler" -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
        -UNDEBUG -Werror -pthread -Iinclude "$source" build/tests/*.o -o "$binary"
    "$binary"
    echo "PASS $(basename "$source" .cpp)"
done
"$compiler" -std=c++23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
    -Werror -pthread -Iinclude src/main.cpp build/tests/*.o -o build/isa
