# FrogFeast pass 12: vertical mouse menu navigation

Pass 12 keeps pass 11's hardware-tested UzeVBP controller/mouse clock timing and
changes only how a detected mouse is translated while the game is in a GUI.

## Gameplay

Gameplay is unchanged:

- horizontal motion -> `BTN_LEFT` / `BTN_RIGHT`;
- LMB -> `BTN_B` -> lick;
- RMB -> `BTN_A` -> jump;
- vertical motion is ignored.

This is also the word sent through UzeNet. Mouse Y can therefore never alter the
networked simulation.

## GUI translation

`FFInput_ReadUI()` uses the same already-polled mouse packet but translates both
7-bit sign/magnitude axes:

- X negative/positive -> LEFT/RIGHT;
- Y negative/positive -> UP/DOWN;
- LMB -> B;
- RMB -> A.

`UpdatePads()` selects this mapping only while `GF_IN_GUI` is set. Ordinary SNES
joypads are returned unchanged by both input functions.

The existing `MOUSE_DEADZONE` applies independently to X and Y in GUI mode.

## Screen behavior

- Title: Y up/down selects the previous/next item; RMB confirms. X is ignored by
  title selection logic.
- UzeNet lobby and other GUI code can consume normal D-pad semantics from the
  translated mouse word.
- High-score initials: X left/right changes character position, Y up/down cycles
  the selected letter, RMB advances/finishes, and LMB remains a convenient
  forward-cycle fallback.

No additional persistent SRAM is introduced. The change reuses the same
`joypad*_status_lo/hi` words filled by the pass-11 UzeVBP-timed reader.
