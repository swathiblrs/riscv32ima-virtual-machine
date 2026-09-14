# Part I rubric self-assessment

Student: Swathi Bangalore Satish

NetID: sbangal1

Date: September 14, 2026

This file maps the Part I requirements available in the assignment text to the
submitted implementation. The Canvas rubric's point-value table was not
included in the supplied assignment text, so no point totals are invented here.
Before Canvas submission, copy the official point columns into this file and
assign scores that match the evidence below.

| Requirement | Assessment | Code evidence |
| --- | --- | --- |
| C++23, multiple files, standard library only | Complete | `CMakeLists.txt:1-43`; `include/`; `src/` |
| Command-line switches and defaults | Complete | `include/config/config.hpp:17-54`; `src/config/config.cpp:84-126` |
| Configuration files and precedence | Complete | `src/config/config.cpp:153-197`; `tests/config_tests.cpp:29-82` |
| Physical RAM allocation and bounds | Complete | `src/machine/machine.cpp:97-133`; `src/machine/cache.cpp:126-131` |
| Per-HART registers, x0, PC, stack pointer, and CSRs | Complete foundation | `src/machine/machine.cpp:19-95`; `tests/machine_tests.cpp:10-35` |
| HART parking and restart states | Complete foundation | `include/machine/machine.hpp:30-38`; `src/machine/machine.cpp:90-93` |
| Sign extension without loops or conditionals | Complete | `include/machine/machine.hpp:40-45`; `tests/machine_tests.cpp:43-45` |
| Per-HART branch predictor | Complete foundation | `src/machine/branch_predictor.cpp:8-42`; `src/machine/machine.cpp:19-27` |
| SATP, SV32, TLB, and SFENCE.VMA | Complete foundation | `src/machine/mmu.cpp:18-114`; `tests/mmu_tests.cpp:20-31` |
| Double-buffered pipeline register | Complete foundation | `include/pipeline/pipeline.hpp:25-37`; `tests/pipeline_tests.cpp:20-28` |
| Five threaded stages, two-phase barrier, and dormant fetch | Complete foundation | `src/pipeline/pipeline.cpp:10-58`; `tests/pipeline_tests.cpp:45-55` |
| L1/L2/L3 caches, MESI, and atomic reservations | Complete foundation | `src/machine/cache.cpp:12-241`; `tests/cache_tests.cpp:9-40` |

## Testing evidence

The configuration, machine, MMU, cache, branch predictor, and pipeline tests compile
under C++23 with all configured warnings promoted to errors. See the five test
targets registered in `CMakeLists.txt`.

## Honest limitations

Instruction semantics will connect to these Part I foundations in Parts II
through VII. Exact point values must still be copied from the Canvas rubric;
the supplied assignment text did not contain its scoring columns.
