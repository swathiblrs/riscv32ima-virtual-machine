# Part II Grading Rubric: Executable and Linkable Format

COSC530 — ISA Project

Student: Swathi Bangalore Satish<br>
NetID: sbangal1<br>
Date: September 20, 2026

## Category A — Build and Structure (0.5 pts)

Does the Part II code compile and is the ELF loader factored into its own
source file(s) as required?

| Step | Criterion | Deduction |
| --- | --- | ---: |
| A1 | Compiles cleanly, ELF loader in its own file, no external dependencies. | -0.0 |
| A2 | Compiles but emits warnings that indicate real problems (e.g., truncation, signedness, unaligned reads on header fields). | -0.25 |
| A3 | Compiles only after trivial fixes (missing include/import, one typo), OR loader is not separated into its own file. | -0.5 |
| A4 | Does not compile; requires nontrivial edits to build. | -0.5 (and verify remaining categories by code reading only) |

**Claim: A1, 0.5/0.5.** The public interface is isolated in
`include/elf/elf_loader.hpp:1-29`, and the implementation is isolated in
`src/elf/elf_loader.cpp:1-230`. It is included in the standard-library-only
build at `CMakeLists.txt:26-34` and compiles with all configured warnings plus
`-Werror`.

## Category B — ELF Header Parsing and Validation (2.5 pts)

Correctly reads the 52-byte ELF header at the required field offsets and
performs the four required verification checks before loading.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| B1 | All header fields read at correct offsets/sizes; validates `e_ident` (`\x7fELF`), `e_type` (executable), `e_machine` (RISC-V = 243), and `e_bitsize` (32-bit); rejects invalid files gracefully. | -0.0 |
| B2 | Header parsed correctly, but one of the four validation checks is missing or too weak (e.g., checks magic but not `e_machine`). | -0.5 |
| B3 | Two or more validation checks missing, OR one header field read at a wrong offset/size that happens not to break the test files. | -1.0 |
| B4 | Header field offsets are systematically wrong (e.g., 64-bit layout assumed), OR validation is essentially absent (loads anything). | -1.75 |
| B5 | Header not meaningfully parsed; `e_entry`/`e_phoff`/`e_phnum` not obtained correctly. | -2.5 |

**Claim: B1, 2.5/2.5.** Explicit little-endian field readers are at
`src/elf/elf_loader.cpp:56-80`. Every 52-byte ELF32 header field is parsed at
its required offset at `src/elf/elf_loader.cpp:107-126`. Magic, 32-bit class,
little-endian data, executable type, RISC-V machine 243, version, ABI, and size
validation is at `src/elf/elf_loader.cpp:128-146`. Invalid variants are tested
at `tests/elf_tests.cpp:127-156`.

## Category C — Program Header Table Parsing (2.0 pts)

Seeks to `e_phoff`, iterates `e_phnum` entries of 32 bytes each, and reads the
program header fields at the correct offsets.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| C1 | Seeks to `e_phoff`; iterates exactly `e_phnum` entries of `e_phentsize`/32 bytes; all PH fields read at correct offsets (note `p_flags` at offset 24, unlike 64-bit ELF); filters on `p_type == PT_LOAD`. | -0.0 |
| C2 | Iterates correctly but one PH field read at a wrong offset, OR uses a hardcoded entry size instead of `e_phentsize`/32 where it matters. | -0.5 |
| C3 | Does not filter on `p_type` (attempts to load non-loadable segments), OR miscounts entries (off-by-one on `e_phnum`). | -1.0 |
| C4 | Program header table located or iterated incorrectly (wrong seek base, wrong stride) so segments are read from the wrong offsets. | -1.5 |
| C5 | Program header table not parsed. | -2.0 |

**Claim: C1, 2.0/2.0.** All eight ELF32 program-header fields are decoded at
their exact offsets, including `p_flags` at offset 24, at
`src/elf/elf_loader.cpp:148-162`. The loader bounds-checks the table, uses
`e_phoff`, `e_phentsize`, and `e_phnum`, iterates exactly once per entry, and
filters for `PT_LOAD` at `src/elf/elf_loader.cpp:188-206`. The test fixture has
two loadable entries separated by an ignored `PT_NULL` entry at
`tests/elf_tests.cpp:33-76`.

## Category D — Segment Loading and Zero-Fill (3.0 pts)

