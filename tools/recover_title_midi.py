#!/usr/bin/env python3
"""Recover a MIDI Type-0 container from FrogFeast's surviving midiconv stream.

The old FrogFeast source identifies this stream as "aetitle.mid -f60".  midiconv
stores standard MIDI track bytes after converting their absolute timing into
Uzebox ticks, so wrapping those bytes in a Type-0 SMF with PPQ=60 produces a
loss-minimal, build-ready source: with midiconv -f 60 its event ticks are
already in the target scale.
"""
from __future__ import annotations
import argparse
import re
import struct
from pathlib import Path


def extract_stream(path: Path) -> bytes:
    text = path.read_text(encoding="utf-8")
    try:
        body = text[text.index("{") + 1:text.rindex("}")]
    except ValueError as exc:
        raise SystemExit(f"could not find C initializer in {path}") from exc
    vals = [int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{1,2})", body)]
    if not vals:
        raise SystemExit(f"no hex bytes found in {path}")
    return bytes(vals)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("input", type=Path, help="surviving raw midiconv .inc")
    ap.add_argument("output", type=Path, help="recovered MIDI Type-0 file")
    ap.add_argument("--ppq", type=int, default=60,
                    help="ticks per quarter note (default: 60, for -f 60 round-trip)")
    args = ap.parse_args()
    if not 1 <= args.ppq <= 0x7FFF:
        raise SystemExit("PPQ must be in 1..32767")

    raw_track = extract_stream(args.input)
    if raw_track[-4:] != b"\x00\xff\x2f\x00" and b"\xff\x2f\x00" not in raw_track[-8:]:
        raise SystemExit("input does not appear to end in a MIDI end-of-track event")

    # One converted tick is one 60 Hz frame.  A 60 BPM tempo with PPQ=60
    # makes that timing explicit to normal MIDI players.  midiconv consumes the
    # tempo for scaling but does not emit it, so -f 60 still maps these ticks 1:1.
    tempo_60_bpm = b"\x00\xff\x51\x03\x0f\x42\x40"
    track = tempo_60_bpm + raw_track
    header = b"MThd" + struct.pack(">IHHH", 6, 0, 1, args.ppq)
    smf = header + b"MTrk" + struct.pack(">I", len(track)) + track
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(smf)
    print(f"wrote {args.output} ({len(smf)} bytes, Type 0, PPQ {args.ppq})")


if __name__ == "__main__":
    main()
