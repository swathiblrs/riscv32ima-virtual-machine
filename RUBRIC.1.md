# Project #1 rubric self-assessment

Student: Swathi Bangalore Satish

NetID: sbangal1

Date: September 14, 2026

## Official scoring table

| Criterion | Exceeds | Mastery | Near | Below | No Evidence |
| --- | ---: | ---: | ---: | ---: | ---: |
| A - Build and Structure | 0.50 | 0.37 | 0.25 | 0.12 | 0.00 |
| B - Configuration & Precedence | 1.00 | 0.73 | 0.50 | 0.24 | 0.00 |
| C - Machine Memory | 0.50 | 0.37 | 0.25 | 0.12 | 0.00 |
| D - Register File & x0 | 1.50 | 1.12 | 0.75 | 0.37 | 0.00 |
| E - PC, SP, and CSRs | 1.00 | 0.75 | 0.50 | 0.25 | 0.00 |
| F - Sign Extension | 0.50 | 0.37 | 0.25 | 0.12 | 0.00 |

## Claimed scores and evidence

| Criterion | Claimed rating | Points | Justification and exact code location |
| --- | --- | ---: | --- |
| A - Build and Structure | Exceeds | 0.50 | C++23 and strict warnings are configured in `CMakeLists.txt:1-19`; separate library, executable, and five test targets are defined in `CMakeLists.txt:21-64`. Declarations and definitions are separated under `include/` and `src/`, and only the C++ standard library is used. |
| B - Configuration & Precedence | Exceeds | 1.00 | All typed defaults are in `include/config/config.hpp:17-54`. Switch validation is in `src/config/config.cpp:84-138`, CLI collection is at `src/config/config.cpp:140-159`, file comments/whitespace/forbidden keys are handled at `src/config/config.cpp:160-195`, and defaults < file < CLI precedence is applied at `src/config/config.cpp:198-211`. Tests are in `tests/config_tests.cpp:31-88`. |
| C - Machine Memory | Exceeds | 0.50 | Uninitialized byte allocation occurs at `src/machine/machine.cpp:101`; checked physical-address indexing is implemented at `src/machine/machine.cpp:115-133`. Bounds and byte-index behavior are tested in `tests/machine_tests.cpp:49-59`. |
| D - Register File & x0 | Exceeds | 1.50 | The 32-register per-HART file is declared and zero-initialized at `include/machine/machine.hpp:83`. Checked reads and writes plus hardwired `x0` behavior are at `src/machine/machine.cpp:24-37`. The stack pointer starts at zero and is not assigned a memory address by the VM, following the TA clarification. Tests are at `tests/machine_tests.cpp:12-27`. |
| E - PC, SP, and CSRs | Exceeds | 1.00 | Required CSR numbers are explicit at `include/machine/machine.hpp:19-28`; PC access is at `src/machine/machine.cpp:47-49`; live UNIX time and 64-bit counter halves are at `src/machine/machine.cpp:51-68`; SATP/read-only behavior is at `src/machine/machine.cpp:73-84`; per-HART state is declared at `include/machine/machine.hpp:85-93`. Tests are at `tests/machine_tests.cpp:19-47`. |
| F - Sign Extension | Exceeds | 0.50 | The branch-free, loop-free 32-bit implementation is at `include/machine/machine.hpp:40-45`. Positive, negative, and bit-31 cases are tested at `tests/machine_tests.cpp:43-45`. |
| **Total** |  | **5.00 / 5.00** | All six Project #1 criteria have direct implementation and automated-test evidence. |

## Verification

The five registered test programs compile under C++23 with `-Wall`, `-Wextra`,
`-Wpedantic`, `-Wconversion`, `-Wshadow`, and `-Werror`. They pass locally.
The configuration and machine suites directly cover the six Project #1 rubric
criteria; the MMU, cache, and pipeline suites protect forward-compatible work.

The same point selections must also be entered manually in the Canvas rubric
self-assessment when the project is submitted.
