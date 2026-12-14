# FrogFeast pass 8: SRAM optimization

Pass 8 targets SRAM and stack headroom while keeping the default video capacity at
39 Mode 3 RAM tiles and 22 sprite descriptors.

## Deterministic static SRAM reductions

### Sound Track fields: -25 bytes

FrogFeast's live patch command streams use tremolo but no pitch-slide or patch-loop
commands. The build now enables `NO_PC_SLIDE=1` and `NO_PC_LOOP=1`.

The stock Uzebox sound engine incorrectly makes the tremolo entries in its patch
command dispatch table conditional on tremolo + slide + loop all being enabled.
`tools/build_sound_engine_shadow.py` therefore generates a project-local copy of
`uzeboxSoundEngine.c` from the installed kernel and changes only that dispatch
conditional. The global kernel tree is not modified.

With five channels, removing `slideStep` (2), `slideNote` (1), `slideSpeed` (1),
and `loopCount` (1) removes 5 bytes per Track, or 25 bytes total.

### Packed game flags: -7 bytes

Eight one-byte globals (`FlySide`, `Players`, `FlyCount`, two `Cheats` entries,
`InGui`, `MusicOn`, and `SoundsOn`) are represented by one `GameFlags` byte.
Fly count remains exactly the original 3/4 state.

### Score-name storage: -2 bytes

The two editable five-character player names no longer carry unused sixth-byte
NUL separators. `scorename` is 10 bytes instead of 12.

### Total reported static SRAM reduction

Pass 8 deterministically removes **34 bytes** of `.data + .bss` relative to pass 7.
This is before any optional RAM-tile-count reduction.

## Stack/headroom reduction

High-score-only temporary storage now lives in the final RAM tile while sprites
are hidden:

- 30-byte scrolling row restore buffer
- 33-byte high-score line buffer (only 12 bytes are actually used)
- 32-byte `EepromBlockStruct`

The buffers are overlaid so the worst nested high-score path removes roughly
**65 bytes of stack pressure**. `avr-size` does not include runtime stack usage,
so this improvement will not appear in its `Data:` number.

The high-score font uses at most RAM tiles 0..36 (or 1..36 on the display screen),
so tile 37 remains available as scratch even in a 38-tile build. A compile-time
check rejects `RAM_TILES_COUNT < 38`.

## Optional RAM-tile reduction

The default remains:

    RAM_TILES=39

Mode 3 allocates 64 bytes of pixel data plus a 3-byte restore-list entry for each
RAM tile, so each tile removed saves 67 bytes of static SRAM.

Build the profiler:

    make ram-profile

`debug_port1` reports the current Mode 3 `free_tile_index`; `debug_port2` reports
the highest value seen since boot. Exercise the title, 1P/2P gameplay, both frogs
jumping/tonguing, four flies, swimming/ripples, pause, game-over, and high-score
screens.

If the peak never exceeds 38, build and retest with:

    make clean && make RAM_TILES=38

That provides another **67 bytes** of static SRAM. If the 39-tile profile reaches
39, keep the default 39 tiles.

## Sprite capacity

`MAX_SPRITES` remains 22. That is the audited normal-game peak, so reducing it
would be a behavior trade rather than a free optimization. Sprite emission is now
capped at `MAX_SPRITES`, preventing extreme cheat rendering from writing beyond
the kernel sprite array.

## Validation

Run:

    make validate-optimization

Then perform the authoritative AVR build:

    make clean && make

The project-local sound-engine shadow is regenerated from the installed Uzebox
kernel during the build. If the expected stock dispatch condition is not found,
the generator fails rather than silently applying an uncertain patch.
