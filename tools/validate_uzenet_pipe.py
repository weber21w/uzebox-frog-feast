#!/usr/bin/env python3
"""Exercise the real FrogFeast UART v4 policy and shared portable codec."""
import os
import re
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = Path(os.environ.get("UZENET_FIRMWARE", ROOT / "vendor/uzenet"))


def main():
    with tempfile.TemporaryDirectory(prefix="frog-uzenet-") as temp:
        td = Path(temp)
        (td / "avr").mkdir()
        (td / "avr/io.h").write_text('''#include <stdint.h>
extern uint8_t UCSR0B,UCSR0A,UBRR0H,UBRR0L,UCSR0C,PORTD,DDRD,SREG;
#define U2X0 1
#define UCSZ01 2
#define UCSZ00 1
#define RXEN0 4
#define TXEN0 3
#define PD3 3
#define _BV(x) (1u<<(x))
''')
        (td / "avr/interrupt.h").write_text('#define cli() do {} while(0)\n')
        (td / "avr/pgmspace.h").write_text('#define PROGMEM\n#define memcpy_P memcpy\n')
        (td / "uzebox.h").write_text('#include <stdint.h>\nuint16_t GetVsyncCounter(void);\nvoid WaitVsync(int n);\nvoid SetSpriteVisibility(int visible);\n')
        (td / "network_compat.h").write_text('#define FF_NET_COMPAT_BYTES 1,2,3,4\n')
        # Use the cartridge's actual SNES bit assignments in the host kernel stub.
        defines = (ROOT / "vendor/kernel/defines.h").read_text()
        buttons = dict(re.findall(r"#define\s+(BTN_\w+)\s+(\d+)", defines.split("#elif JOYSTICK == TYPE_NES")[0]))
        with (td / "uzebox.h").open('a') as header:
            header.write(''.join(f'#define {key} {value}\n' for key, value in buttons.items()))
        exe = td / "test"
        for blank in (0,1):
            subprocess.run([os.environ.get("HOST_CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
                            "-DWITH_UZENET=1", f"-DFF_ROLLBACK_BLANK={blank}", f"-I{td}", f"-I{ROOT / 'net'}",
                            f"-I{FIRMWARE / 'client'}", f"-I{FIRMWARE / 'include'}",
                            str(ROOT / "tools/test_uzenet.c"), str(FIRMWARE / "client/un_minimal.c"),
                            str(FIRMWARE / "src/un_wire.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)



if __name__ == "__main__":
    main()
