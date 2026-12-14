# FrogFeast pass 9 RAM optimization

Pass 9 assumes the Uzebox kernel has the fixed 15-slot patch command table, with
dummy handlers in disabled optional command positions.  The FrogFeast Makefile
therefore compiles the normal `../../../kernel/uzeboxSoundEngine.c` directly; the
pass-8 project-local shadow generator has been removed.

## Unconditional static SRAM savings

Relative to pass 8 at the same `RAM_TILES_COUNT`:

- Fly state encoding: -4 bytes.  `Fly.State` carried only ACTIVE and FACING.
  Rebirth delays are 1..159, so timer value 160 encodes a live right-facing fly,
  0 encodes live left-facing, and 255 encodes inactive.
- Fade index: -1 byte.  The seven palette transitions are emitted at their
  exact timer thresholds.  Renderer dark-bank selection is derived from the
  pre-decrement timer, and pause final-shade selection from its post-decrement
  timer state.  This intentionally does not inspect DDRC, because the kernel
  asynchronous FadeIn passes through some of the same DAC masks.
- Demo state: -1 byte.  TimeSub only needs values 0..59, so its two unused high
  bits now encode demo-running and abort/quit state.

Total: 6 bytes static SRAM at the same RAM tile count.

## RAM tile floor

High-score temporary storage no longer occupies the final RAM tile.  After
gameplay ends, two Frog structs are reused for the 32-byte EEPROM block /
30-byte scrolling-row restore, and the four compact Fly structs (4 x 3 bytes)
form the 12-byte high-score line buffer.  The title blink timer is explicitly
preserved across this scratch use.

The structural GUI minimum is therefore 37 RAM tiles: tile 0 is the high-score
background and tiles 1..36 are its complete digit/letter font.

Mode 3 uses 64 bytes of pixel RAM plus 3 bytes of restore metadata for every
RAM tile, so:

- 39 -> 38 tiles saves 67 bytes static SRAM.
- 39 -> 37 tiles saves 134 bytes static SRAM.

The default remains 39 until `make ram-profile` demonstrates the gameplay
compositor peak is low enough.  Convenience targets `make ram38` and
`make ram37` are provided for testing.

## Validation and expected size

`make validate-optimization` checks the timer/fade thresholds, packed demo state,
fly state encoding, graphics equivalence, and the 37-tile structural bound.
Host C syntax checks also pass with both 39- and 37-tile definitions.

Based on the previously measured 3810-byte build and the deterministic state
reductions through passes 6-9, the 39-tile build is expected to be around 3755
bytes of reported static data.  The AVR link remains authoritative because
kernel/toolchain details can shift the exact figure.
