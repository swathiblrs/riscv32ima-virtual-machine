# Part VI Grading Rubric: Memory

COSC530 — ISA Project

Student: Swathi Bangalore Satish<br>
NetID: sbangal1<br>
Date: November 9, 2026

## Category A — Build and Structure (0.5 pts)

Does the Part VI code compile and is the memory stage factored into its own source file(s) as required?

| Step | Criterion | Deduction |
| --- | --- | ---: |
| A1 | Compiles cleanly, memory stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness on sub-word loads, unaligned access on the memory word). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR memory is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 (and verify remaining categories by code reading only) |

**Claim: A1, 0.5/0.5.** The stage is defined in
`include/pipeline/memory.hpp:1-32` and implemented in
`src/pipeline/memory.cpp:1-112`. CMake builds the source at
`CMakeLists.txt:25-37` and registers the test at lines 50-53. The project uses
the C++ standard library.

## Category B — Load/Store Execution and Sub-Word Extension (3.0 pts)

For LOAD and STORE only, uses the ALU-computed address in result, stores
strval, loads and overwrites result, with correct signed/zero extension for
sub-word accesses.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| B1 | STORE writes strval to the address in result (SB/SH/SW at 1/2/4 bytes, little-endian); LOAD reads from result and overwrites result with the loaded value; LB/LH sign-extend via the Part I sign_extend, LBU/LHU zero-extend; non-memory instructions pass through untouched. | -0.0 |
| B2 | Correct, but a minor issue: LOAD result written to a field other than result (later parts tolerate it), OR SW/LW correct but a sub-word width read/writes one extra/fewer byte in a way the test set tolerates. | -0.5 |
| B3 | One extension error: LB/LH zero-extend instead of sign-extend (or LBU/LHU sign-extend), OR sub-word access not little-endian. | -1.0 |
| B4 | Load/store not sized by the memop width (always 32-bit), OR STORE uses the wrong value/address, OR LOAD does not overwrite result for the writeback stage. | -2.0 |
| B5 | Load/store data not moved to/from memory in a usable way. | -3.0 |

**Claim: B1, 3.0/3.0.** `src/pipeline/memory.cpp:11-15` decodes the byte
width from memop. Lines 43-75 use the ALU address in result, assemble or
disassemble little-endian bytes, and use sign_extend for LB and LH. The load
overwrites result, and other instructions pass through the default case.
`tests/memory_tests.cpp:64-95` checks all five loads, all three stores,
pass-through, and fault parking. The write-up also requires AMOs.
`src/pipeline/memory.cpp:17-30` and lines 63-72 implement the nine AMOs and
LR/SC. `src/machine/cache.cpp:379-414` holds one lock for each transaction.
`tests/memory_tests.cpp:148-185` checks the old value, the replacement,
reservation failure, and concurrent increments.

## Category C — Cache Hierarchy and Lookup (3.0 pts)

Performs the L1 → L2 → L3 lookup path against the configured levels (-cL),
indexing by the per-level block size, and determines hit/miss correctly.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| C1 | Access probes L1, then L2, then L3 on a miss, then main memory; each level indexed/tagged by its own block size (-cbs, a power of two); -cL honored (0 = no cache, 1/2/3 = levels present); a lower-level hit fills the higher levels; hit/miss determined by a valid tag match. | -0.0 |
| C2 | Lookup works, but a minor issue: a lower-level hit does not refill the higher level(s) (correct data, wrong locality), OR -cL 0 path still routes through a cache structure that always misses rather than bypassing. | -0.5 |
| C3 | One level mis-indexed (wrong block-offset/index split for its -cbs), OR the hierarchy is probed in the wrong order so a stale higher-level copy can shadow a fresher lower-level one. | -1.5 |
| C4 | Only a single flat cache implemented regardless of -cL, OR hit/miss determined by something other than a valid tag match. | -2.25 |
| C5 | No usable cache lookup; every access goes straight to memory (with caches configured on). | -3.0 |

**Claim: C1, 3.0/3.0.** `src/machine/cache.cpp:54-73` indexes and checks tags
using each cache's block size. Lines 281-315 probe the enabled levels in
order, bypass them when the level count is zero, and refill missed upper
levels. `tests/cache_tests.cpp:38-68` distinguishes a cold miss, a lower
level hit, and the refilled L1 hit.

## Category D — Associativity and Eviction Policies (2.5 pts)

