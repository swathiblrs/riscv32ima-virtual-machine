# Checkpoint 5 Implementation Notes

**Source files**

`src/pipeline/execute.cpp` contains the ALU, NZCV conditions, forwarding,
instruction execution, and the two-phase execute stage. Its API is declared in
`include/pipeline/execute.hpp`. The thirteen existing AluOp values are unchanged.

The Part V rubric explicitly requires SLT/SLTU results. Decode now marks the
register and immediate comparison variants, selects Sub, and execute places
N!=V or !C into result bit zero. This honors the write-up's prohibition on
additional ALU operations. MUL, MULH, MULHSU, and MULHU share Mul and use
decoded funct3 to select the product half and operand signedness. The previously
submitted checkpoint 4 ZIP is unchanged and retains that checkpoint's scope.

**Stage wiring**

Use one PipelineControl and four double-buffered instruction latches per HART:

```cpp
isa::PipelineControl control;
isa::PipelineRegister<isa::PipelineInstruction> fd, de, em, mw;
isa::FetchStage fetch(memory, hart_index, fd, &control);
isa::DecodeStage decode(hart, fd, de, enable_m, enable_a, &control, &de, &mw);
isa::ExecuteStage execute(hart, de, em, mw, control);
```

All five stages must run under the same PipelineClock. The memory stage reads
EM and publishes final load/AMO values in MW. The writeback stage captures MW on
rising and writes GPRs on falling. Those production stages remain Parts VI/VII.
The complete runnable five-thread test arrangement, using narrowly scoped
memory/writeback doubles, is in `tests/execute_tests.cpp:225-331`.

Passing DE into decode permits its one-cycle load-use check. Passing MW also
permits same-cycle writeback bypass: decode reads GPRs before writeback's falling
write, so an instruction three positions behind a producer still needs that
completed MW value. Execute forwards EM before MW for each real source. If the
nearer producer is a load/atomic/CSR whose value is not available yet, execute
waits instead of using an older MW result or forwarding an address as data.

**Clock and phase ownership**

Stages read current latches and prepare next results on rising. The reusable
condition-variable barrier publishes the completed phase before any stage
advances. Decode owns decode_stall/decode_fault; execute owns its stall/fault and
redirect fields. Fetch/decode consume these completed signals only on falling.
The second rendezvous completes all latch writes before the next rising phase.
No stage reads another stage's next instruction buffer.

Fetch alone commits PC, fetch count, and cycle count on falling. A load-use stall
holds PC and FD and publishes a bubble into DE. An execute-side unavailable
operand holds DE as well while older work drains. Correct predictions add no
recovery bubble. Mispredictions clear both FD and DE and redirect fetch on that
falling edge; execute trains the predictor in the same phase.

Clocked fetch uses the direction predictor and direct B/J targets. JALR uses a
sequential prediction until execute has its forwarded register operand; its
target is always checked and bit zero is cleared. With prediction disabled,
fetch predicts sequentially for all control transfers. The earlier standalone
fetch API, without shared control, retains its sequential behavior.

Speculative instruction-fetch faults travel as markers to execute, allowing an
older branch in decode or execute to squash them. A real fault reaching execute
parks with its original reason. Wrong-path illegal decodes are also suppressed
when an older branch redirects. The tests cover these cases, including a
predicted address outside RAM.

**Verification coverage**

The eight suites cover prior configuration, machine, ELF, MMU, cache, fetch and
decode behavior plus the new execute implementation. The execute suite includes:

- Literal values for every operation, masked shift extremes, signed/unsigned
  division and remainder, division by zero, and INT_MIN/-1.
- NZCV and six branch conditions checked against mathematical range/order
  references for boundary values and 10,000 deterministic operand pairs.
- SLT/SLTU and immediate forms, forwarded operands, x0, invalid/non-writing
  producers, and near-producer priority over older values.
- Negative load/store offsets, preserved/forwarded store data, and a changed
  raw instruction word proving that the ALU does not decode instructions.
- Exactly one load-use stall, frozen PC/FD, one DE bubble, MW forwarding,
  load-to-store hazards, and no false immediate/x0 hazards.
- Taken/not-taken misprediction recovery, both squashed stages, correct
  prediction with no recovery bubbles, JAL/JALR, and speculative faults.
- Rising/falling result visibility, predictor training from the saved PC, and
  restartable illegal-operation parking. Threaded scenarios repeat ten times.

The CLI still loads ELF files. The test doubles do not claim to implement the
production memory, atomic, CSR writeback, or syscall behavior of later parts.

**Build verification before the multiply update**

Default and Release CMake/CTest builds pass on macOS with Apple Clang 17 and
CMake 4.4.4. The Release test commands undefine NDEBUG so assertions remain
active. All eight suites also pass optimized AddressSanitizer plus
UndefinedBehaviorSanitizer builds, and a separate ThreadSanitizer build, with
no sanitizer reports. Recovery signals and latch publication use an explicit
mutex/condition-variable rendezvous; no sanitizer suppressions were used.

A temporary Debian GNU/Linux 13 (aarch64) VM with GCC 14.2.0 and CMake 3.31.6
built a fresh ZIP of the earlier CMake/source/header/test files with strict
warnings and -Werror. All eight suites pass in default and Release CMake builds
and with `sh tests/run_tests.sh`. The Release binary retains assertion text.
The CLI loads a generated ELF32 RISC-V fixture with one PT_LOAD segment and entry
0x1000. No host folders were mounted in the VM. The VM is deleted after testing.

The complete project ZIP excludes build products and Git history; separate
README.5.md and RUBRIC.5.md copies are supplied for upload. Previous checkpoint
documents in the ZIP describe their historical versions, not current behavior.
These results do not guarantee the instructor's hidden tests or grade. Linux
x86_64 has not been tested; Linux aarch64 and macOS arm64 are the tested hosts.

**Earlier Linux-verified source snapshot**

The earlier CMakeLists.txt, src/, include/, and tests/ files match the Linux-tested
source ZIP byte for byte. SHA-256 over sorted relative paths, each followed by
a NUL byte, file bytes, and another NUL byte:

```text
f925940c50d15f5c8b730e484129844a33aa211b5dedc5b12fe1efeba48c255e
```

**Linux verification after the multiply update**

Debian 13.7 (aarch64), GCC 14.2.0, and CMake 3.31.6 built the extracted
submission ZIP. All eight suites passed in both default and Release CMake
builds and in the shell build. The standalone execute test passed, and both
README CLI examples loaded a generated RV32 ELF at entry 0x1000.
The tested ZIP had SHA-256 `ac3a76c21a98c5d62162bff7a5971d8168d215f26f0fe9c6dfd68cf1bb99d21c`.
Only verification documentation was updated in the ZIP afterward.
