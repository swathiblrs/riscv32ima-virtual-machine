# Part III Grading Rubric: Fetching

COSC530 — ISA Project

Student: Swathi Bangalore Satish<br>
NetID: sbangal1<br>
Date: October 6, 2026

## Category A — Build and Structure (0.5 pts)

Does the Part III code compile and is the fetch stage factored into its own
source file(s) as required?

| Step | Criterion | Deduction |
| --- | --- | ---: |
| A1 | Compiles cleanly, fetch stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness, unaligned reads on the instruction word). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR fetch is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 (and verify remaining categories by code reading only) |

**Claim: A1, 0.5/0.5.** The fetch-stage interface is isolated in
`include/pipeline/fetch.hpp:1-31` and its implementation is isolated in
`src/pipeline/fetch.cpp:1-72`. The standard-library-only CMake target includes
the stage at `CMakeLists.txt:26-35`, and the project compiles with all configured
warnings plus `-Werror`.

## Category B — Instruction Fetch and Little-Endian Assembly (3.0 pts)

Reads four bytes starting at the program counter, assembles them into a 32-bit
instruction word as little-endian, and advances the PC.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| B1 | Reads exactly 4 bytes at the PC; assembles them little-endian into the 32-bit `inst`; advances PC by 4 (except where redirected by a branch/jump); starts from `e_entry`. | -0.0 |
| B2 | Fetch works, but a minor issue: PC advance handled awkwardly (e.g., advanced in the wrong phase) or fetch does not cleanly start from `e_entry`. | -0.5 |
| B3 | Byte assembly is host-endian rather than explicitly little-endian (works only on little-endian hosts), OR the 4-byte read is not bounds-checked against RAM. | -0.75 |
| B4 | Instruction word assembled at wrong byte order/offsets so the fetched value is systematically wrong, OR PC not advanced. | -1.0 |
| B5 | Instruction not fetched from memory at the PC. | -1.5 |

**Claim: B1, 3.0/3.0.** The loader initializes every HART PC from `e_entry` at
`src/elf/elf_loader.cpp:223-227`. Fetch reads exactly four bytes at that PC
through the MMU/cache/RAM seam at `src/pipeline/fetch.cpp:47-50`; explicit shifts
assemble little-endian bytes without host-endian assumptions at
`src/pipeline/fetch.cpp:17-26`. A successful fetch advances PC by four and
increments the instruction counter at `src/pipeline/fetch.cpp:58-59`.
`MemorySystem::read` translates and bounds-checks the request at
`src/machine/cache.cpp:127-148`. Physical and virtual fetch faults are tested at
`tests/pipeline_tests.cpp:93-114`.

## Category C — Pipeline Instruction Structure (2.5 pts)

Defines the per-instruction structure handed stage-to-stage, with the correct
field layout for later parts; only `inst` is populated at this stage.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| C1 | Structure defined with all specified fields (`inst`, `left`, `right`, `result`, `disp`/`strval`, `rd`, `memop`, `aluop`) at correct sizes; `inst` populated by fetch; structure is what gets handed between stages. | -0.0 |
| C2 | Structure present and used, but one or two fields missing/mis-sized, OR fetch populates fields it should not yet touch. | -0.5 |
| C3 | Structure exists but is not the vehicle passed between stages (e.g., fetch writes loose variables instead), so later parts cannot build on it. | -1.0 |
| C4 | No usable pipeline instruction structure. | -2.0 |

**Claim: C1, 2.5/2.5.** All five 32-bit and three 8-bit fields are defined at
`include/pipeline/pipeline.hpp:11-20`. The double-buffered stage-to-stage latch is
at `include/pipeline/pipeline.hpp:22-34`. Fetch value-initializes the structure,
sets only `inst`, writes the next buffer, and latches it on the falling edge at
`src/pipeline/fetch.cpp:39-70`. Field values and phase visibility are verified at
`tests/pipeline_tests.cpp:64-78`.

## Category D — Branch Predictor Table (3.5 pts)

A branch target buffer keyed on the branch instruction's PC, storing 2-bit
state per entry, with the configured default for a PC not present in the table.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| D1 | Table keyed on branch PC with `-bp` rows; 2-bit state per entry; a PC not in the table predicts the `-bdp` default; `-bp 0` disables prediction. | -0.0 |
| D2 | Predictor works, but a minor issue: `-bdp` default not honored (hardcoded to strongly-not-taken), OR `-bp 0` not handled as "disabled." | -0.5 |
| D3 | Table present but keyed/indexed incorrectly (e.g., wrong PC bits, collisions not handled as spec requires), OR only 1 bit of state kept. | -1.5 |
| D4 | Predictor table located or updated incorrectly so predictions are not meaningfully tied to the branch PC. | -2.5 |
| D5 | No branch predictor table. | -3.5 |

**Claim: D1, 3.5/3.5.** Each HART owns its predictor at
`include/machine/machine.hpp:79-92`. Fixed `-bp` row allocation, branch-PC keys,
2-bit history, compulsory-miss default insertion, and the zero-row bypass are at
`src/machine/branch_predictor.cpp:7-25`. Fetch recognizes the conditional-branch
opcode and records its exact PC at `src/pipeline/fetch.cpp:52-56`. Configuration
parses the assignment's case-sensitive `-bpD` switch at
`src/config/config.cpp:124-129`; the write-up uses `-bpD`, although the web rubric
labels this same setting `-bdp`. Predictor defaults, disabling, and fetch
integration are tested at `tests/pipeline_tests.cpp:38-45` and
`tests/pipeline_tests.cpp:80-84`.

## Category E — Shift-Register Implementation (0.5 pts)

The 2-bit state must be implemented as a shift register, not as a list of
`if`/`switch` statements.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| E1 | The 2-bit state is updated as a shift-left register (outcome shifted in); contains no `if`/`switch` ladder enumerating the four states. | -0.0 |
| E2 | Predictor produces correct state transitions, but is implemented with an `if`/`switch` state machine instead of a shift register (violates the restriction). | -0.5 |
| E3 | Neither a shift register nor a correct state machine (transitions wrong). | -0.5 |

**Claim: E1, 0.5/0.5.** The predictor shifts the prior two-bit value left,
shifts in the actual outcome, and masks to two bits in one expression at
`src/machine/branch_predictor.cpp:28-40`. There is no four-state conditional or
switch ladder. Consecutive outcome transitions are tested at
`tests/pipeline_tests.cpp:38-43`.

## Score Summary

| Category | Max | Earned |
| --- | ---: | ---: |
| A — Build and Structure | 0.5 | 0.5 |
| B — Instruction Fetch & Endianness | 3.0 | 3.0 |
| C — Pipeline Instruction Structure | 2.5 | 2.5 |
| D — Branch Predictor Table | 3.5 | 3.5 |
| E — Shift-Register Implementation | 0.5 | 0.5 |
| **Total** | **10.0** | **10.0** |

The five published category maxima and the Canvas assignment total 10.0 points.
The web rubric's score-summary row displays 5.0, which is an arithmetic typo.

## Verification

The complete project and all regression tests compile under C++23 with
`-Wall`, `-Wextra`, `-Wpedantic`, `-Wconversion`, `-Wshadow`, and `-Werror`.
All six test executables pass locally.