Implements the per-level cache type (dm/sa/fa) and the eviction policy
(fifo/lru/lfu) for choosing a victim within a set.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| D1 | Direct-mapped, set-associative, and fully-associative mappings all correct per level; on a miss into a full set the victim is chosen by the level’s configured policy (FIFO/LRU/LFU); the chosen policy’s bookkeeping (insertion order / recency / frequency) is updated on the right events. | -0.0 |
| D2 | Associativity correct, but a minor issue: one policy’s bookkeeping updated on the wrong event (e.g., LRU updated only on miss, not on hit), producing occasional wrong victims. | -0.5 |
| D3 | One eviction policy systematically wrong (e.g., LFU behaves as FIFO), OR set-associative/fully-associative collapses to a single way. | -1.25 |
| D4 | Associativity not honored (all levels treated as direct-mapped regardless of dm/sa/fa), OR victim chosen arbitrarily rather than by the configured policy. | -1.75 |
| D5 | No meaningful associativity or eviction; entries overwritten without a set/policy model. | -2.5 |

**Claim: D1, 2.5/2.5.** `src/machine/cache.cpp:39-70` calculates sets and
ways for each configured mapping. Lines 76-82, 104-134, and 138-147 maintain
policy metadata and choose victims within the set. LFU uses insertion age
to break ties. `tests/cache_tests.cpp:12-36` checks the three policies,
including cases where LRU and LFU choose different victims.

## Category E — Write Policies (2.0 pts)

Implements write-through vs. write-back per level, with dirty-bit tracking
and writeback-on-eviction.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| E1 | wt writes propagate to the next level (and ultimately memory) on every store; wb marks the line dirty and defers the write, flushing to the next level only on eviction of a dirty line; dirty bits tracked per line; the -cw setting honored per level. | -0.0 |
| E2 | Policy correct, but a minor issue: a dirty line is flushed on eviction even when clean (redundant writes, correct data), OR write-allocate/no-write-allocate choice inconsistent but not data-corrupting. | -0.5 |
| E3 | Write-back does not flush dirty lines on eviction (silently loses stores), OR write-through does not propagate past the first level. | -1.0 |
| E4 | Write policy not distinguished (wt and wb behave identically), OR dirty state not tracked at all. | -2.0 |

**Claim: E1, 2.0/2.0.** `src/machine/cache.cpp:91-101` and lines 138-147
track modified bytes within each write-back line. Lines 306-311 and 319-334
propagate dirty data on eviction and implement the per-level write policies.
Demand stores allocate on write-back misses and bypass write-through misses.
Internal writebacks update resident lines or continue toward RAM.
`tests/cache_tests.cpp:38-68` checks that dirty data stays out of RAM
through the first eviction, then reaches RAM after the lower-level eviction. The write-through case checks immediate RAM visibility.

## Category F — Cache Coherency (MESI) (3.5 pts)

Maintains coherence across HARTs via the configured protocol (snoop = MESI),
with a serialized bus/snoop point.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| F1 | Lines carry Modified/Exclusive/Shared/Invalid state; a read miss that finds the line in another cache lands in Shared (with the holder demoted from M/E as required, writing back if Modified); a write/RFO invalidates other copies and moves the writer to Modified; snoops serialize on a single bus point so at most one transaction is in flight; -cc none disables coherency and -cc dir uses a directory instead of a global snoop bus. | -0.0 |
| F2 | Transitions correct, but a minor issue: Exclusive not distinguished from Shared (a clean exclusive line always treated as Shared, causing extra bus traffic but no incorrect data), OR write-back on an M→S downgrade issued redundantly. | -0.75 |
| F3 | One transition class wrong: a write does not invalidate other sharers (stale reads possible on another HART), OR an M line is not written back when another HART reads it. | -1.75 |
| F4 | Snoops not serialized (no single bus/serialization point), so concurrent transactions can race, OR two or more state transitions systematically wrong. | -2.5 |
| F5 | No coherency protocol; per-HART caches can hold conflicting values with no reconciliation. | -3.5 |

**Claim: F1, 3.5/3.5.** `src/machine/cache.cpp:235-279` writes back dirty
peer data before downgrading or invalidating a copy. Snoop mode visits
private caches, directory mode targets the holders listed for each physical
block, and none skips peer synchronization. Lines 281-315 register new
copies and choose Shared or Exclusive on fill. Lines 319-368 give the
writer Modified state and invalidate peer copies. Both coherence modes use
the seam mutex to serialize transactions. `tests/cache_tests.cpp:70-108`
checks peer visibility, no-coherence bypass, and interleaved reads and
writes through evictions.

## Category G — MMU and TLB (SV32) (3.5 pts)

