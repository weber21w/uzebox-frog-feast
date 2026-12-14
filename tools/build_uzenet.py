#!/usr/bin/env python3
"""Generate compatibility ID and a cycle-neutral PA7 version of the mixer.

No shared kernel files are modified. A received byte releases PA7 instead of
executing the stock two-cycle delay. Foreground alone reasserts readiness.
"""
import argparse
import hashlib
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def write_changed(path, text):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def generate(kernel, output, settings):
    output.mkdir(parents=True, exist_ok=True)
    core = (kernel / "uzeboxSoundEngineCore.s").read_text()
    for name in ("soundMixerInline.s", "soundMixerVsync.s"):
        mixer = (kernel / name).read_text()
        start = mixer.index("uart2_rx_in:")
        end = mixer.index("uart2_tx_check:", start)
        rx = mixer[start:end]
        old = "rjmp  ."
        assert rx.count(old) == 1, "Kernel UART2 timing changed; review PA7 hook"
        mixer = mixer[:start] + rx.replace(old, "cbi   _SFR_IO_ADDR(DDRA),7") + mixer[end:]
        if name == "soundMixerInline.s":
            # The inline mixer leaves the mixed sample in r1. Its stock UART2
            # TX address calculation nevertheless assumes r1==0, reading a
            # random SRAM page whenever audio is playing. Use the six-cycle
            # address calculation already present in the VSync mixer instead.
            start = mixer.index("uart2_tx_check:")
            end = mixer.index("\n\tlds   r0,", start)
            pointer = mixer[start:end]
            if "adc   ZH,    r1" not in pointer:
                # Newer kernels already carry the fix. Accept only the known
                # six-cycle sequence; keep rejecting unexpected timing changes.
                instructions = [re.sub(r"\s+", "", line.split(";")[0])
                                for line in pointer.splitlines()[1:]]
                assert [line for line in instructions if line] == [
                    "ldsr18,uart_tx_tail", "movZL,r18", "ldiZH,0",
                    "subiZL,lo8(-(uart_tx_buf))",
                    "sbciZH,hi8(-(uart_tx_buf))"], "Kernel UART2 TX timing changed"
            mixer = mixer[:start] + '''uart2_tx_check: ; 5 cycles at entry
    lds   r18,   uart_tx_tail       ; 7
    mov   ZL,    r18               ; 8
    clr   ZH                      ; 9
    subi  ZL,    lo8(-(uart_tx_buf)); 10
    sbci  ZH,    hi8(-(uart_tx_buf)); 11
''' + mixer[end:]
        core = core.replace(f'#include "{name}"', mixer)
    write_changed(output / "network_sound.s", core)
    digest = hashlib.sha256(b"FrogFeast UART v4 SPI rollback 1\0")
    digest.update(core.replace("\r\n", "\n").encode())
    sources = list(ROOT.glob("*.c")) + list(ROOT.glob("*.h"))
    for folder in ("net", "input", "data"):
        sources.extend(p for p in (ROOT / folder).rglob("*")
                       if p.suffix in (".c", ".h", ".inc"))
    sources.sort()
    for path in sources:
        digest.update(path.relative_to(ROOT).as_posix().encode() + b"\0")
        digest.update(path.read_bytes().replace(b"\r\n", b"\n"))
    # The same ROM built in another checkout must still find its opponent.
    digest.update(re.sub(r'-DMIXER_WAVES=\S+', '', settings).encode())
    write_changed(output / "network_compat.h", "#define FF_NET_COMPAT_BYTES " +
                  ",".join(map(str, digest.digest()[:4])) + "\n")
    write_changed(output / ".frogfeast-network-config", digest.hexdigest()+"\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kernel", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--settings", default="")
    args = parser.parse_args()
    generate(args.kernel, args.output, args.settings)
