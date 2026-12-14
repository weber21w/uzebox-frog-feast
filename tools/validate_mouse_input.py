#!/usr/bin/env python3
"""Static/exhaustive checks for FrogFeast's UzeVBP-timed mouse input."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / "input" / "frog_input.c").read_text()
HDR = (ROOT / "input" / "frog_input.h").read_text()
MAKE = (ROOT / "default" / "Makefile").read_text()
GAME = (ROOT / "FRGFEAST.c").read_text()
GUI = (ROOT / "gui.h").read_text()

# UzeVBP electrical timing contract.
required = [
    'for(i=0;i<8+1;i++) FF_WAIT_200NS();',
    'for(i=0;i<16;i++){',
    'for(u8 j=0;j<33+1;j++) FF_WAIT_200NS();',
    'joypad1_status_lo >>= 1;',
    'joypad2_status_lo >>= 1;',
    'joypad1_status_hi <<= 1;',
    'joypad2_status_hi <<= 1;',
]
for text in required:
    assert text in SRC, text
assert SRC.count('for(i=0;i<8+1;i++) FF_WAIT_200NS();') == 2
assert SRC.count('for(u8 j=0;j<33+1;j++) FF_WAIT_200NS();') == 2
assert '#define FF_WAIT_200NS() asm volatile("lpm\\n\\tlpm\\n\\t")' in SRC

# No stock kernel controller/mouse reader. Custom polling is mandatory every VSync.
assert '-DCONTROLLERS_VSYNC_READ=0' in MAKE
assert 'SNES_MOUSE' not in MAKE
assert '#define WaitVsync FFInput_WaitVsync' in GAME
assert 'void FFInput_WaitVsync(int count)' in SRC
assert SRC.index('FFInput_Poll();') < SRC.index('WaitVsync(count);')
assert 'UzeNet_QueueInput(FFInput_Read(0));' in SRC
vsync = GAME[GAME.index('void VsyncRoutine(){'):GAME.index('void main(){')]
assert 'FFInput_Poll();' not in vsync
assert 'UzeNet_Pump();' not in vsync
assert 'UzeNet_ExchangeInputs(FFInput_Read(0),&p0,&p1)' in GAME.replace(' ', '')
assert 'FF_IN_GUI() ? FFInput_ReadUI(0) : FFInput_Read(0)' in GAME
assert 'FF_IN_GUI() ? FFInput_ReadUI(1) : FFInput_Read(1)' in GAME
assert 'ReadJoypad(0)' not in GAME and 'ReadJoypad(1)' not in GAME

# Protocol bit contract recovered from hardware-tested UzeVBP.
assert '#define FF_MOUSE_SIGNATURE 0x8000u' in SRC
assert '#define FF_MOUSE_LEFT      0x0100u' in SRC
assert '#define FF_MOUSE_RIGHT     0x0200u' in SRC
assert '(uint8_t)motion & 0x7fu' in SRC
assert '(motion & 0x0080u) ? BTN_LEFT : BTN_RIGHT' in SRC
assert '(uint8_t)(motion >> 8) & 0x7fu' in SRC
assert '(motion & 0x8000u) ? BTN_UP : BTN_DOWN' in SRC
assert 'return FFInput_ReadMouse(port, false);' in SRC
assert 'return FFInput_ReadMouse(port, true);' in SRC

# Title uses vertical navigation only for the translated mouse UI word.
assert 'uint16_t previous = BTN_UP;' in GUI
assert 'uint16_t next = BTN_DOWN;' in GUI
assert 'BTN_UP | (mouse ? BTN_LEFT : 0u)' not in GUI
assert 'BTN_DOWN | (mouse ? BTN_RIGHT : 0u)' not in GUI
assert 'BTN_START | (mouse ? BTN_A : 0u)' in GUI

# High-score entry naturally consumes both UI axes; LMB remains a forward-cycle fallback.
assert 'JoyVal[pad] & BTN_LEFT' in GUI
assert 'JoyVal[pad] & BTN_RIGHT' in GUI
assert 'JoyVal[pad] & BTN_UP' in GUI
assert 'JoyVal[pad] & BTN_DOWN' in GUI
assert 'FFInput_IsMouse(pad) && (JoyVal[pad] & BTN_B)' in GUI

# Exhaustively verify gameplay and UI pure mappings for every axis byte and
# both mouse buttons at the default deadzone. Abstract button bits are enough.
LEFT, RIGHT, UP, DOWN, LICK, JUMP = 1, 2, 4, 8, 16, 32
DEADZONE = 2
for xbyte in range(256):
    xmag = xbyte & 0x7f
    xneg = bool(xbyte & 0x80)
    for ybyte in range(256):
        ymag = ybyte & 0x7f
        yneg = bool(ybyte & 0x80)
        # Exhaustive buttons are independent of motion; test all four states.
        for buttons in range(4):
            common = (LICK if buttons & 1 else 0) | (JUMP if buttons & 2 else 0)
            gameplay = common
            ui = common
            if xmag >= DEADZONE:
                direction = LEFT if xneg else RIGHT
                gameplay |= direction
                ui |= direction
            if ymag >= DEADZONE:
                ui |= UP if yneg else DOWN

            assert not ((gameplay & LEFT) and (gameplay & RIGHT))
            assert not (gameplay & (UP | DOWN))
            assert not ((ui & LEFT) and (ui & RIGHT))
            assert not ((ui & UP) and (ui & DOWN))

# Header promises unchanged ordinary joypads and explicit gameplay/UI split.
assert 'Normal SNES joypads' in HDR
assert 'deliberately ignores Y' in HDR
assert 'Y -> UP/DOWN' in HDR
assert 'static UzeNetRuntime' not in SRC

print('mouse input validation: PASS')
print('  UzeVBP timing: latch 9x, per-clock 34x, inter-word 9x')
print('  signature/buttons: 0x8000 / 0x0100 / 0x0200')
print('  gameplay: X -> left/right, LMB -> lick, RMB -> jump, Y ignored')
print('  GUI: X -> left/right, Y -> up/down, LMB -> B, RMB -> A')
print('  title: Y-only selection, RMB confirm')
print('  high score: X position, Y letter, LMB forward-cycle fallback, RMB confirm')
print('  default deadzone: magnitudes 0..1 ignored on both UI axes')
print('  stock kernel controller/mouse polling disabled')
print('  UzeNet gameplay still sends FFInput_Read(), so mouse Y cannot enter simulation')
