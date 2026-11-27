# Part IV Grading Rubric: Decoding

COSC530 — ISA Project

Student: Swathi Bangalore Satish<br>
NetID: sbangal1<br>
Date: October 25, 2026

## Category A — Build and Structure (0.5 pts)

Does the Part IV code compile and is the decode stage factored into its own source file(s) as required?

| Step | Criterion | Deduction |
| --- | --- | ---: |
| A1 | Compiles cleanly, decode stage in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness on immediate assembly, unaligned field reads). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR decode is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 (and verify remaining categories by code reading only) |

**Claim: A1, 0.5/0.5.** The decoder is separated into
`include/pipeline/decode.hpp:1-29` and `src/pipeline/decode.cpp:1-143`.
The standard-library-only build includes it at `CMakeLists.txt:26-35`.
C++23 and strict compiler warnings are configured at `CMakeLists.txt:1-19`.
All seven suites and the CLI compile with these warnings plus `-Werror`.

## Category B — Opcode Decode and Type Classification (1.5 pts)

Reads the 7-bit opcode and classifies each instruction into exactly one of the six types (R, I, S, B, U, J).

| Step | Criterion | Deduction |
| --- | --- | ---: |
| B1 | Extracts the 7-bit opcode (inst[6:0]); classifies every supported instruction into the correct single type; no opcode resolves to more than one type; unknown opcodes flagged as illegal. | -0.0 |
| B2 | Classification correct, but a minor issue: illegal/unknown opcodes not detected (silently mis-typed), OR one category label wrong while the field layout still matches. | -0.5 |
| B3 | One opcode systematically mapped to the wrong type (e.g., JALR treated as J), so that instruction class decodes incorrectly. | -0.75 |
| B4 | Type classification driven by something other than the opcode (e.g., guessing from funct3), OR two or more opcodes mis-typed. | -1.0 |
| B5 | No usable opcode-based type classification. | -1.5 |

**Claim: B1, 1.5/1.5.** The seven-bit opcode is extracted at
`src/pipeline/decode.cpp:17` and classified at `src/pipeline/decode.cpp:20-115`.
OP/AMO are R; OP-IMM/LOAD/JALR/SYSTEM/FENCE are I; STORE is S; BRANCH is B;
LUI/AUIPC are U; JAL is J. Unknown opcodes are illegal at line 114.
Classification and invalid words are tested at `tests/decode_tests.cpp:42-125`.

## Category C — Field Extraction and Immediate Reconstruction (2.5 pts)

Extracts rs1, rs2, rd, funct3, funct7, and reassembles each type’s immediate from its scattered bit fields, sign-extended to 32 bits via the Part I sign_extend.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| C1 | All register/funct fields extracted at correct positions; I/S/B/U/J immediates reassembled correctly (including the scrambled imm[12\|10:5]/imm[4:1\|11] for B and imm[20\|10:1\|11\|19:12] for J); each immediate sign-extended to 32 bits with sign_extend. | -0.0 |
| C2 | Immediates correct, but a minor issue: shamt for SLLI/SRLI/SRAI not masked to 5 bits, OR one register/funct field read at a slightly wrong position that does not break the test set. | -0.5 |
| C3 | One immediate type reconstructed incorrectly (most commonly B or J bit-scrambling), OR U-type immediate not placed in the upper 20 bits. | -1.0 |
| C4 | Immediate sign extension omitted or done by the host type (works only for positive immediates), OR two or more immediate types reconstructed incorrectly. | -1.75 |
| C5 | Immediates and/or register fields not meaningfully extracted. | -2.5 |

**Claim: C1, 2.5/2.5.** Register and funct fields are extracted at
`src/pipeline/decode.cpp:11-15`. I/S/B/U/J immediates are reconstructed at
`src/pipeline/decode.cpp:19-50` using the branchless Part I helper at
`include/machine/machine.hpp:39-44`. Shift immediates are masked to five bits
at `src/pipeline/decode.cpp:69-72`. Immediate boundaries and literal expected
values are tested at `tests/decode_tests.cpp:47-89` and
`tests/decode_tests.cpp:204-236`.

## Category D — Operand Selection and Register-File Reads (2.5 pts)

Populates the left/right ALU inputs and strval per instruction type, reading the register file on the rising edge.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| D1 | Correct operands per type: R uses rs1/rs2; I uses rs1 + immediate; S uses rs1 (base) + immediate with the store value from rs2 in strval; B uses rs1/rs2; register file read on the rising edge; rd captured for writing types and set to 0 for B/S. | -0.0 |
| D2 | Operands correct, but read timing is wrong (register file read on the falling edge or outside the two-phase discipline), OR rd not zeroed for B/S types. | -0.5 |
| D3 | One operand-selection error: store value taken from the wrong register, OR I-type right operand taken from a register instead of the immediate, OR base/offset swapped for S. | -1.0 |
| D4 | Operands not routed through the left/right/strval structure fields (e.g., decoded into loose variables later parts cannot consume), OR register file not read via the read/write API. | -1.75 |
| D5 | Operands not selected/populated in a usable way. | -2.5 |

