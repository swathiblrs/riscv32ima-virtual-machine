"""Check the official course ELF programs with their supported hart counts.

Usage: python3 tests/course_elf_tests.py build/isa tests/course_elf
pipeline_multihart requires at least two harts: its boot code waits for hart 1.
"""
import concurrent.futures
import json
import pathlib
import subprocess
import sys

binary = str(pathlib.Path(sys.argv[1]).resolve())
directory = pathlib.Path(sys.argv[2])
cases = []
base = {
    "amo": ("C", 0), "branch": ("B", 9), "hello": ("Hello, world!\n", 0),
    "illegal_instruction": ("", 1), "malloc": ("MALLOC PASS\n", 0),
    "mmu": ("MMU PASS\n", 0), "nothing": ("", 0), "page": ("PAGE PASS\n", 0),
    "smoke": ("A", 7), "symbols": ("SYMBOLS PASS\n", 0),
}
for name, (message, status) in base.items():
    for harts in (1, 2, 3):
        expected = "".join(character * harts for character in message)
        cases.append((name, harts, expected, status))
for harts in (1, 2, 3):
    expected = "MULTIHART SKIP (requires 2 HARTs)\n" if harts == 1 else "MULTIHART PASS\n"
    cases.append(("multihart", harts, expected, 0))
for stage in ("fetch", "decode", "execute", "memory", "writeback"):
    cases.append(("pipeline_" + stage, 1, "PIPELINE_" + stage.upper() + " PASS\n", 0))
for harts in (2, 3):
    cases.append(("pipeline_multihart", harts, "PIPELINE_MULTIHART PASS\n", 0))

def run(case):
    name, harts, expected, status = case
    args = [binary, "-i", str(directory / (name + ".elf")),
            "-harts", str(harts), "-hz", "1M", "-mmu", "on"]
    result = subprocess.run(args, stdin=subprocess.DEVNULL, capture_output=True, timeout=30)
    passed = result.returncode == status and result.stdout == expected.encode() and result.stderr == b""
    return dict(name=name, harts=harts, passed=passed, code=result.returncode,
                output=result.stdout.decode(errors="replace"),
                stderr=result.stderr.decode(errors="replace"), expected=expected, expected_code=status)

with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
    results = list(pool.map(run, cases))
for result in results:
    print(("PASS" if result["passed"] else "FAIL"), result["name"], result["harts"])
    if not result["passed"]:
        print(json.dumps(result))
print(f'{sum(result["passed"] for result in results)}/{len(results)} official ELF configurations passed')
if len(sys.argv) > 3:
    pathlib.Path(sys.argv[3]).write_text(json.dumps(results, indent=2))
sys.exit(0 if all(result["passed"] for result in results) else 1)
