# Checkpoint 4 Integrity Review

Reviewed October 25, 2026 against the provided Part IV rubric, TA clarifications,
and the checkpoint 1/2 code and defense documents in this repository.

## Standard and Evidence

| Area | Evidence | Result |
| --- | --- | --- |
| Source structure | Decoder API and implementation live in separate header/source files, as the machine and ELF loader do. | Preserved |
| Architectural data widths | Instruction, PC, operands and immediates use uint32_t; register indices and operation controls use uint8_t; CSR address uses uint16_t. Container indices use size_t. | Preserved |
| Dependencies | Production and test code use the C++ standard library; sanitizers are compiler verification tools. | No added runtime library dependency for the normal build |
| Earlier foundations | Configuration, machine core and ELF loader files are unchanged from the repository baseline. Their original test suites still run. | Regression checks pass |
| Strict compilation | All implementation files, seven test executables, and CLI build with C++23, Wall/Wextra/Wpedantic/Wconversion/Wshadow/Werror. | Pass |
| Linux/CMake verification | The submitted ZIP builds on Debian 13 aarch64 with GCC 14.2.0 and CMake 3.31.6. Default/Release CTest, shell tests and CLI ELF-load check pass. | Pass |
| Assertion integrity | Tests explicitly undefine NDEBUG. CMake test targets have the same override, including Release builds. | Hardened during this review |
| Independent expected values | Seven literal machine-word vectors use literal expected values rather than the decoder's sign-extension helper. All 32 register indices are checked. | Pass |
| Architectural side effects | Pure decode leaves GPRs, PC, SATP and HART status unchanged. Stage tests check rising/falling visibility, illegal parking, restart and EBREAK continuation. | Pass |
| TA-specific behavior | Seven excluded instructions park; EBREAK is a NOP; ECALL and six CSR forms decode; signed/unsigned AMOs and SFENCE decode; predictor fixes are retained. | Covered by tests |
| Rubric defense | Official A–F tables, per-category self-assessment, file/line references, course-specific scope and remaining checkpoint boundaries are documented. | Reviewed |
| Packaging | ZIP CRC checks and byte comparisons against workspace files; separate README/rubric copies match; build products and Git history excluded. | Verified on final package refresh |

## Executed Checks

`sh tests/run_tests.sh` passed all seven suites: cache, configuration, decode,
ELF, machine, MMU, and pipeline. The script also builds the CLI.

An isolated temporary copy was built and tested with Apple Clang 17 using
`-O2 -DNDEBUG -fsanitize=address,undefined -fno-omit-frame-pointer` in addition
to the normal strict flags. Tests receive `-UNDEBUG` after the build flags.
All seven suites passed, with no AddressSanitizer or UndefinedBehaviorSanitizer
findings. The decoder test binary retained its assertion expression, confirming
the optimized run did not silently compile out its checks.

The production machine/configuration/ELF-loader files were compared with Git's
repository baseline. The official rubric table text and cited line ranges were
checked against the supplied rubric and current files.

## Limits of the Conclusion

This supports maintaining the same verification standard as the earlier
checkpoints. It does not establish that every possible instruction or race is
correct. Expected literal vectors are local tests, not instructor-provided
golden output or an independent assembler comparison. No ThreadSanitizer run
was performed.

CMake configuration and all seven CTest suites pass on macOS/Apple Clang 17
in default and Release configurations. A temporary Debian GNU/Linux 13
(aarch64) VM also built a fresh extraction of the submitted ZIP using GCC
14.2.0 and CMake 3.31.6 with warnings treated as errors. All seven suites pass
in default and Release CMake configurations and with the shell build. Release
test assertions were confirmed in the built binary. A generated valid ELF32
fixture loads successfully through the CLI. Linux x86_64 has not been tested.
Commands and results are recorded in `docs/CHECKPOINT4_LINUX_VERIFICATION.md`.

The CLI still loads ELF files. Execution, memory-stage operations, writeback
and fully overlapped speculative-pipeline integration are later checkpoints.
The rubric's 10/10 remains a self-assessment, subject to instructor grading.
