# Build and synchronization notes

Build and test with CMake:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The pipeline uses one thread for each of its five stages. All stage threads
meet at a barrier after the rising (compute) phase and again after the falling
(latch) phase. A stage reads only current latches during compute and writes
only next values; visible state changes only during latch.

Shared structures use this fixed outer-to-inner lock order to prevent deadlock:

```text
L1 -> L2 -> L3 -> physical RAM
```

Locks for multiple address-indexed objects are acquired in ascending index
order. Standard I/O uses a separate I/O mutex and no memory lock may be held
while acquiring it.