Translates virtual to physical addresses via an SV32 two-level page-table
walk, gated by satp, with a TLB cache of translations.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| G1 | When satp.MODE = 1 (SV32) performs a two-level page-table walk (10-bit VPN[1]/VPN[0], 12-bit page offset), assembling the physical address from the leaf PTE’s PPN plus offset; TLB probed first and filled on a miss; satp.MODE = 0 (BARE) and -mmu off bypass translation entirely (physical == virtual); -tlb 0 disables the TLB (walk every time). | -0.0 |
| G2 | Translation correct, but a minor issue: TLB not invalidated when satp changes (stale mappings survive a page-table switch), OR a superpage/megapage leaf at level 1 not handled while 4 KiB pages work. | -0.75 |
| G3 | One walk error: VPN split or PTE field offsets slightly wrong so a class of addresses mistranslates, OR the TLB returns a hit without checking validity. | -1.75 |
| G4 | Page-table walk not two-level (single-level or wrong stride), OR -mmu off/BARE mode does not bypass translation (translates when it must not). | -2.5 |
| G5 | No usable address translation; virtual addresses used directly even in SV32 mode. | -3.5 |

**Claim: G1, 3.5/3.5.** `src/machine/mmu.cpp:21-52` checks and fills TLB
entries. Lines 81-125 invalidate on a changed satp generation, bypass BARE,
and resolve 4 KiB and 4 MiB leaves. `src/machine/cache.cpp:179-187` routes
PTE reads through the physical cache hierarchy. Stores spanning pages
preflight both translations at lines 338-354. The memory stage parks the
hart with the specific fault at `src/pipeline/memory.cpp:78-110`.
`tests/mmu_tests.cpp:7-47` and `tests/memory_tests.cpp:97-137` check root
switching, discontiguous pages, permission faults, and cached PTEs.

## Category H — Structural Stalls and Multi-Cycle Memory (2.0 pts)

Stalls the pipeline when memory cannot complete in one tick (cache miss,
lower-level fetch, lock contention) instead of advancing with stale data.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| H1 | When an access cannot complete in the current tick (miss servicing, page walk, contended lock), the memory stage stalls: the front end is frozen and a bubble is injected downstream so the rest of the pipeline drains, and the stage resumes with the real data once it arrives; no stage advances with data it has not received. | -0.0 |
| H2 | Stalls correctly, but a minor issue: over-stalls (holds more cycles than needed, correct but slow), OR the bubble is injected into the wrong latch while data stays correct. | -0.5 |
| H3 | Multi-cycle memory modeled but the front end is not frozen correctly, so an instruction is dropped or duplicated during the stall. | -1.0 |
| H4 | Memory treated as always single-cycle (no stall on miss/contention), so the pipeline advances with data that has not actually arrived. | -2.0 |

**Claim: H1, 2.0/2.0.** `src/machine/cache.cpp:25-34` adds a modeled cycle
for lock contention. A demand read incurs one stall per cache level missed,
so an L1/L2/L3 miss adds three cycles. See lines 281-315.
`src/machine/mmu.cpp:96-97` counts page-walk steps.
`src/pipeline/memory.cpp:78-110` issues once, publishes bubbles during the
wait, and publishes the completed value on falling. Fetch holds PC and FD
at `src/pipeline/fetch.cpp:108-111`. Decode holds DE and retains any
writeback bypass at `src/pipeline/decode.cpp:146-150` and lines 166-172.
Execute holds EM at `src/pipeline/execute.cpp:190-194`.
`tests/memory_tests.cpp:200-257` checks frozen fetch, correct results after
the miss, and suppression of younger instructions after a memory fault.
Lines 139-146 check exactly three stalls on a cold load and zero on an L1 hit.

## Score Summary

| Category | Max | Earned |
| --- | ---: | ---: |
| A — Build and Structure | 0.5 | 0.5 |
| B — Load/Store & Sub-Word Extension | 3.0 | 3.0 |
| C — Cache Hierarchy & Lookup | 3.0 | 3.0 |
| D — Associativity & Eviction | 2.5 | 2.5 |
| E — Write Policies | 2.0 | 2.0 |
| F — Cache Coherency (MESI) | 3.5 | 3.5 |
| G — MMU & TLB (SV32) | 3.5 | 3.5 |
| H — Structural Stalls & Multi-Cycle Mem | 2.0 | 2.0 |
| **Total** | **20.0** | **20.0** |

## Verification

All nine suites and the CLI compile under C++23 with `-Wall`, `-Wextra`,
`-Wpedantic`, `-Wconversion`, `-Wshadow`, and `-Werror` in the shell build.
Test assertions remain enabled in optimized builds at
`CMakeLists.txt:84-91` and `tests/run_tests.sh:12-17`.

The tests cover load and store widths, LR/SC, AMOs, cache policies, coherence,
SV32 page faults, and memory stalls. The threaded pipeline tests use the
production memory stage and a writeback probe to check register results.

All nine suites pass with the macOS shell build and on Debian 13.7 (aarch64)
with GCC 14.2.0 and CMake 3.31.6. On Debian, the suites pass in default and
Release CMake builds and with the shell build. Both CLI examples load a test
RV32 ELF at entry 0x1000. The score selections are a self-assessment for the
Canvas rubric, subject to instructor grading.
