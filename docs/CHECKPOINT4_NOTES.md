# Checkpoint 4 Implementation Notes

Run `sh tests/run_tests.sh` to compile all seven tests and the CLI with
`-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`. All seven tests
pass with Apple Clang 17 and with GCC 14.2.0 on Debian GNU/Linux 13 (aarch64).
Linux CMake/CTest verification passes in default and Release builds; the shell
build and CLI ELF-load check also pass. Commands and results are recorded in
`docs/CHECKPOINT4_LINUX_VERIFICATION.md`.

Atomic instruction decoding is implemented and tested at
`src/pipeline/decode.cpp:76–87` and `tests/decode_tests.cpp:113–124`, although
it has no separate scoring category in the supplied rubric. CSR decoding,
exact ECALL recognition, and SFENCE.VMA decoding are at
`src/pipeline/decode.cpp:88–110`.

This is checkpoint 4: the CLI still loads ELF files; decoder behavior runs
through the stage API and tests. Later execute, memory-stage, writeback,
and full overlapping pipeline integration remain future work. A speculative
pipeline will need squash/precise-fault handling before applying a decode's
parking request. The numerical self-assessment in RUBRIC.4.md addresses Part IV only.

## Checkpoint 3 Corrections Included in Checkpoint 4

The predictor now indexes a single row using `(PC >> 2) % rows`, compares its
stored PC tag, and replaces a colliding entry with the new PC and configured
default history (`src/machine/branch_predictor.cpp:13–34`). The exact index
formula is an implementation choice consistent with using all rows for aligned
instructions; the TA discussion did not prescribe a specific formula.
Outcome updates retain the required two-bit shift operation, including when
resolution arrives after an entry was evicted
(`src/machine/branch_predictor.cpp:36–45`).

Fetch now recognizes BRANCH, JAL, and JALR before calling the predictor
(`src/pipeline/fetch.cpp:56–62`). It retains the TA-approved sequential PC+4
placeholder for this checkpoint. Target redirection remains later-stage work.
Regression tests cover collisions with unused rows, default-history reset,
update after eviction, non-power-of-two row counts, every two-bit transition,
disabled prediction, and all three control-transfer opcodes
(`tests/pipeline_tests.cpp:116–169`). These fixes are included in the updated
checkpoint 4 ZIP; the earlier checkpoint 3 documents are historical.

## Instruction-Scope Clarification

The supplied October 14 overall-questions discussion explicitly requires SLT,
SLTU, SLTI, SLTIU, MULH, MULHSU, and MULHU to park the HART with the reason
illegal instruction. These seven are therefore excluded from the project's
supported subset even though they exist in the standard ISA. The rubric tables
in RUBRIC.4.md are preserved as supplied; references to supported instructions in the
defense use this clarified scope. SUB remains available for ordinary subtraction
and branch comparisons. `tests/decode_tests.cpp:165–182` verifies that each
excluded instruction parks at the falling edge, emits a bubble, leaves its
destination untouched, and permits a subsequent restart and legal decode.


## EBREAK Clarification

The later explicit TA guidance treats EBREAK as a NOP. Exact encoding
`0x00100073` is accepted as an inert ALU instruction at
`src/pipeline/decode.cpp:90`: no source reads, destination write, memory operation,
CSR access, syscall, or parking request. Its original instruction word and PC
remain available. ECALL remains distinct. Nearby malformed SYSTEM encodings
still park as illegal instructions. The regression at
`tests/decode_tests.cpp:183–202` checks inert control fields, malformed encodings,
and fetch/decode continuation into the next instruction with sequential PC and
instruction-counter advancement.

## Integrity Review

The October 25 review compared this checkpoint's structure and verification
with checkpoints 1 and 2. The machine, configuration, and ELF-loader core files
remain unchanged from the repository baseline, and their regression tests pass.
Independent literal instruction vectors at `tests/decode_tests.cpp:204–236`
check negative immediates, operands, formats, PC retention, and memory controls
without calling the decoder's sign-extension helper for expected results.
All register indices and pure-decode state preservation are checked at
`tests/decode_tests.cpp:238–259`.

All seven suites pass in the normal strict-warning build and in an isolated
`-O2 -DNDEBUG -fsanitize=address,undefined -fno-omit-frame-pointer` build, with
`-UNDEBUG` applied to tests so assertions remain active. The optimized test
binary was checked for a retained assertion expression. No sanitizer findings
were reported in the macOS/Clang sanitizer run. Separate Linux CMake verification
now also passes in default and Release configurations. These checks do not
guarantee the grader's results. See `docs/CHECKPOINT4_AUDIT.md` and
`docs/CHECKPOINT4_LINUX_VERIFICATION.md`.
