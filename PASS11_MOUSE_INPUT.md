# FrogFeast pass 11: UzeVBP-timed SNES mouse input

Pass 11 adds optional SNES/Hyperkin mouse control without enabling the kernel
`SNES_MOUSE` path. The custom reader is copied from the hardware-verified
UzeVBP timing sequence and replaces the stock kernel controller poll for both
ordinary pads and mice.

## Electrical timing

`CONTROLLERS_VSYNC_READ=0` is always enabled. `FFInput_Poll()` performs:

- latch high for 9 `Wait200ns` units;
- 16 ordinary controller clocks;
- 34 `Wait200ns` units after every rising clock edge;
- only when bit 15 (`0x8000`) identifies a mouse, another 9-unit delay and
  16 clocks for the extended motion word;
- the same 34-unit inter-clock delay for that word.

The delay primitive is the UzeVBP two-`lpm` implementation. No stock kernel
mouse read routine is used.

## Gameplay mapping

For a detected mouse:

- left mouse button (`0x0100`) -> `BTN_B` -> FrogFeast lick;
- right mouse button (`0x0200`) -> `BTN_A` -> FrogFeast jump;
- negative X delta -> `BTN_LEFT`;
- positive X delta -> `BTN_RIGHT`;
- Y delta is ignored completely.

The X byte keeps UzeVBP's 7-bit sign/magnitude interpretation. The default
`MOUSE_DEADZONE=2` ignores magnitudes 0 and 1; it can be changed on the make
command line without source edits.

Ordinary SNES joypads are returned unchanged. The mouse translation has no
persistent state and therefore adds no game-side static SRAM. It reuses the
kernel's existing `joypad*_status_lo/hi` words.

## UzeNet

The translated 16-bit local pad word is passed into the existing UzeNet input
relay exactly like a normal controller. The server and peer do not need to know
whether the local device is a mouse or joypad.

## Mouse-only UI

Y remains ignored in menus too. To make the game startable without swapping in
a joypad:

- title: X left/right selects previous/next item; RMB confirms;
- UzeNet lobby: LMB is the existing B/cancel action, RMB is A/retry;
- high-score initials: X moves the character position, LMB cycles the current
  character forward, RMB advances/finishes.

These UI aliases are enabled only when that port has the mouse signature, so
ordinary joypad UI behavior is unchanged.
