#!/usr/bin/env python3
"""Verify the shipped program and rejection of damaged single-file packages."""
from pathlib import Path
import subprocess
import tempfile
from package_rom import HEADER, PAYLOAD_OFFSET, verify

root = Path(__file__).resolve().parents[1]
rom = root / "default/FRGFEAST.uze"
manifest = verify(rom)
blob = rom.read_bytes()
with tempfile.TemporaryDirectory(prefix="frog-package-check-") as folder:
    folder = Path(folder)
    binary = folder / "program.bin"
    subprocess.run(["avr-objcopy", "-O", "binary", "-R", ".eeprom",
                    str(root / "default/FRGFEAST.elf"), str(binary)], check=True)
    assert blob[HEADER:HEADER + manifest["program_bytes"]] == binary.read_bytes(), "Stale UZE"
    mutations = [blob[:-1], blob + b"extra"]
    for position in (HEADER, PAYLOAD_OFFSET - 1):
        damaged = bytearray(blob)
        damaged[position] ^= 1
        mutations.append(damaged)
    for index, damaged in enumerate(mutations):
        path = folder / f"damaged-{index}.uze"
        path.write_bytes(damaged)
        try:
            verify(path)
        except (ValueError, KeyError):
            continue
        raise AssertionError(f"Accepted damaged package {index}")
print("Single-file package: PASS (ELF equality, CRC, padding, manifest, damaged/truncated files)")