**Claim: D1, 2.5/2.5.** R and B instructions use rs1/rs2; I uses
rs1/immediate; S uses rs1/immediate with rs2 data in
`displacement_or_store_value` at `src/pipeline/decode.cpp:35-56` and
`src/pipeline/decode.cpp:116-118`. Non-writing instructions, including B/S,
set rd=0 at line 119. Register reads occur in the rising-edge decode at
`src/pipeline/decode.cpp:128-136`; output latches on falling at lines 138-142.
Timing and state preservation are tested at `tests/decode_tests.cpp:128-144`
and `tests/decode_tests.cpp:238-259`.

## Category E — ALU Operation Decode (1.5 pts)

Maps opcode + funct3 (+ funct7 where required) to the correct AluOp.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| E1 | Correct AluOp for all supported instructions; funct7 disambiguates the collisions (ADD/SUB, SRL/SRA, and the M-extension ADD/MUL, SRL/DIVU, etc.); LOAD/STORE forced to ADD; branches use SUB. | -0.0 |
| E2 | Mostly correct, but a minor issue: one funct7 collision resolved wrong (e.g., SRA decoded as SRL), OR the -m disable path not honored (M ops decode even when RV32M is off). | -0.5 |
| E3 | funct7 not consulted where required, so a group of same-funct3 instructions all map to one op, OR LOAD/STORE not forced to ADD. | -1.0 |
| E4 | ALU operation not meaningfully derived from the encoding. | -1.5 |

**Claim: E1, 1.5/1.5.** The thirteen allowed operations are defined at
`include/pipeline/pipeline.hpp:11-15`. Opcode/funct3/funct7 selection and the
RV32M disable check are at `src/pipeline/decode.cpp:53-74`. LOAD/STORE use Add
at lines 43-52; branches use Sub at line 42. Per the TA clarification, SLT,
SLTU, SLTI, SLTIU, MULH, MULHSU, and MULHU are illegal at lines 58, 65, and 67.
ALU mappings are tested at `tests/decode_tests.cpp:38-79`; all seven excluded
instructions are tested for parking/restart at `tests/decode_tests.cpp:165-182`.

## Category F — Special-Case Instructions and PC-Relative Setup (1.5 pts)

Handles the encoding-specific semantics for LUI, AUIPC, JAL, and JALR.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| F1 | LUI adds the upper immediate to 0; AUIPC adds the upper immediate to the PC of the AUIPC instruction itself; JAL is J-type and PC-relative; JALR is correctly treated as I-type (rs1 + immediate), not J-type. | -0.0 |
| F2 | Three of the four correct, but one minor slip: AUIPC uses the wrong PC (e.g., PC+4 instead of the instruction’s own PC), OR LUI adds to something other than 0. | -0.5 |
| F3 | JALR mis-decoded as J-type (or its target computed PC-relative instead of rs1-relative). | -1.0 |
| F4 | Two or more of LUI/AUIPC/JAL/JALR handled incorrectly, OR their PC-relative setup is absent. | -1.5 |

**Claim: F1, 1.5/1.5.** LUI uses zero plus the upper immediate;
AUIPC uses its own captured PC plus that immediate at
`src/pipeline/decode.cpp:21-24`. Fetch preserves the instruction PC at
`src/pipeline/fetch.cpp:49-65`. JAL retains its J-type PC-relative displacement
at `src/pipeline/decode.cpp:25-31`; JALR uses I-type rs1/immediate at lines
32-34 and 116. Setup is tested at `tests/decode_tests.cpp:82-91` and
`tests/decode_tests.cpp:146-161`.

## Score Summary

| Category | Max | Earned |
| --- | ---: | ---: |
| A — Build and Structure | 0.5 | 0.5 |
| B — Opcode Decode & Type Classification | 1.5 | 1.5 |
| C — Field Extraction & Immediates | 2.5 | 2.5 |
| D — Operand Selection & Reg Reads | 2.5 | 2.5 |
| E — ALU Operation Decode | 1.5 | 1.5 |
| F — Special-Case & PC-Relative Setup | 1.5 | 1.5 |
| **Total** | **10.0** | **10.0** |

## Verification

All seven suites and the CLI compile under C++23 with `-Wall`, `-Wextra`,
`-Wpedantic`, `-Wconversion`, `-Wshadow`, and `-Werror`. All seven suites pass
locally, including an optimized AddressSanitizer/UndefinedBehaviorSanitizer
run. Test assertions remain enabled in optimized builds at
`CMakeLists.txt:76-83` and `tests/run_tests.sh:12-17`.

Atomic and CSR decoding, SFENCE.VMA validation, EBREAK as a NOP, illegal HART
parking/restart, and the checkpoint 3 predictor corrections are covered by the
included tests. Details and code references are in `docs/CHECKPOINT4_NOTES.md`;
additional verification evidence is in `docs/CHECKPOINT4_AUDIT.md`.

Verification passed on macOS/Apple Clang 17 and Debian GNU/Linux 13 (aarch64)
with GCC 14.2.0 and CMake 3.31.6. All seven suites pass in default and Release
CMake builds and with the Linux shell build. The CLI load check also passes.
Commands and results are in `docs/CHECKPOINT4_LINUX_VERIFICATION.md`.
The CLI loads ELF files; complete instruction execution and writeback
remain later checkpoints. The score selections are a self-assessment for the
Canvas rubric, subject to instructor grading.
