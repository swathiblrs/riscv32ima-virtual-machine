# Part VII Grading Rubric: Writeback

COSC530 — ISA Project

Student: Swathi Bangalore Satish<br>
NetID: sbangal1<br>
Date: November 20, 2026

## Category A — Build and Structure (0.5 pts)

Does the Part VII code compile and is the writeback stage factored into its own source file(s) as required?

| Step | Criterion | Deduction |
| --- | --- | ---: |
| A1 | Compiles cleanly, writeback stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness on the committed value, unchecked syscall-number narrowing). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR writeback is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 (and verify remaining categories by code reading only) |

**Claim: A1, 0.5/0.5.** The writeback stage is separated into
`include/pipeline/writeback.hpp:1-35` and
`src/pipeline/writeback.cpp:1-40`. Runtime wiring is in
`src/runtime/runtime.cpp:37-59`. CMake includes these sources at
`CMakeLists.txt:26-40`. The implementation uses the C++ standard library,
with POSIX poll/read for the CLI's nonblocking input.

## Category B — Register Writeback and x0 Semantics (2.0 pts)

Commits result to the destination register rd, on the falling edge, with x0 hardwired and non-writing instruction types committing nothing.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| B1 | Writes result to rd in the register file on the falling edge (through the Part I read/write API); writes to x0 are discarded and reads of x0 return 0; B/S types (rd == 0) commit nothing; LOAD commits the memory-stage value that was folded into result in Part VI. | -0.0 |
| B2 | Correct, but a minor issue: writeback issued on the wrong phase (rising edge instead of falling) while the value is still correct on the test set, OR relies on rd == 0 alone without going through the x0-guarded API. | -0.5 |
| B3 | One error: x0 not discarded on write (a spurious write to x0 sticks), OR a non-writing type (B/S) writes a register because rd was not forced to 0. | -1.0 |
| B4 | Register commit not performed through the read/write API (raw array write), OR the committed value is taken from the wrong field so writing instructions store the wrong result. | -1.5 |
| B5 | No usable register writeback; results are not committed to the register file. | -2.0 |

**Claim: B1, 2.0/2.0.** `src/pipeline/writeback.cpp:8-13` captures the
current MEM/WB latch on rising and calls Hart::write_register with rd/result
on falling. Decode assigns rd=0 to instructions without a destination at
`src/pipeline/decode.cpp:122`. The Part I API handles x0 at
`src/machine/machine.cpp:28-39`. Phase visibility and x0 are tested at
`tests/writeback_tests.cpp:35-54`. A real load and dependent add commit their
results in `tests/writeback_tests.cpp:215-227`.

## Category C — Syscall Interface and Dispatch (ABI) (2.0 pts)

ECALL is dispatched in the writeback stage using the RISC-V calling convention: number in a7, arguments in a0 - a6.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| C1 | ECALL recognized in writeback; the syscall number is read from a7 (x17) and arguments from a0 - a6 (x10 - x16); the call is dispatched to the correct handler; unknown/unsupported numbers are handled gracefully (defined error, no crash); return values placed in a0 as specified. | -0.0 |
| C2 | Dispatch correct, but a minor issue: unknown syscall numbers not handled (silently ignored or fall through) while all supported numbers work, OR return value written somewhere other than a0 in a way the test set tolerates. | -0.5 |
| C3 | One error: number or arguments read from the wrong register(s) (e.g., number from a0), OR ECALL handled outside the writeback stage. | -1.0 |
| C4 | Dispatch keys on something other than the a7 number, OR two or more supported calls route to the wrong handler. | -1.5 |
| C5 | No usable syscall dispatch; ECALL does not reach a handler via the ABI. | -2.0 |

**Claim: C1, 2.0/2.0.** `src/pipeline/writeback.cpp:15-36` recognizes
ECALL, reads the number from a7 and the required arguments from a0-a3,
dispatches all six documented calls, and selects a0 for returned values.
Unsupported calls return 0xdeadbeef. The rising rendezvous invokes this
writeback method in hart-id order at `src/runtime/runtime.cpp:129-168`.
System instructions hold younger instructions until writeback and resume
at their own PC+4. The call and return tests are at
`tests/writeback_tests.cpp:56-71`. CSR and SFENCE execution are tested
at `tests/writeback_tests.cpp:73-103`.

## Category D — Core Syscalls (exit/putchar/getchar) (2.0 pts)

Implements the four base system calls with correct behavior and I/O serialized on the shared lock.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| D1 | exit (0) halts using a0 as the exit code; putchar writes the a0 character to output; getchar reads one character from input into a0; putchar/getchar serialize on the shared I/O lock so characters do not interleave. | -0.0 |
| D2 | All four behave correctly, but a minor issue: I/O not serialized on the shared lock (correct single-HART output, races only under concurrency), OR debug emits noise on the graded path. | -0.5 |
| D3 | One core call wrong: putchar/getchar moves the wrong width/register, OR exit ignores the a0 exit code. | -1.0 |
| D4 | exit does not actually terminate the machine, OR two or more core calls are wrong/absent. | -1.5 |
| D5 | Core syscalls not meaningfully implemented. | -2.0 |

**Claim: D1, 2.0/2.0.** Writeback dispatch at
`src/pipeline/writeback.cpp:20-23` uses a0 for the exit code, the low byte
for output, and a0 for input. Shared I/O locking and the exit state are
implemented at `src/runtime/runtime.cpp:96-109`. The CLI's poll with a
zero timeout returns -1 when input is unavailable at `src/main.cpp:29-37`.
Output uses stdout or the file specified by -o at `src/main.cpp:22-28`
and lines 38-42. `tests/cli_tests.py:29-63` checks exact guest output,
host exit status, redirected output, input, and EOF. The write-up lists
three core calls in this group, and all three are implemented.

