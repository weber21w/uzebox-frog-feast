#!/usr/bin/env python3
"""Build lossless ROM-size optimized FrogFeast graphics resources.

The original gconvert-style source assets stay untouched. This generator:
  * removes duplicate title tiles and remaps the title map;
  * emits StageTiles without the pause-menu tiles (the menu is ramified on entry);
  * removes sprite tiles that are exact H/V-flipped copies of retained tiles;
  * stores only live left-facing frog frames plus one side of the tongue frames;
  * encodes per-tile horizontal aliases in bit 7 of compact frame descriptors;
  * encodes title/stage/high-score maps for kernel DrawMapRLE(); and
  * removes only the unused '*' font glyph while retaining the space glyph.
"""
from __future__ import annotations
import argparse
import re
from pathlib import Path

TILE_BYTES = 64
SPRITE_FLIP_X = 1
SPRITE_FLIP_Y = 2
FRAME_TILE_FLIP_X = 0x80

# These are the only source sprite tiles with transform-equivalent predecessors.
# 42 is the alternate fly frame (vertical flip); the others are turn-frame tiles
# that are exact horizontal flips and can carry a per-part flip marker instead.
SPRITE_ALIASES = {
    42: (41, SPRITE_FLIP_Y),
    63: (62, SPRITE_FLIP_X),
    69: (68, SPRITE_FLIP_X),
    83: (82, SPRITE_FLIP_X),
    89: (88, SPRITE_FLIP_X),
}

# Local frog-frame IDs 9 and 11 are never assigned or directly rendered.  The
# renderer can transiently expose 4 and 13 after state transitions, so retain
# those; this list deliberately includes every such live local ID.
LIVE_FROG_LOCALS = tuple(list(range(0, 9)) + [10, 12, 13, 14, 15])


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//.*", "", text)


def array_body(path: Path, name: str) -> str:
    text = path.read_text(encoding="utf-8")
    m = re.search(rf"\b{name}\s*\[\s*\]\s*PROGMEM\s*=\s*\{{(.*?)\}}\s*;", text, re.S)
    if not m:
        raise SystemExit(f"could not find {name} in {path}")
    return strip_comments(m.group(1))


