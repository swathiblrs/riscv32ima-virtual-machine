# RV32IMA Virtual Machine Roadmap

This roadmap tracks the seven course checkpoints. Implementation files should be
written by the student in accordance with the course academic-integrity policy.

## Part 1 — Machine foundation (current)

### 1. Build and structure

- [x] Choose and document the local C++23 build process.
- [x] Keep declarations and definitions in separate `.hpp` and `.cpp` files.
- [x] Use only the C++ standard library.
- [x] Enable useful compiler warnings.
- [x] Use fixed-width integer types for architectural state.

### 2. Configuration and precedence

- [x] Record every required built-in default from the assignment.
- [x] Parse and validate all command-line switches.
- [x] Parse configuration files, comments, whitespace, and duplicate keys.
- [x] Reject forbidden configuration-file keys (`f`, `i`, and `o`).
- [x] Apply precedence: command line > configuration file > defaults.
- [x] Test valid values, boundary values, malformed values, and unknown keys.

### 3. Machine memory

- [ ] Allocate the configured number of bytes without initializing them.
- [ ] Treat a physical address as an index into RAM.
- [ ] Establish one memory-access interface for future fetch/load/store users.
- [ ] Plan for bounds checks and future MMU/cache layers behind that interface.

### 4. Register file and `x0`

- [ ] Store 32 independent 32-bit integer registers per HART.
- [ ] Provide register read and write operations.
- [ ] Make every read of `x0` return zero.
- [ ] Discard every write to `x0`.
- [ ] Validate register indexes.

### 5. PC, SP, and CSRs

- [ ] Maintain a program counter for every HART.
- [ ] Leave the stack pointer uninitialized for startup code to set later.
- [ ] Represent the required CSR numbers explicitly rather than as indexes.
- [ ] Add `mhartid`, `satp`, `cycle`, `time`, and `instret` state per HART.
- [ ] Expose the high and low halves of each 64-bit counter correctly.
- [ ] Start `satp` at zero and keep it zero when the MMU is disabled.
- [ ] Distinguish read-only and read/write CSRs.

### 6. Sign extension

- [ ] Accept a value and the position of its sign bit.
- [ ] Return the value sign-extended to 32 bits.
- [ ] Use no loops and no `if`/`else` conditionals.
- [ ] Test positive, negative, minimum, maximum, and edge sign-bit positions.

### 7. Part 1 submission review

- [ ] Add the required name/date/synopsis header to submitted code.
- [ ] Comment every function and important decision.
- [ ] Create `RUBRIC.1.md` with honest self-assessed scores.
- [ ] Cite exact filenames and line numbers in `RUBRIC.1.md`.
- [ ] Confirm that only the intended Part 1 files are uploaded to Canvas.

## Part 2 — ELF loader

- [ ] Validate 32-bit, little-endian RISC-V executable ELF headers.
- [ ] Read program headers and load segments through the memory interface.
- [ ] Zero the required difference between file size and memory size.
- [ ] Initialize each HART PC from the ELF entry address.
- [ ] Compare loaded memory with the instructor's inspection tooling.

## Part 3 — Fetch

- [ ] Fetch 32-bit instructions through the memory interface.
- [ ] Track the per-HART program counter.
- [ ] Produce the fetch/decode intermediate state.

## Part 4 — Decode

- [ ] Decode supported instruction formats and operands.
- [ ] Select the required ALU operation.
- [ ] Produce the decode/execute intermediate state.

## Part 5 — Execute

- [ ] Implement required RV32IMA and CSR execution behavior.
- [ ] Calculate results and required NZCV flags.
- [ ] Resolve branches and jumps.

## Part 6 — Memory

- [ ] Implement loads, stores, and atomic memory operations.
- [ ] Route every access through the memory interface.
- [ ] Produce the memory/writeback intermediate state.

## Part 7 — Writeback and integration

- [ ] Write architectural results in the writeback phase.
- [ ] Implement the required system calls.
- [ ] Complete multi-HART bootstrapping and dormant-HART behavior.
- [ ] Add stalls, bubbles, forwarding, and pipeline flushing.

## Later integration milestones

- [ ] Establish the two-phase, barrier-synchronized five-thread pipeline.
- [ ] Add double-buffered current/next pipeline registers.
- [ ] Build a correct non-overlapped reference path before optimizations.
- [ ] Add branch prediction without changing architectural results.
- [ ] Add L1/L2/L3 caches and MESI coherency behind the memory interface.
- [ ] Add the TLB and SV32 translation behind the memory interface.
- [ ] Run deterministic end-to-end tests after every milestone.
