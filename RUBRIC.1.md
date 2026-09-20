# Part I Grading Rubric: Machine

COSC530 — ISA Project

Student: Swathi Bangalore Satish<br>
NetID: sbangal1<br>
Date: September 20, 2026

## Category A — Build and Structure (0.5 pts)

Does the Part I code compile and is the machine core factored into its own
source file(s) as required?

| Step | Criterion | Deduction |
| --- | --- | ---: |
| A1 | Compiles cleanly, machine core in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, unused results on config parsing). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR machine core is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 (and verify remaining categories by code reading only) |

**Claim: A1, 0.5/0.5.** C++23 and strict warnings are configured in
`CMakeLists.txt:1-19`. The machine core is separated into
`include/machine/machine.hpp` and `src/machine/machine.cpp`; the executable,
machine library, and test targets are defined in `CMakeLists.txt:21-64`. The
project uses only the C++ standard library.

## Category B — Configuration Parsing and Precedence (1.0 pts)

Command-line switches, config-file parsing, and the precedence
**CLI > file > default**.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| B1 | All switches parse; config file parses (`#` comments, whitespace-separated key/value, last-duplicate-wins); precedence is correct; `-mem` accepts no-suffix/`K`/`M`/`G`. | -0.0 |
| B2 | Minor gap: one or two switches or the `-mem` suffixes mishandled, but precedence is correct. | -0.25 |
| B3 | Precedence is wrong in one direction (e.g., file overrides CLI, or defaults override the file). | -0.50 |
| B4 | Config file not supported, OR precedence largely non-functional; only some CLI switches work. | -0.75 |
| B5 | Configuration essentially unimplemented (defaults only, switches ignored). | -1.0 |

**Claim: B1, 1.0/1.0.** Typed defaults are in
`include/config/config.hpp:16-54`. Switch parsing and validation are in
`src/config/config.cpp:84-132`; command-line collection is at
`src/config/config.cpp:135-155`; comments, whitespace, duplicate ordering, and
forbidden file keys are handled at `src/config/config.cpp:159-189`; and
defaults < file < CLI precedence is applied at `src/config/config.cpp:191-204`.
Tests are in `tests/config_tests.cpp:30-81`.

## Category C — Machine Memory (0.5 pts)

RAM allocation sized by `mem`, addressable by byte index, left uninitialized.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| C1 | Allocates exactly `mem` bytes; address N indexes byte N; not pre-populated. | -0.0 |
| C2 | Allocated but size is off (rounding, unit error) or wrongly zero-initialized against spec. | -0.25 |
| C3 | Allocation present but not byte-addressable as specified (e.g., word-indexed). | -0.4 |
| C4 | No usable memory allocation. | -0.5 |

**Claim: C1, 0.5/0.5.** Exact uninitialized byte allocation is at
`src/machine/machine.cpp:87-92`. Checked byte-addressed views are implemented at
`src/machine/machine.cpp:103-124`. Byte indexing and bounds are tested at
`tests/machine_tests.cpp:42-51`.

## Category D — Register File and x0 Semantics (1.5 pts)

The 32x32-bit register file behind a read/write API, with x0 hardwired.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| D1 | 32 registers behind a read/write API; reads of x0 return 0; writes to x0 are discarded; enforced inside the API. | -0.0 |
| D2 | x0 semantics correct, but enforced ad hoc at call sites rather than inside the API (fragile for later parts). | -0.5 |
| D3 | Reads of x0 return 0 but writes to x0 are not discarded (or vice versa). | -0.75 |
| D4 | No read/write API (registers accessed as a raw array), OR x0 not special-cased at all. | -1.0 |
| D5 | Register file missing or wrong width/count. | -1.5 |

**Claim: D1, 1.5/1.5.** The private 32-entry register file is declared at
`include/machine/machine.hpp:82-84`. Its checked read/write API and hardwired x0
behavior are implemented at `src/machine/machine.cpp:25-39`. Tests are at
`tests/machine_tests.cpp:12-15`. The TA clarified that x2 may initially be zero
provided the VM does not assign it a memory address; that behavior is tested at
`tests/machine_tests.cpp:28-30`.

## Category E — PC and CSRs (1.0 pts)

Program counter and the CSRs.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| E1 | PC present and non-addressable; all CSRs present with correct numbers and read/write behavior (`mhartid` read-only, `satp` hardwired to 0 when `-mmu off`). | -0.0 |
| E2 | One or two CSRs missing/wrong number, OR `satp`/`mhartid` special behavior not honored. | -0.5 |
| E3 | PC missing OR CSRs largely absent. | -0.75 |
| E4 | PC and CSRs essentially unimplemented. | -1.0 |

**Claim: E1, 1.0/1.0.** All eight required CSR numbers are declared at
`include/machine/machine.hpp:17-27`. The PC is private at
`include/machine/machine.hpp:82-93` and can be accessed only through the HART
methods implemented at `src/machine/machine.cpp:41-43`. CSR reads are at
`src/machine/machine.cpp:45-65`; `satp` hardwiring and rejection of writes to
read-only CSRs, including `mhartid`, are at `src/machine/machine.cpp:67-74`.
CSR number, counter-half, and `mhartid` immutability tests are at
`tests/machine_tests.cpp:16-26` and `tests/machine_tests.cpp:34-36`.

## Category F — Sign Extension (0.5 pts)

A function taking a value and a sign-bit index, extending to 32 bits, with
**no loops and no conditionals**.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| F1 | Correct for all sign-bit positions; contains no loops and no if/else/ternary/switch. | -0.0 |
| F2 | Correct output, but uses a conditional or ternary (violates the branchless restriction). | -0.15 |
| F3 | Correct output, but uses a loop (violates the restriction), OR fails on a subset of sign-bit positions. | -0.35 |
| F4 | Function present but incorrect for the common cases, OR relies on the host to sign-extend. | -0.5 |

**Claim: F1, 0.5/0.5.** The branch-free, loop-free 32-bit implementation is at
`include/machine/machine.hpp:39-44`. Positive, negative, and bit-31 cases are
tested at `tests/machine_tests.cpp:38-40`.

## Score Summary

| Category | Max | Earned |
| --- | ---: | ---: |
| A — Build and Structure | 0.5 | 0.5 |
| B — Configuration & Precedence | 1.0 | 1.0 |
| C — Machine Memory | 0.5 | 0.5 |
| D — Register File & x0 | 1.5 | 1.5 |
| E — PC and CSRs | 1.0 | 1.0 |
| F — Sign Extension | 0.5 | 0.5 |
| **Total** | **5.0** | **5.0** |

## Verification

The five registered test programs compile under C++23 with `-Wall`, `-Wextra`,
`-Wpedantic`, `-Wconversion`, `-Wshadow`, and `-Werror`. They pass locally. The
configuration and machine suites directly cover the six Part I categories; the
MMU, cache, and pipeline suites protect forward-compatible work.

The same point selections must also be entered manually in the Canvas rubric
self-assessment when the project is submitted.
