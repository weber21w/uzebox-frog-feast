#!/usr/bin/env python3
"""Package and verify one padded UZE with an embedded build manifest."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

HEADER = 512
LIMIT = 61440
PAYLOAD_OFFSET = HEADER + LIMIT


def verify(path):
    blob = Path(path).read_bytes()
    if len(blob) < PAYLOAD_OFFSET or blob[:6] != b"UZEBOX":
        raise ValueError("Missing UZE header or padded program area")
    size = struct.unpack_from("<I", blob, 8)[0]
    length = struct.unpack_from("<I", blob, 0x195)[0]
    if not 0 < size <= LIMIT or not length or len(blob) != PAYLOAD_OFFSET + length:
        raise ValueError("Invalid program/dependency length")
    program = blob[HEADER:HEADER + size]
    if zlib.crc32(program) != struct.unpack_from("<I", blob, 0x14E)[0]:
        raise ValueError("Program CRC mismatch")
    if blob[HEADER + size:PAYLOAD_OFFSET] != b"\xff" * (LIMIT - size):
        raise ValueError("Invalid program padding")
    manifest = json.loads(blob[PAYLOAD_OFFSET:])
    if manifest["format"] != "frogfeast-build-v1" or manifest["program_bytes"] != size:
        raise ValueError("Invalid embedded build manifest")
    if manifest["program_sha256"] != hashlib.sha256(program).hexdigest():
        raise ValueError("Embedded program digest mismatch")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--packrom", required=True, type=Path)
    parser.add_argument("--hex", required=True, type=Path)
    parser.add_argument("--info", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    packrom = args.packrom.resolve()
    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="frog-package-", dir=output.parent) as folder:
        folder = Path(folder)
        base = folder / "program.uze"
        # Read packrom's canonical program image before constructing its manifest.
        subprocess.run([str(packrom), str(args.hex.resolve()), str(base),
                        str(args.info.resolve())], check=True)
        blob = base.read_bytes()
        size = struct.unpack_from("<I", blob, 8)[0]
        if not 0 < size <= LIMIT or len(blob) != HEADER + size:
            raise ValueError("Unexpected base ROM size")
        payload = folder / "build.json"
        payload.write_text(json.dumps({
            "format": "frogfeast-build-v1",
            "game": "Frog Feast",
            "program_bytes": size,
            "program_sha256": hashlib.sha256(blob[HEADER:]).hexdigest(),
            "assets": "Graphics, music and sounds are compiled into the program.",
            "runtime_files": ["FRGFEAST.uze"],
        }, sort_keys=True, indent=2) + "\n")
        properties = folder / "gameinfo.properties"
        properties.write_text(args.info.read_text().rstrip() +
                              "\ndependency=" + str(payload) + "\n")
        packaged = folder / "FRGFEAST.uze"
        subprocess.run([str(packrom), str(args.hex.resolve()), str(packaged),
                        str(properties)], check=True)
        verify(packaged)
        packaged.replace(output)
    print(f"Verified single-file release: {output.name} ({output.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