Copies each loadable segment's `p_filesz` bytes from file offset `p_offset` to
memory address `p_vaddr`, and zero-fills the `p_memsz - p_filesz` remainder.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| D1 | Copies exactly `p_filesz` bytes from `p_offset` to `p_vaddr`; zero-fills `p_memsz - p_filesz` trailing bytes; handles multiple loadable segments in order. | -0.0 |
| D2 | Correct copy and zero-fill, but a minor issue: does not handle multiple segments robustly, or assumes zeroed memory instead of explicitly zero-filling (works only if RAM starts zeroed). | -1.0 |
| D3 | Loads a valid ELF but silently mishandles `p_memsz > p_filesz` (no zero-fill, or `.bss` left as garbage). | -2.0 |
| D4 | Copies `p_memsz` bytes from the file (reads past on-disk segment data, corrupting memory), OR copies to `p_offset`/`p_paddr` instead of `p_vaddr`. | -2.5 |
| D5 | Segment data not copied into memory correctly (wrong source, wrong destination, or not at all). | -3.0 |

**Claim: D1, 3.0/3.0.** Each segment's source size, memory size, file bounds,
and RAM destination are validated at `src/elf/elf_loader.cpp:164-178`. All
segments are validated before mutation, then applied in program-table order at
`src/elf/elf_loader.cpp:197-221`. That loop copies exactly `p_filesz` bytes from
`p_offset` to `p_vaddr` and explicitly zero-fills the remainder through
`p_memsz`. Two-segment copying and nonzero-to-zero BSS construction are tested
at `tests/elf_tests.cpp:108-125`.

## Category E — Entry Point (1.0 pts)

Sets the program counter to `e_entry` after loading.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| E1 | PC initialized to `e_entry` from the ELF header after all segments are loaded. | -0.0 |
| E2 | Entry point obtained but applied at the wrong time (e.g., before loading) or to the wrong register/field. | -0.5 |
| E3 | Entry point not set, OR hardcoded to a fixed address instead of `e_entry`. | -1.0 |

**Claim: E1, 1.0/1.0.** Only after all segments are loaded, the loader assigns
the parsed `e_entry` to every configured HART through the PC API at
`src/elf/elf_loader.cpp:223-227`. Two-HART PC initialization is tested at
`tests/elf_tests.cpp:113-117`, while malformed-input tests confirm the PC is not
changed on failure at `tests/elf_tests.cpp:158-172`.

## Category F — Robustness and Endianness (1.0 pts)

Multi-byte fields are treated as little-endian; the loader fails safely on
malformed input rather than crashing.

| Step | Criterion | Deduction |
| --- | --- | ---: |
| F1 | All multi-byte header/PH fields interpreted little-endian; malformed or non-conforming files are rejected with a clear error, no crash or out-of-bounds access. | -0.0 |
| F2 | Little-endian handling correct, but bounds/error handling is weak (e.g., a segment whose `p_vaddr + p_memsz` exceeds RAM is not caught). | -0.5 |
| F3 | Endianness assumed from the host without translation (works only on little-endian hosts), OR malformed input causes a crash/undefined behavior. | -1.0 |

**Claim: F1, 1.0/1.0.** Host-independent little-endian decoding avoids
unaligned casts at `src/elf/elf_loader.cpp:64-80`. File-size and read failures
are handled at `src/elf/elf_loader.cpp:82-105`; table, segment-source, integer,
and RAM-destination bounds are checked at `src/elf/elf_loader.cpp:164-195`.
Malformed headers, truncated files, invalid tables, invalid segment sizes,
out-of-file data, out-of-RAM destinations, and failure atomicity are tested at
`tests/elf_tests.cpp:126-172`.

## Score Summary

| Category | Max | Earned |
| --- | ---: | ---: |
| A — Build and Structure | 0.5 | 0.5 |
| B — ELF Header Parsing | 2.5 | 2.5 |
| C — Program Header Parsing | 2.0 | 2.0 |
| D — Segment Loading & Zero-Fill | 3.0 | 3.0 |
| E — Entry Point | 1.0 | 1.0 |
| F — Robustness & Endianness | 1.0 | 1.0 |
| **Total** | **10.0** | **10.0** |

## Verification

The ELF test and all five existing regression suites compile under C++23 with
`-Wall`, `-Wextra`, `-Wpedantic`, `-Wconversion`, `-Wshadow`, and `-Werror`.
All six suites pass locally.
