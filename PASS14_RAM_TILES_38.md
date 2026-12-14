# FrogFeast pass 14: 38 RAM tiles by default

Pass 14 changes only the default Mode 3 RAM-tile reservation from 39 to 38.
The existing on-demand font loading and gameplay logic are unchanged.

The structural GUI floor established in pass 9 is 37 RAM tiles, so all known
title, credits, game-over, pause, and high-score paths still fit with 38 tiles.
The validation suite now checks the title/game-over font bounds against the
38-tile default.

Mode 3 consumes 67 bytes of static SRAM per RAM tile (64 pixel bytes plus
3 bytes of restore metadata), so this recovers 67 bytes of SRAM relative to
pass 13. Based on the measured pass-13 UzeNet build:

- pass 13 / 39 tiles: Data 3858 bytes, 238 bytes before stack
- pass 14 / 38 tiles: expected Data about 3791 bytes, about 305 bytes before stack

The AVR linker/size report remains authoritative. `make RAM_TILES=39` is still
available as an override, and `make ram37` remains available for later testing.