## Category E — Multi-HART Bootstrapping (start_hart/stop_hart) (2.5 pts)

Implements start_hart and stop_hart with phase-aligned wake, the specified ABI, and the required edge-case handling.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| E1 | start_hart wakes a dormant HART: a0=target id, a1=entry PC, a2=argument; target architectural state (PC, argument in its a0) applied on the falling edge and the target begins fetching on the next rising edge; stop_hart re-parks a HART; both return 0 on success or a non-zero error in a0; all edge cases handled (start on running HART, id out of range, stop on dormant HART, self-stop, restart after stop). | -0.0 |
| E2 | Start/stop work, but a minor issue: the target’s state applied on the rising edge (potential race that the test set does not expose), OR one edge case returns success instead of an error without corrupting state. | -0.5 |
| E3 | One class wrong: the wake is not phase-aligned so the started HART races its own decode (intermittent), OR two or more edge cases mishandled (e.g., double-start not rejected, out-of-range id not caught). | -1.25 |
| E4 | start_hart brings a HART up but at the wrong PC/argument (wrong ABI registers), OR stop_hart does not actually re-park the HART. | -1.75 |
| E5 | No usable bootstrapping; non-zero HARTs cannot be started (or cannot be stopped) via the syscalls. | -2.5 |

**Claim: E1, 2.5/2.5.** The write-up controls where it differs from this
rubric. Its ABI is a0=target id, a1=SATP, a2=entry PC, and a3=opaque argument.
The target receives the opaque argument in a3. start_hart returns 1 when
the target starts and 0 for an invalid or already-running target. stop_hart
parks the caller and has no specified return value. Dispatch follows this
ABI at `src/pipeline/writeback.cpp:24-29`. Validation and queued starts
are at `src/runtime/runtime.cpp:110-126`. The target's SATP, a3, and PC
are applied after falling-edge publication at lines 191-197.
All harts boot at the ELF entry through `src/elf/elf_loader.cpp:224-226`.
`tests/writeback_tests.cpp:139-213` checks starting, double-start rejection,
invalid IDs, all hart-status return codes, and restart at a translated PC.
Self-stop and all-stopped shutdown are covered at lines 105-114 and 184-213.

## Category F — Termination and Determinism (1.0 pts)

Machine termination and reproducible ordering of same-tick side effects.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| F1 | exit terminates the whole machine; the machine also halts when every HART is dormant/stopped; shutdown cleanly drains and releases all stage threads (no thread left blocked on the barrier); same-tick side effects (putchar/getchar/start_hart/stop_hart) serialized in ascending HART id order for reproducible output. | -0.0 |
| F2 | Termination correct, but a minor issue: same-tick side effects not serialized in a fixed HART-id order (output ordering non-deterministic across runs) while termination itself is clean. | -0.5 |
| F3 | Termination or shutdown broken: all-dormant does not halt (hang) OR shutdown leaves a thread blocked on the barrier, OR exit stops only the calling HART instead of the machine. | -1.0 |

**Claim: F1, 1.0/1.0.** `src/runtime/runtime.cpp:129-168` services pending
writeback actions in ascending hart order after all rising work has finished.
The falling rendezvous applies starts and parking before the next fetch.
`src/pipeline/pipeline.cpp:60-94` releases every stage through the same
two barriers and stops all threads together after a complete tick.
`src/runtime/runtime.cpp:201-206` terminates for exit or no running harts.
`tests/writeback_tests.cpp:105-137` checks ordered output, ordered input,
all-stopped termination, and global exit while another hart loops.


Explicit exit uses the code in a0. If every hart has called stop_hart, the
exit code is 0. If execution ends with a faulted hart, the exit code is 1.
This also covers a mixture of stopped and faulted harts. The running
two-hart scenarios in `tests/writeback_tests.cpp:246-261` check normal
stop combined with illegal-instruction and out-of-bounds load faults.
The CLI check also runs a shared ELF with one stopped and one faulted hart.
These added scenarios passed on macOS.

## Score Summary

| Category | Max | Earned |
| --- | ---: | ---: |
| A — Build and Structure | 0.5 | 0.5 |
| B — Register Writeback & x0 Semantics | 2.0 | 2.0 |
| C — Syscall Interface & Dispatch (ABI) | 2.0 | 2.0 |
| D — Core Syscalls | 2.0 | 2.0 |
| E — Multi-HART Bootstrapping | 2.5 | 2.5 |
| F — Termination & Determinism | 1.0 | 1.0 |
| **Total** | **10.0** | **10.0** |

## Verification

The shell build compiles all ten test suites and the CLI under C++23 with
-Wall, -Wextra, -Wpedantic, -Wconversion, -Wshadow, and -Werror.
The CLI integration checks use generated RV32 ELF files and compare exact
output bytes and exit codes. The score selections are a self-assessment
for the Canvas rubric, subject to instructor grading.

All ten suites pass on macOS. The optimized AddressSanitizer plus
UndefinedBehaviorSanitizer run and the separate ThreadSanitizer run pass
without reports. On Debian 13.7 (aarch64), GCC 14.2.0 and CMake 3.31.6 build
the project in default and Release modes. All ten suites pass in both
builds and with the shell build. The CLI ELF checks pass for each build.
