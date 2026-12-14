# Pass 16: shared font loader regression fix

Pass 15 introduced a positional high-score glyph path, but also refactored the shared `rtl_RamifyFont()` routine used by Intro, Title, Credits, Game Over and Pause. Hardware reported a black screen immediately after Intro.

Pass 16 restores `rtl_RamifyFont()` exactly to the proven pass-14 implementation. The new `rtl_RamifyGlyph()` / positional high-score helpers remain separate and are used only by the high-score path.

Default `RAM_TILES_COUNT` remains 39 while the unrelated 38-tile title failure is investigated.
