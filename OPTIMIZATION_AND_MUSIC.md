# FrogFeast optimization and music-source notes

## Baseline

The pre-existing ELF supplied in the original archive reported:

- `.text`: 58,616 bytes
- `.data`: 14 bytes
- `.bss`: 3,802 bytes

Those binaries predate the changes in this package and are not authoritative for the modified source.

## Recovered title MIDI

The surviving uncompressed midiconv stream is preserved at:

`data/sound/source/aetitle.midiconv-original.inc`

An older FrogFeast source copy identifies that stream as having been generated from `aetitle.mid` with `-f60`. The actual authoring MIDI was not present in the supplied project, so `data/sound/aetitle.mid` is a reconstruction from the surviving converted events, not a claim of byte-for-byte recovery of the lost authoring file.

The reconstruction is MIDI Type 0. Original authoring details discarded by midiconv cannot be reconstructed exactly.

Regenerate it explicitly with:

```sh
cd default
make recover-title-midi
```

## Music build pipeline

A normal build now has this dependency chain:

```text
data/sound/aetitle.mid
        |
        |  midiconv -f60 -vTitleSong
        v
data/sound/midiconv-output/titlesong.inc
        |
        |  mconvert data/sound/music-compress.cfg
        v
data/sound/music-compressed.inc
        |
        v
FRGFEAST.elf / FRGFEAST.uze
```

Useful targets:

```sh
cd default
make music
make clean && make
```

`MIDICONV`, `MCONVERT`, and `UZEBIN_DIR` can be overridden on the make command line.

The existing mconvert filter value is `255`; it already enables every filter bit implemented by the standard mconvert format. The generated `TitleSong` remains 1,035 bytes.

## Lossless graphics/data optimization

`tools/build_optimized_graphics.py` generates `data/graphics/optimized.inc` from the original includes. The source assets stay present and reproducible.

### Title graphics and maps

- `TitleTiles`: 170 -> 168 tiles by eliminating two exact duplicates.
  - old tile 118 == tile 19
  - old tile 147 == tile 31
  - saving: 128 bytes
- Maps use the kernel `DrawMapRLE()` format with `MAP_COMPRESSION=1`.
  - Title: 782 -> 477 bytes
  - Stage: 782 -> 607 bytes
  - High score: 32 -> 33 bytes
  - net map saving: 479 bytes

The generator round-trips every RLE map and verifies all title-tile remaps byte-for-byte.

### Frame descriptors

The original 76 descriptors are five bytes each: one sprite-flags byte plus four tile IDs, for 380 bytes total.

The flags are fully derivable from the frame number. The generator verifies the derived value against all 76 original flag bytes and emits only the four tile IDs:

- 380 -> 304 bytes
- saving: 76 bytes

No frame numbers are renumbered.

A sprite audit found all 90 sprite tiles to be unique. They therefore remain at their original indices. A tempting removal of tile 47 was rejected after a deeper state-transition audit showed that local frame 4 can occur for one render during a hop/landing transition with the blink offset active.

### Font data

The active character maps can request every letter, every digit, `!`, and `:`. The `*` glyph is unused. The space glyph is retained deliberately because space is part of the high-score name/data semantics, even though the current text renderer skips drawing spaces and high-score entry draws blank tiles directly. The generated font therefore drops only `*`:

- `compfont`: 320 -> 312 bytes
- `charlist`: 41 -> 40 bytes including terminator
- saving: 9 bytes

All requested glyph pixels remain byte-identical.

### Music patch table

The game only starts `TitleSong`; the stage-song patch entries are not referenced by the current build. The patch table is trimmed from 26 entries to 18 while preserving all existing SFX indices 0-9 and title-music indices 10-17.

- patch table saving: 8 entries x 9 bytes = 72 bytes
- title patch slot 13 remains as a placeholder because the recovered title sequence does not use it
- `TitleInstrument3` becomes unreferenced, allowing its 20-byte body to be removed by section GC

The stage patch bodies mostly shared constants with the title patches already, so no additional saving is claimed for them.

### Small constant/global trims

Output-preserving source trims include:

- `TongueFrames`: `uint16_t` -> `uint8_t`: 16 bytes saved
- `HopWave`: remove one unreachable trailing element: 1 byte
- `TongueLength`: retain only the eight reachable indices: 9 bytes
- active character maps: 9 bytes
- remove the 8-byte pause fade lookup and derive its two possible results directly
- remove unused `LastAction`: 2 bytes BSS plus its initialization code

The direct/GC-visible ROM-data reduction through the pre-AI passes is approximately **827 bytes** relative to the supplied baseline, before code-generation differences are counted.

## Code-size optimization

The source also contains size-oriented logic changes whose exact flash effect depends on the AVR-GCC version:

- `-mrelax` is enabled for compile/link.
- `DrawSpriteFrame()` uses a four-part loop instead of four manually unrolled copies and derives frame flags arithmetically.
- the generic RTL font API is specialized to FrogFeast's one font source; duplicated ROM/RAM print bodies are shared.
- the 16-bit PRNG expression is simplified while preserving every next state.
- `AIFlyInJumpRange()` is reduced to its actual fixed-width condition.
- several renderer/state expressions are folded without changing their value or PRNG-call count.

`-mcall-prologues` and LTO are deliberately not enabled by default in this pass; they should be measured with the actual AVR toolchain and hardware timing before adoption.

## Validation

Run:

```sh
cd default
make validate-optimization
```

The host-side validator currently proves/checks:

- all 65,536 PRNG states produce the same next state;
- pass-4 AI reaction/cooldown invariants remain intact;
- the simplified AI center-facing predicate matches every 8-bit X/facing case;
- the folded fly horizontal-motion branch matches all 524,288 X/facing/10-bit-random cases;
- all 5,401 timer values preserve displayed minutes/seconds, decrement transitions and ripple phase;
- title remaps and all DrawMapRLE streams round-trip exactly;
- the 640-byte pause menu reconstructs exactly from its 216-byte seed representation;
- all five removed sprite tiles reconstruct pixel-for-pixel from retained transformed tiles;
- all 68 reachable/directly-used metasprite frame numbers render pixel-identically from the 144-byte compact frame table;
- the active character maps are covered by the compact font, with the space glyph retained;
- the patch table has the intended 18 entries;
- reconstructed MIDI is Type 0 and the compressed title stream remains 1,035 bytes.

A final AVR link was not possible in this environment because the AVR-GCC/Uzebox toolchain is not installed here. Run `make clean && make` in the normal Uzebox checkout for the authoritative flash/RAM totals and `.uze`.

## AI bugfix + humanization pass

This pass keeps the AI state footprint unchanged while fixing several behavioral issues and making reactions less frame-perfect:

- `AIFliesInKillZone()` now checks the frog's current Y while falling.  The old `FROGY > KILLHEIGHT` expression was constant true, so every falling frog immediately acted as if no flies could still be caught.
- Tongue targeting is disabled while `Frogs[i].Wait` is nonzero.  This guarantees a release during the post-tongue cooldown so the edge-triggered tongue input can see a new press once the cooldown expires.
- The two PRNG calls already present in `AIJump()` are now used for tongue reaction timing instead of being discarded.  No extra PRNG calls or RAM are added; three of four reaction values lick immediately and one hesitates for a frame.
- `AIFlyInJumpRange()` uses a four-pixel opportunity window instead of a single exact X distance.  Existing `BlinkTime` supplies a one-in-four hesitation cadence, so the CPU is less pixel-perfect while being less likely to miss a good fly entirely.
- `AICenter()` now abandons repositioning for one worthwhile fly instead of requiring two simultaneous fly opportunities.
- The duplicated left/right centering logic is folded together.  Long reposition jumps now actually hold jump until `FROGY-34` in either direction; `JUMPQUIT` prevents the release from turning into an accidental double-jump.
- Swimming AI occasionally taps jump using the existing blink timer.  This exercises the same edge-triggered fast-swim mechanic available to a human instead of always swimming at the minimum cadence.

`make validate-optimization` checks the new AI invariants in addition to the earlier lossless asset/code checks.  The reaction selector produced from the retained two PRNG calls is exactly uniform over all 65,536 possible PRNG states.


## Pass 5: transformed sprites, compact live frames, RAM pause menu, timer

This pass adds another lossless graphics/data layer while retaining the pass-4 AI behavior.

### Sprite tiles and frame descriptors

Five 8x8 sprite tiles are exact transformed copies of earlier tiles:

- fly tile 42 is a vertical flip of 41;
- tiles 63, 69, 83 and 89 are horizontal flips of 62, 68, 82 and 88.

`SpriteTilesOpt` therefore contains 85 rather than 90 tiles, a 320-byte flash-data reduction. The alternate fly frame is rendered from tile 41 with `SPRITE_FLIP_Y`; transformed frame-only aliases carry a one-bit horizontal-flip marker in the compact frame descriptor.

The live right-facing frog frames are exact horizontal metasprite mirrors of their left-facing equivalents. The same is true for tongue frames 68-71 versus 64-67. Local frog frames 9 and 11 are unreachable; local frames 4 and 13 remain retained because state transitions can expose them transiently. The generated descriptor table stores only:

- 14 live left-facing frames for each of the two frog graphic banks;
- four left-facing tongue frames;
- four water-ripple frames.

That is 36 x 4 = 144 descriptor bytes, down from 304 bytes in pass 4 and 380 bytes in the original. The validator reconstructs and pixel-compares all 68 reachable/directly-used frame numbers against the original sprite table and descriptors.