def parse_array(path: Path, name: str) -> list[int]:
    body = array_body(path, name)
    return [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|0b[01]+|\b\d+\b", body)]


def parse_fragment(path: Path) -> list[int]:
    text = strip_comments(path.read_text(encoding="utf-8"))
    return [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|0b[01]+|\b\d+\b", text)]


def parse_charlist(path: Path) -> str:
    text = path.read_text(encoding="utf-8")
    m = re.search(r'\bcharlist\s*\[\s*\]\s*PROGMEM\s*=\s*"([^"]*)"', text)
    if not m:
        raise SystemExit(f"could not find charlist in {path}")
    return m.group(1)


def parse_frame_table(path: Path) -> list[int]:
    body = array_body(path, "FrameTable")
    out: list[int] = []
    names = {"SPRITE_FLIP_X": SPRITE_FLIP_X, "SPRITE_FLIP_Y": SPRITE_FLIP_Y}
    for token in body.split(','):
        token = token.strip()
        if not token:
            continue
        if not re.fullmatch(r"[A-Za-z0-9_xX| ]+", token):
            raise SystemExit(f"unsupported FrameTable expression: {token!r}")
        try:
            value = eval(token, {"__builtins__": {}}, names)
        except Exception as exc:
            raise SystemExit(f"could not evaluate FrameTable expression {token!r}: {exc}")
        if not 0 <= value <= 255:
            raise SystemExit(f"FrameTable value out of range: {value}")
        out.append(value)
    if len(out) != 76 * 5:
        raise SystemExit(f"expected 76 five-byte frames, got {len(out)} bytes")
    return out


def compact_tiles(raw: list[int]) -> tuple[list[int], list[int], list[tuple[int, int]]]:
    if len(raw) % TILE_BYTES:
        raise SystemExit("tile data length is not a multiple of 64 bytes")
    tiles = [tuple(raw[i:i + TILE_BYTES]) for i in range(0, len(raw), TILE_BYTES)]
    compact: list[tuple[int, ...]] = []
    remap: list[int] = []
    first: dict[tuple[int, ...], int] = {}
    duplicates: list[tuple[int, int]] = []
    for old, tile in enumerate(tiles):
        if tile in first:
            new = first[tile]
            duplicates.append((old, new))
        else:
            new = len(compact)
            compact.append(tile)
            first[tile] = new
        remap.append(new)
    return [b for tile in compact for b in tile], remap, duplicates


def split_tiles(raw: list[int]) -> list[tuple[int, ...]]:
    if len(raw) % TILE_BYTES:
        raise SystemExit("tile data length is not a multiple of 64 bytes")
    return [tuple(raw[i:i + TILE_BYTES]) for i in range(0, len(raw), TILE_BYTES)]


def hflip(tile: tuple[int, ...]) -> tuple[int, ...]:
    return tuple(tile[r * 8 + c] for r in range(8) for c in range(7, -1, -1))


def vflip(tile: tuple[int, ...]) -> tuple[int, ...]:
    return tuple(tile[r * 8 + c] for r in range(7, -1, -1) for c in range(8))


def transform(tile: tuple[int, ...], flags: int) -> tuple[int, ...]:
    out = tile
    if flags & SPRITE_FLIP_X:
        out = hflip(out)
    if flags & SPRITE_FLIP_Y:
        out = vflip(out)
    return out


def compact_sprite_tiles(raw: list[int]) -> tuple[list[int], list[tuple[int, int]]]:
    tiles = split_tiles(raw)
    if len(tiles) != 90:
        raise SystemExit(f"expected 90 source sprite tiles, got {len(tiles)}")

    remap: list[tuple[int, int]] = [(-1, 0)] * len(tiles)
    compact: list[tuple[int, ...]] = []
    for old, tile in enumerate(tiles):
        if old in SPRITE_ALIASES:
            base_old, flags = SPRITE_ALIASES[old]
            base_new, base_flags = remap[base_old]
            if base_new < 0 or base_flags:
                raise SystemExit(f"sprite alias base {base_old} is not a plain retained tile")
            if transform(tiles[base_old], flags) != tile:
                raise SystemExit(f"sprite alias {old}->{base_old} transform mismatch")
            remap[old] = (base_new, flags)
        else:
            new = len(compact)
            if new >= 128:
                raise SystemExit("compact sprite index no longer fits frame marker encoding")
            compact.append(tile)
            remap[old] = (new, 0)

    return [b for tile in compact for b in tile], remap


def remap_map(arr: list[int], remap: list[int]) -> list[int]:
    if len(arr) < 2:
        raise SystemExit("map is too short")
    w, h = arr[:2]
    payload = arr[2:]
    if len(payload) != w * h:
        raise SystemExit(f"map size mismatch: {w}x{h} but {len(payload)} cells")
    out = [w, h]
    for v in payload:
        if v >= len(remap):
            raise SystemExit(f"map references tile {v}, only {len(remap)} exist")
        out.append(remap[v])
    return out


def kernel_rle_map(arr: list[int]) -> list[int]:
    if len(arr) < 2:
        raise SystemExit("map is too short")
    w, h = arr[:2]
    data = arr[2:]
    if len(data) != w * h:
        raise SystemExit(f"map size mismatch: {w}x{h} but {len(data)} cells")
    max_val = max(data, default=0)
    if max_val >= 255:
        raise SystemExit("DrawMapRLE 8-bit format needs a marker value above max tile ID")

    out = [w, h, max_val]
    max_run = 256 - max_val
    i = 0
    while i < len(data):
        run = 1
        while i + run < len(data) and data[i + run] == data[i] and run < max_run:
            run += 1
        if run >= 2:
            out.extend((max_val + run - 1, data[i]))
        else:
            out.append(data[i])
        i += run
    return out


def decode_kernel_rle_map(arr: list[int]) -> list[int]:
    if len(arr) < 3:
        raise SystemExit("RLE map is too short")
    w, h, max_val = arr[:3]
    src = arr[3:]
    out: list[int] = []
    i = 0
    repeat_val = 0
    repeat_len = 0
    while len(out) < w * h:
        if repeat_len:
            repeat_len -= 1
        else:
            if i >= len(src):
                raise SystemExit("RLE map ended early")
            repeat_val = src[i]
            i += 1
            if repeat_val > max_val:
                repeat_len = repeat_val - max_val
                if i >= len(src):
                    raise SystemExit("RLE repeat missing tile value")
                repeat_val = src[i]
                i += 1
        out.append(repeat_val)
    if i != len(src):
        raise SystemExit("RLE map has trailing data")
    return [w, h] + out


def encode_frame_tile(old_tile: int, sprite_remap: list[tuple[int, int]]) -> int:
    if old_tile == 255:
        return 255
    new, flags = sprite_remap[old_tile]
    if flags & ~SPRITE_FLIP_X:
        raise SystemExit(f"frame references sprite tile {old_tile} requiring unsupported transform {flags}")
    return new | (FRAME_TILE_FLIP_X if flags & SPRITE_FLIP_X else 0)


def compact_frames(frame_table: list[int], sprite_remap: list[tuple[int, int]]) -> list[int]:
    frames = [frame_table[i * 5:(i + 1) * 5] for i in range(76)]
    out: list[int] = []

    # Store only left-facing live frog frames. Every live right-facing frame is
    # exactly the horizontal metasprite mirror of the corresponding left frame.
    for bank in (0, 32):
        for local in LIVE_FROG_LOCALS:
            left = frames[bank + local]
            right = frames[bank + 16 + local]
            expected_left_flags = (SPRITE_FLIP_X | SPRITE_FLIP_Y) if local >= 14 else 0
            if left[0] != expected_left_flags:
                raise SystemExit(f"unexpected left flags for frame {bank+local}: {left[0]}")
            if right[0] != (left[0] ^ SPRITE_FLIP_X):
                raise SystemExit(f"right flags are not an X mirror for frame {bank+local}")
            if right[1:] != [left[2], left[1], left[4], left[3]]:
                raise SystemExit(f"right tiles are not an X mirror for frame {bank+local}")
            out.extend(encode_frame_tile(t, sprite_remap) for t in left[1:])

    # Tongue frames 68-71 are exact horizontal mirrors of 64-67.
    for local in range(4):
        left = frames[64 + local]
        right = frames[68 + local]
        if left[0] != 0 or right[0] != SPRITE_FLIP_X:
            raise SystemExit("unexpected tongue frame flags")
        if right[1:] != [left[2], left[1], left[4], left[3]]:
            raise SystemExit(f"tongue frame {local} mirror mismatch")
        out.extend(encode_frame_tile(t, sprite_remap) for t in left[1:])

    # Four water-ripple frames are not mirror pairs; retain all four.
    for frame in range(72, 76):
        desc = frames[frame]
        if desc[0] != 0:
            raise SystemExit(f"unexpected water flags for frame {frame}")
        out.extend(encode_frame_tile(t, sprite_remap) for t in desc[1:])

    if len(out) != 36 * 4:
        raise SystemExit(f"compact frame table should be 144 bytes, got {len(out)}")
    return out


def build_menu_seeds(menu_raw: list[int]) -> tuple[list[int], list[int], list[int], int]:
    tiles = split_tiles(menu_raw)
    if len(tiles) != 10:
        raise SystemExit(f"expected 10 menu tiles, got {len(tiles)}")
    if tiles[1] != hflip(tiles[0]) or tiles[7] != hflip(tiles[6]):
        raise SystemExit("menu mirror-pair verification failed")
    # Tile 3 is a horizontal mirror of tile 2 except for the three deliberately
    # asymmetric brown-outline pixels in its lower-right corner.  Recreate those
    # from constants rather than storing another 64-byte tile.
    tile3 = list(hflip(tiles[2]))
    tile3[6 * 8 + 7] = 0x20
    tile3[7 * 8 + 6] = 0x10
    tile3[7 * 8 + 7] = 0x20
    if tuple(tile3) != tiles[3]:
        raise SystemExit("menu tile 3 mirror/patch verification failed")
    fill = tiles[5][0]
    if any(v != fill for v in tiles[5]):
        raise SystemExit("menu tile 5 is no longer a solid fill tile")
    edge_row = list(tiles[6][:8])
    for row in range(8):
        if list(tiles[6][row * 8:(row + 1) * 8]) != edge_row:
            raise SystemExit("menu left-edge tile is no longer a repeated row")
    horizontal_rows: list[int] = []
    for ti in (8, 9):
        for row in range(8):
            pixels = tiles[ti][row * 8:(row + 1) * 8]
            if any(v != pixels[0] for v in pixels):
                raise SystemExit(f"menu tile {ti} row {row} is no longer solid")
            horizontal_rows.append(pixels[0])
    cores = list(tiles[0]) + list(tiles[2]) + list(tiles[4])
    return cores, edge_row, horizontal_rows, fill


def reconstruct_menu(cores: list[int], edge: list[int], horizontal: list[int], fill: int) -> list[int]:
    src_tiles = split_tiles(cores)
    if len(src_tiles) != 3:
        raise SystemExit("menu core seed count mismatch")
    out: list[tuple[int, ...] | None] = [None] * 10
    out[0] = src_tiles[0]
    out[1] = hflip(src_tiles[0])
    out[2] = src_tiles[1]
    tile3 = list(hflip(src_tiles[1]))
    tile3[6 * 8 + 7] = 0x20
    tile3[7 * 8 + 6] = 0x10
    tile3[7 * 8 + 7] = 0x20
    out[3] = tuple(tile3)
    out[4] = src_tiles[2]
    out[5] = tuple([fill] * 64)
    left = tuple(edge * 8)
    out[6] = left
    out[7] = hflip(left)
    out[8] = tuple(v for row in horizontal[:8] for v in [row] * 8)
    out[9] = tuple(v for row in horizontal[8:] for v in [row] * 8)
    return [b for tile in out for b in tile]  # type: ignore[arg-type]


def emit_array(name: str, data: list[int], cols: int = 16, ctype: str = "char") -> str:
    lines = [f"const {ctype} {name}[] PROGMEM = {{"]
    for i in range(0, len(data), cols):
        chunk = data[i:i + cols]
        lines.append("    " + ",".join(f"0x{x:02X}" for x in chunk) + ",")
    lines.append("};")
    return "\n".join(lines)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--graphics", type=Path, default=Path("data/graphics"))
    ap.add_argument("--output", type=Path, required=True)
    args = ap.parse_args()

    title_tiles = parse_array(args.graphics / "title.inc", "TitleTiles")
    title_map = parse_array(args.graphics / "title.inc", "TitleMap")
    stage_tiles = parse_array(args.graphics / "stage.inc", "StageTiles")
    stage_map = parse_array(args.graphics / "stage.inc", "StageMap")
    num_tiles = parse_fragment(args.graphics / "numtiles.inc")
    menu_tiles = parse_fragment(args.graphics / "menutiles.inc")
    high_map = parse_array(args.graphics / "highscore.inc", "HighScoreMap")
    high_tiles = parse_array(args.graphics / "highscore.inc", "HighScoreTiles")
    # Video is 25 rows. Drop only art exclusively in the invisible 26th row.
    title_map = [title_map[0], 25] + title_map[2:2 + title_map[0] * 25]
    title_count = max(title_map[2:]) + 1
    title_tiles = title_tiles[:title_count * TILE_BYTES]
    high_map = [high_map[0], 4] + high_map[2:2 + high_map[0] * 4]
    high_tiles = high_tiles[:(max(high_map[2:]) + 1) * TILE_BYTES]
    sprite_tiles = parse_array(args.graphics / "sprites.inc", "SpriteTiles")
    frame_table = parse_frame_table(args.graphics / "frametable.inc")
    compfont = parse_array(args.graphics / "compfont.inc", "compfont")
    charlist = parse_charlist(args.graphics / "compfont.inc")

    if len(stage_tiles) != 189 * TILE_BYTES or len(num_tiles) != 10 * TILE_BYTES or len(menu_tiles) != 10 * TILE_BYTES:
        raise SystemExit("unexpected Stage/number/menu tile counts")
    stage_tiles_opt = stage_tiles + num_tiles

    title_opt, title_remap, title_dups = compact_tiles(title_tiles)
    title_map_remapped = remap_map(title_map, title_remap)
    title_rle = kernel_rle_map(title_map_remapped)
    stage_rle = kernel_rle_map(stage_map)
    high_rle = kernel_rle_map(high_map)

    for encoded, expected, label in (
        (title_rle, title_map_remapped, "title"),
        (stage_rle, stage_map, "stage"),
        (high_rle, high_map, "high-score"),
    ):
        if decode_kernel_rle_map(encoded) != expected:
            raise SystemExit(f"{label} kernel-RLE verification failed")

    old_title = split_tiles(title_tiles)
    new_title = split_tiles(title_opt)
    for old_idx, new_idx in enumerate(title_remap):
        if old_title[old_idx] != new_title[new_idx]:
            raise SystemExit(f"title tile remap verification failed at {old_idx}->{new_idx}")

    sprite_opt, sprite_remap = compact_sprite_tiles(sprite_tiles)
    frame_opt = compact_frames(frame_table, sprite_remap)

    menu_cores, menu_edge, menu_horizontal, menu_fill = build_menu_seeds(menu_tiles)
    if reconstruct_menu(menu_cores, menu_edge, menu_horizontal, menu_fill) != menu_tiles:
        raise SystemExit("menu seed reconstruction failed")

    # '*' is unused. Keep the space glyph because space is part of high-score
    # name/data semantics even though the current print path skips rendering it.
    if len(compfont) != len(charlist) * 8:
        raise SystemExit(f"compfont/charlist mismatch: {len(compfont)} bytes for {len(charlist)} glyphs")
    kept_chars = ''.join(c for c in charlist if c != '*')
    font_opt: list[int] = []
    for c in kept_chars:
        idx = charlist.index(c)
        font_opt.extend(compfont[idx * 8:(idx + 1) * 8])

    fly_tile = sprite_remap[41]
    cheat_tile = sprite_remap[49]
    if fly_tile[1] or cheat_tile[1]:
        raise SystemExit("direct sprite constants unexpectedly need transform flags")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    text = [
        "/* Auto-generated by tools/build_optimized_graphics.py. */",
        f"/* Title tiles: {len(old_title)} -> {len(new_title)} ({len(title_tiles)-len(title_opt)} ROM bytes saved). */",
        "/* Duplicate title tile remaps: " + (", ".join(f"{a}->{b}" for a,b in title_dups) or "none") + ". */",
        f"/* Stage tile table: {(len(stage_tiles)+len(num_tiles)+len(menu_tiles))//64} -> {len(stage_tiles_opt)//64} flash tiles; pause menu is generated in RAM. */",
        f"/* Sprite tiles: {len(sprite_tiles)//64} -> {len(sprite_opt)//64}; transformed aliases removed: {sorted(SPRITE_ALIASES)}. */",
        f"/* Frame descriptors: {76*4} -> {len(frame_opt)} tile bytes; live right-facing frames are mirrored at runtime. */",
        f"/* Kernel RLE map bytes (old -> new): Title {len(title_map)}->{len(title_rle)}, Stage {len(stage_map)}->{len(stage_rle)}, HighScore {len(high_map)}->{len(high_rle)}. */",
        f"/* Font: {len(compfont)}->{len(font_opt)} glyph bytes; charlist {len(charlist)+1}->{len(kept_chars)+1} bytes. */",
        f"#define FRAME_TILE_FLIP_X 0x{FRAME_TILE_FLIP_X:02X}",
        f"#define SPRITE_TILE_FLY {fly_tile[0]}",
        f"#define SPRITE_TILE_CHEAT {cheat_tile[0]}",
        "#define PAUSE_MENU_RAM_START 18",
        f"#define MENU_FILL_COLOR 0x{menu_fill:02X}",
        "",
        emit_array("CompFontOpt", font_opt, cols=8, ctype="uint8_t"),
        "",
        f'const int8_t CharListOpt[] PROGMEM = "{kept_chars}";',
        "",
        emit_array("TitleTilesOpt", title_opt),
        emit_array("HighScoreTilesOpt", high_tiles),
        "",
        emit_array("StageTilesOpt", stage_tiles_opt),
        "",
        emit_array("SpriteTilesOpt", sprite_opt, ctype="char"),
        "",
        emit_array("FrameTilesOpt", frame_opt, ctype="uint8_t"),
        "",
        emit_array("MenuCoreTilesOpt", menu_cores, ctype="uint8_t"),
        "",
        emit_array("MenuEdgeRowOpt", menu_edge, cols=8, ctype="uint8_t"),
        "",
        emit_array("MenuHorizontalRowsOpt", menu_horizontal, cols=8, ctype="uint8_t"),
        "",
        emit_array("TitleMapRle", title_rle),
        "",
        emit_array("StageMapRle", stage_rle),
        "",
        emit_array("HighScoreMapRle", high_rle),
        "",
    ]
    args.output.write_text("\n".join(text), encoding="utf-8")
    print(f"title tiles: {len(old_title)} -> {len(new_title)}; duplicates: {title_dups}")
    print(f"stage flash tiles: 209 -> {len(stage_tiles_opt)//64}; menu seeds {len(menu_cores)+len(menu_edge)+len(menu_horizontal)} bytes")
    print(f"sprite tiles: {len(sprite_tiles)//64} -> {len(sprite_opt)//64}; aliases removed {sorted(SPRITE_ALIASES)}")
    print(f"frame tile bytes: {76*4} -> {len(frame_opt)}")
    print(f"font glyphs: {len(charlist)}->{len(kept_chars)}; bytes {len(compfont)}->{len(font_opt)}")
    print(f"kernel RLE maps: title {len(title_map)}->{len(title_rle)}, stage {len(stage_map)}->{len(stage_rle)}, highscore {len(high_map)}->{len(high_rle)}")
    print(f"wrote {args.output}")


if __name__ == "__main__":
    main()
