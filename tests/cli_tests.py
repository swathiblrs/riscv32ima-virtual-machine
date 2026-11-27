"""Exercise the built executable with generated RV32 ELF programs."""
import pathlib
import struct
import subprocess
import sys
import tempfile

executable = str(pathlib.Path(sys.argv[1]).resolve())


def addi(rd, rs, immediate):
    return ((immediate & 0xfff) << 20) | (rs << 15) | (rd << 7) | 0x13


def elf(path, words):
    ident = b"\x7fELF" + bytes((1, 1, 1)) + bytes(9)
    header = struct.pack("<16sHHIIIIIHHHHHH", ident, 2, 243, 1, 0x1000,
                         52, 0, 0, 52, 32, 1, 0, 0, 0)
    payload = struct.pack("<" + "I" * len(words), *words)
    segment = struct.pack("<8I", 1, 0x1000, 0x1000, 0x1000,
                          len(payload), len(payload), 7, 0x1000)
    path.write_bytes((header + segment).ljust(0x1000, b"\0") + payload)


with tempfile.TemporaryDirectory() as directory:
    root = pathlib.Path(directory)
    image = root / "program.elf"
    elf(image, [addi(10, 0, 65), addi(17, 0, 16), 0x73,
                addi(10, 0, 7), addi(17, 0, 0), 0x73])
    arguments = [executable, "-i", str(image), "-harts", "1", "-hz", "1M"]
    result = subprocess.run(arguments, input=b"", capture_output=True, timeout=20)
    assert (result.returncode, result.stdout, result.stderr) == (7, b"A", b""), result
    output = root / "output.txt"
    result = subprocess.run(arguments + ["-o", str(output)], input=b"",
                            capture_output=True, timeout=20)
    assert result.returncode == 7 and result.stdout == b"" and result.stderr == b""
    assert output.read_bytes() == b"A"

    # Every booting hart reads its ID, prints a letter, and parks itself.
    elf(image, [0xf1402573, addi(10, 10, 65), addi(17, 0, 16), 0x73,
                addi(17, 0, 33), 0x73])
    result = subprocess.run([executable, "-i", str(image), "-harts", "3", "-hz", "1M"],
                            input=b"", capture_output=True, timeout=20)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"ABC", b""), result

    elf(image, [addi(17, 0, 17), 0x73, addi(17, 0, 16), 0x73,
                addi(10, 0, 0), addi(17, 0, 0), 0x73])
    result = subprocess.run(arguments, input=b"Z", capture_output=True, timeout=20)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"Z", b""), result
    # EOF must return -1 promptly, whose low byte putchar renders as 0xff.
    result = subprocess.run(arguments, input=b"", capture_output=True, timeout=20)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"\xff", b""), result

    # Keep the pipe open without sending data. getchar must still return -1.
    with subprocess.Popen(arguments, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        try:
            assert process.wait(timeout=20) == 0
            assert process.stdout.read() == b"\xff" and process.stderr.read() == b""
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            raise

    elf(image, [0xffffffff])
    result = subprocess.run(arguments, input=b"", capture_output=True, timeout=20)
    assert (result.returncode, result.stdout, result.stderr) == (1, b"", b""), result

    # Shared boot image: hart 0 stops, hart 1 branches to an illegal word.
    elf(image, [0xf14022f3, 0x00029863, addi(17, 0, 33), 0x73,
                0x0000006f, 0xffffffff])
    result = subprocess.run([executable, "-i", str(image), "-harts", "2", "-hz", "1M"],
                            input=b"", capture_output=True, timeout=20)
    assert (result.returncode, result.stdout, result.stderr) == (1, b"", b""), result

print("PASS CLI ELF execution, exit status, output file, ordered multi-hart I/O, input, EOF and unavailable input")