### Pause menu tiles moved to RAM

The stage flash tile table originally includes 189 stage tiles, 10 number tiles and 10 pause-menu tiles. The stage map needs every one of the 189 stage tiles and the HUD needs all ten number tiles, but the pause menu is only present while the game is paused. The build now emits `StageTilesOpt` with 199 flash tiles and creates menu tiles 13-22 in otherwise-unused RAM-tile slots after the pause font is ramified.

The ten 64-byte menu tiles are reconstructed exactly from 216 bytes of seeds:

- raw tiles 0, 2 and 4;
- horizontal mirrors for tiles 1 and 3, including tile 3's three asymmetric outline pixels;
- one repeated edge row for tiles 6/7;
- row colors for tiles 8/9;
- solid tile 5 derived from its fill value.

This replaces 640 bytes of flash menu pixels with 216 bytes of seeds, a 424-byte data reduction. The generator reconstructs all 640 bytes and compares them with `menutiles.inc` before writing `optimized.inc`.

### Timer and fly state

The 5,400-frame game timer is represented as `TimeSeconds` (90..0) plus a 0..59 subframe instead of one 16-bit frame counter. This preserves every timer state exactly while removing the 16-bit `/60` and `%60` work from the score renderer. The water-ripple phase remains identical because 60 is divisible by four. The validator checks all 5,401 timer values, the decrement transition and display values.

`Fly.RebirthTimer` is now `uint8_t`; every assignment is in the range 0..159. With four flies this saves four bytes of SRAM and uses byte-sized countdown operations.

The duplicated horizontal fly-motion branch and the redundant center-half tests in `AICheckFacing()` are folded without changing their truth tables. Validation exhaustively checks every x/facing combination and every 10-bit fly random value.

### Pass-5 direct savings

Relative to pass 4, the new directly measurable flash-data reductions are:

- transformed sprite tiles: 320 bytes;
- live/mirrored frame descriptors: 160 bytes;
- RAM-generated pause menu: 424 bytes.

That is **904 additional flash-data bytes**, plus **4 bytes SRAM**, before counting code-generation changes from the timer, fly branch and AI-facing simplifications. Combined with the earlier approximately 827 bytes, the project now represents about **1,731 bytes of direct/GC-visible ROM-data savings** versus the supplied baseline before linked-code differences are counted.

The authoritative `.text/.data/.bss` result still comes from `make clean && make` with the AVR toolchain.

## Pass 6: compositor-safe GUI fonts and state/kernel trimming

Reference build reported from pass 5 on ATmega644:

- Program: 56,644 bytes (86.4%)
- Data: 3,810 bytes (93.0%)

Pass 6 fixes the title-screen `1 PLAYER` corruption by moving the title RAM font
from tile 8 to tile 9.  The Mode 3 compositor allocates temporary background
RAM tiles from the beginning of `ram_tiles`; one unaligned 16x16 title frog can
cover a 3x3 tile area, so indices 0..8 are scratch.  The same audit found a
latent game-over collision: the two X-aligned/Y-unaligned 16x16 frogs can cover
six background tiles each, so the game-over font now begins at tile 12 instead
of 11.  These are immediate-index changes and cost no RAM/ROM data.

Further exact state reductions:

- `Frog.xFrac`/`yFrac` are stored as 8-bit remainders.  A temporary 16-bit sum is
  used while adding velocity, producing the same whole-pixel movement and low
  byte for every possible remainder and every currently reachable velocity.
- `AirTime` is removed; `TongueTime`, which is otherwise unused during a hop,
  carries the 0..7 hop phase.  Sitting resets it before a hop.
- `JumpCeiling` is removed; the unused state bit 0x2000 selects the 6-pixel
  wall/double-jump ceiling, while ordinary jumps retain `JUMPMAXHEIGHT`.
- The 16-bit color/fade countdown is removed.  Its eight changes are derived
  from the already-exact `TimeSeconds`/`TimeSub` timer at seconds
  79,68,57,46,35,24,13,2.

Those Frog/timer changes remove 10 bytes of application SRAM.  In addition,
`NO_CHAN_EXPRESSION=1` is enabled for the STREAM music engine.  The current
compressed title stream contains no controller events, and the kernel's STREAM
volume path does not apply `expressionVol`; this removes one byte from each of
the five `Track` structures (5 more static SRAM bytes) plus unused expression
handling code.  The estimated static-data result before linker side effects is
therefore about 3,795 bytes, versus 3,810 in the reported pass-5 build.

Whole-program `-flto` is enabled by default to let AVR-GCC internalize and fold
code across the game/kernel C translation units.  If an unusually old AVR-GCC
has LTO trouble, build with `make LTO=0` to get the non-LTO path.

Two existing undefined-initial-value bugs were also removed: the high-score
screen timeout and name-entry flash counter are explicitly initialized to zero.
