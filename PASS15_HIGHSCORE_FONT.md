# Pass 15: positional high-score glyph tiles

Pass 14 demonstrated that changing the global Mode 3 RAM tile count from 39 to 38 is not yet hardware-safe, so pass 15 restores the default to 39 while removing the high-score screen's 36-glyph RAM-font requirement.

The optimized font source was already 1-bpp. Pass 15 keeps that format and the existing `rtl_RamifyFont()` path for fixed text, but adds a single-glyph expander for variable high-score characters.

High-score display:
- RAM tile 0: background
- tiles 1..7: unique glyphs needed for `TOP FROGS`
- tiles 8..18: eleven positional character cells for the one score row currently scrolling
- duplicate characters intentionally receive duplicate RAM tiles

High-score name entry:
- tiles 0..7: unique glyphs needed for `NEW RECORD!`
- tiles 8..17: ten editable positions (five per player)
- only the position whose letter changes is rerendered

This removes `highscorecharmap = 1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ` and the old 37-tile high-score structural floor. The current compile-time fixed-GUI floor is 35 because the existing title font still begins at tile 9 and contains 26 glyphs. The default remains 39 until lower Mode 3 counts are separately hardware-validated.
