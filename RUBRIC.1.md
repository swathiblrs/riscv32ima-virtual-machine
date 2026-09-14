# Part I rubric self-assessment

Student: Swathi BS

Date: September 14, 2026

This file maps the Part I requirements available in the assignment text to the
submitted implementation. The Canvas rubric's point-value table was not
included in the supplied assignment text, so no point totals are invented here.
Before Canvas submission, copy the official point columns into this file and
assign scores that match the evidence below.

| Requirement | Assessment | Code evidence |
| --- | --- | --- |
| C++23, multiple files, standard library only | Complete | `CMakeLists.txt`; `include/`; `src/` |
| Command-line switches and defaults | Complete | `include/config/config.hpp`; `src/config/config.cpp` |
| Configuration files and precedence | Complete | `src/config/config.cpp`; `tests/config_tests.cpp` |
| Physical RAM allocation and bounds | Complete | `include/machine/machine.hpp`; `src/machine/machine.cpp`; `src/machine/cache.cpp` |
| Per-HART registers, x0, PC, and CSRs | Complete foundation | `include/machine/machine.hpp`; `src/machine/machine.cpp` |
| HART parking and restart states | Complete foundation | `include/machine/machine.hpp`; `src/machine/machine.cpp` |
| Sign extension without loops or conditionals | Complete | `include/machine/machine.hpp`; `tests/machine_tests.cpp` |
| Branch predictor | Complete foundation | `include/machine/branch_predictor.hpp`; `src/machine/branch_predictor.cpp` |
| SATP, SV32, TLB, and SFENCE.VMA | Complete foundation | `include/machine/mmu.hpp`; `src/machine/mmu.cpp`; `tests/mmu_tests.cpp` |
| Double-buffered pipeline register | Complete foundation | `include/pipeline/pipeline.hpp`; `tests/pipeline_tests.cpp` |
| Five threaded stages and two-phase barrier | Complete foundation | `src/pipeline/pipeline.cpp`; `tests/pipeline_tests.cpp` |
| L1/L2/L3 caches and MESI coherency | Complete foundation | `include/machine/cache.hpp`; `src/machine/cache.cpp`; `tests/cache_tests.cpp` |

## Testing evidence

The configuration, machine, MMU, cache, branch predictor, and pipeline tests compile
under C++23 with all configured warnings promoted to errors. See the five test
targets registered in `CMakeLists.txt`.

## Honest limitations

Instruction semantics will connect to these Part I foundations in Parts II
through VII. Exact point values and line references must be copied from Canvas
after the submitted source is frozen.
