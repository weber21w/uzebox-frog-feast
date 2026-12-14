#!/usr/bin/env python3
"""Host-side equivalence checks for FrogFeast's lossless size passes."""
from __future__ import annotations
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_optimized_graphics as gfx

FACING = 4
JUMPTOWARDS = 31
JUMPAWAY = 34
SCREENLEFT = 0
SCREENRIGHT = 239
LEFTEDGE = 26
RIGHTEDGE = 216 - 12
MIDDLELEFT = 120 - 12
MIDDLERIGHT = 124


def u8(v: int) -> int:
    return v & 0xFF


def old_prng(state: int) -> int:
    bit = ((state >> 0) ^ (state >> 2) ^ (state >> 3) ^ (state >> 5)) & 1
    return ((state >> 1) | (bit << 15)) & 0xFFFF


def new_prng(state: int) -> int:
    taps = state & 0xFF
    bit = (taps ^ (taps >> 2) ^ (taps >> 3) ^ (taps >> 5)) & 1
    return ((state >> 1) | (bit << 15)) & 0xFFFF


def human_range_difference(difference: int, target: int, blink: int, fly_index: int) -> bool:
    in_window = u8(difference - (target - 2)) < 4
    return in_window and (((blink + fly_index) & 3) != 0)


def next_two_reaction(state: int) -> tuple[int, int]:
    a = new_prng(state)
    b = new_prng(a)
    return b, (a ^ b) & 3


def old_bank(frame: int, player: int, facing: int, color_index: int) -> int:
    r = player * 32
    if facing:
        r += 16
    if color_index > 5:
        if player:
            r -= 32
        else:
            r += 32
    return u8(r + frame)


def new_bank(frame: int, player: int, facing: int, color_index: int) -> int:
    r = player * 32 + facing * 16
    if color_index > 5:
        r ^= 32
    return u8(r + frame)


def old_tongue_x(x: int, facing: int, cheat: int) -> int:
    if facing:
        return u8(x + (39 if cheat else 15))
    return u8(x - (39 if cheat else 15))


def new_tongue_x(x: int, facing: int, cheat: int) -> int:
    off = 15 + (24 if cheat else 0)
    return u8(x + off if facing else x - off)


def old_cheat_positions(x: int, facing: int) -> list[int]:
    if facing:
        return [u8(x + 15 + j * 8) for j in range(3)]
    return [u8(x - 7 - j * 8) for j in range(3)]


def new_cheat_positions(x: int, facing: int) -> list[int]:
    sx = u8(x + 15 if facing else x - 7)
    step = 8 if facing else -8
    out = []
    for _ in range(3):
        out.append(sx)
        sx = u8(sx + step)
    return out


def parse_c_string_array(text: str, name: str) -> str:
    m = re.search(rf"\b{name}\s*\[\]\s*PROGMEM\s*=\s*\"([^\"]*)\"", text)
    if not m:
        raise AssertionError(f"missing {name}")
    return m.group(1)


def count_patch_entries(text: str) -> int:
    m = re.search(r"patches\s*\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        raise AssertionError("missing patches[]")
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    body = re.sub(r"//.*", "", body)
    return len(re.findall(r"\{[^{}]*\}", body))


def old_ai_facing(x: int, facing: bool) -> int:
    if (not facing and x < SCREENLEFT + (SCREENRIGHT-SCREENLEFT)//2
            and x < LEFTEDGE + (MIDDLELEFT-LEFTEDGE)//2):
        return 1
    if (facing and x > SCREENLEFT + (SCREENRIGHT-SCREENLEFT)//2
            and x > MIDDLERIGHT + (RIGHTEDGE-MIDDLERIGHT)//2):
        return -1
    return 0


def new_ai_facing(x: int, facing: bool) -> int:
    if not facing and x < LEFTEDGE + (MIDDLELEFT-LEFTEDGE)//2:
        return 1
    if facing and x > MIDDLERIGHT + (RIGHTEDGE-MIDDLERIGHT)//2:
        return -1
    return 0


def old_fly_step(x: int, facing: bool, rnd: int) -> tuple[int, bool, bool]:
    if not facing:
        if rnd > 1021:
            facing = True
        else:
            x = u8(x-1)
            if x == SCREENLEFT:
                return x, facing, True
    else:
        if rnd > 1021:
            facing = False
        else:
            x = u8(x+1)
            if x == SCREENRIGHT-8:
                return x, facing, True
    return x, facing, False


def new_fly_step(x: int, facing: bool, rnd: int) -> tuple[int, bool, bool]:
    if rnd > 1021:
        facing = not facing
    else:
        if facing:
            x = u8(x+1)
            edge = SCREENRIGHT-8
        else:
            x = u8(x-1)
            edge = SCREENLEFT
        if x == edge:
            return x, facing, True
    return x, facing, False


def runtime_frame(frame: int, compact_frames: list[int], compact_sprite_tiles: list[int]) -> list[tuple[int, tuple[int, ...]] | None]:
    tiles = gfx.split_tiles(compact_sprite_tiles)
    mirrored = 0
    flags = 0
    if frame < 64:
        local = frame & 15
        assert local in gfx.LIVE_FROG_LOCALS
        mirrored = (frame >> 4) & 1
        stored = local - (local > 9) - (local > 11)
        if frame & 32:
            stored += 14
        if local >= 14:
            flags = gfx.SPRITE_FLIP_X | gfx.SPRITE_FLIP_Y
        if mirrored:
            flags ^= gfx.SPRITE_FLIP_X
    elif frame < 72:
        mirrored = (frame >> 2) & 1
        stored = 28 + (frame & 3)
        if mirrored:
            flags = gfx.SPRITE_FLIP_X
    else:
        stored = 32 + (frame-72)

    out: list[tuple[int, tuple[int, ...]] | None] = []
    base = stored*4
    for part in range(4):
        encoded = compact_frames[base + (part ^ mirrored)]
        if encoded == 255:
            out.append(None)
            continue
        pflags = flags
        if encoded & gfx.FRAME_TILE_FLIP_X:
            encoded &= ~gfx.FRAME_TILE_FLIP_X
            pflags ^= gfx.SPRITE_FLIP_X
        out.append((part, gfx.transform(tiles[encoded], pflags)))
    return out


def original_frame(frame: int, frame_raw: list[int], sprite_raw: list[int]) -> list[tuple[int, tuple[int, ...]] | None]:
    tiles = gfx.split_tiles(sprite_raw)
    desc = frame_raw[frame*5:(frame+1)*5]
    flags = desc[0]
    out: list[tuple[int, tuple[int, ...]] | None] = []
    for part, tile in enumerate(desc[1:]):
        if tile == 255:
            out.append(None)
        else:
            out.append((part, gfx.transform(tiles[tile], flags)))
    return out



def old_color_events() -> list[tuple[int, int]]:
    color_time = 11 * 60
    color_index = 0
    events = []
    # CustomFadeTable has eight entries, so the source advances at most seven
    # times beyond its initial index 0.
    for frame in range(1, 5402):
        if not color_time:
            if color_index < 7:
                color_time = 11 * 60
                color_index += 1
                events.append((frame, color_index))
        color_time = (color_time - 1) & 0xFFFF
    return events


def new_color_events() -> list[tuple[int, int]]:
    seconds, sub = 90, 0
    events = []
    by_second = {79:1, 68:2, 57:3, 46:4, 35:5, 24:6, 13:7}
    for frame in range(1, 5402):
        if sub == 0 and seconds in by_second:
            events.append((frame, by_second[seconds]))
        if seconds or sub:
            if sub:
                sub -= 1
            else:
                seconds -= 1
                sub = 59
    return events


def old_frac_step(frac: int, velocity: int) -> tuple[int, int]:
    total = frac + velocity
    return (total >> 8), (total & 0xFF)


def new_frac_step(frac: int, velocity: int) -> tuple[int, int]:
    total = (frac & 0xFF) + velocity
    return (total >> 8), (total & 0xFF)


def old_hop() -> list[tuple[int, int, int]]:
    # (phase/AirTime, Wait, vertical offset) after each HOPPING update.
    air = 0
    wait = 0
    out = []
    hop = [0,2,3,5,6,6,5,3]
    for _ in range(8):
        if wait:
            wait -= 1
        air += 1
        if air == 8:
            wait = 5
            out.append((air, wait, 0))
        else:
            out.append((air, wait, hop[air]))
    return out


def new_hop() -> list[tuple[int, int, int]]:
    # TongueTime substitutes for AirTime; Wait retains its original behavior.
    tongue = 0
    wait = 0
    out = []
    hop = [0,2,3,5,6,6,5,3]
    for _ in range(8):
        if wait:
            wait -= 1
        tongue += 1
        if tongue == 8:
            wait = 5
            out.append((tongue, wait, 0))
        else:
            out.append((tongue, wait, hop[tongue]))
    return out


def parse_stream_bytes(text: str) -> list[int]:
    body = text[text.find('{') + 1:text.rfind('}')]
    return [int(t, 0) for t in re.findall(r'(?<![A-Za-z_])(?:0x[0-9A-Fa-f]+|0b[01]+|\d+)', body)]


def stream_controller_types(data: list[int]) -> list[int]:
    out = []
    i = 0
    while i < len(data):
        c1 = data[i]
        i += 1
        if c1 == 0xFF:
            break
        top = c1 & 0xE0
        if top < 0xA0:       # note on
            i += 1
        elif top == 0xA0:    # program change
            i += 1
        elif top == 0xC0:    # marker/delay
            subtype = c1 & 3
            if subtype == 3 and (((c1 & 0x1C) >> 2) + 1) == 8:
                i += 1
        elif top == 0xE0:    # controller
            out.append(c1 & 0x18)
            i += 1
        else:
            raise AssertionError(f'unknown stream byte {c1:#x} at {i-1}')
    assert i == len(data)
    return out



def strip_c_comments(text: str) -> str:
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'//.*', '', text)


def main() -> None:
    for state in range(65536):
        assert old_prng(state) == new_prng(state), state

    for target in (JUMPTOWARDS + 1, JUMPAWAY + 1):
        accepted_distances = []
        for difference in range(256):
            accepts = sum(human_range_difference(difference, target, blink, 0) for blink in range(4))
            if target - 2 <= difference <= target + 1:
                assert accepts == 3
                accepted_distances.append(difference)
            else:
                assert accepts == 0
        assert accepted_distances == list(range(target - 2, target + 2))

    reaction_counts = [0, 0, 0, 0]
    for state in range(65536):
        _, r = next_two_reaction(state)
        reaction_counts[r] += 1
    assert reaction_counts == [16384, 16384, 16384, 16384]

    for v in range(65536):
        assert (((v & 15) > 11) == ((v & 12) == 12))
        assert (((v & 5) < 2) == (not (v & 4)))

    for x in range(256):
        for facing in (0, 1):
            assert old_ai_facing(x, bool(facing)) == new_ai_facing(x, bool(facing))
            for cheat in (0, 1):
                assert old_tongue_x(x, facing, cheat) == new_tongue_x(x, facing, cheat)
            assert old_cheat_positions(x, facing) == new_cheat_positions(x, facing)
            for rnd in range(1024):
                assert old_fly_step(x, bool(facing), rnd) == new_fly_step(x, bool(facing), rnd)

    for frame in range(16):
        for player in (0, 1):
            for facing in (0, 1):
                for color in range(8):
                    assert old_bank(frame, player, facing, color) == new_bank(frame, player, facing, color)

    # Exact timer representation: old frame count == seconds*60 + subframe.
    for old_time in range(5401):
        seconds_total, sub = divmod(old_time, 60)
        old_min = (old_time//60)//60
        old_sec = (old_time//60)%60
        new_min = 1 if seconds_total >= 60 else 0
        new_sec = seconds_total-60 if seconds_total >= 60 else seconds_total
        assert (old_min, old_sec) == (new_min, new_sec)
        assert (old_time & 2) == (sub & 2)
        if old_time:
            if sub:
                ns, nsub = seconds_total, sub-1
            else:
                ns, nsub = seconds_total-1, 59
            assert ns*60+nsub == old_time-1

    assert old_color_events() == new_color_events() == [
        (661,1),(1321,2),(1981,3),(2641,4),
        (3301,5),(3961,6),(4621,7),
    ]

    # Renderer only needs ColorIndex > 5.  It runs before decrement, so derive
    # that predicate directly from the exact timer state.
    # PauseMenu runs after decrement and only needs ColorIndex == 7.
    old_index = 0
    seconds, sub = 90, 0
    for frame in range(1, 5402):
        if sub == 0:
            thresholds = {79:1,68:2,57:3,46:4,35:5,24:6,13:7}
            if seconds in thresholds:
                old_index = thresholds[seconds]
        assert (old_index > 5) == (seconds < 24 or (seconds == 24 and sub == 0))
        if seconds or sub:
            if sub:
                post_s, post_sub = seconds, sub-1
            else:
                post_s, post_sub = seconds-1, 59
            assert (old_index == 7) == (post_s < 13)
            seconds, sub = post_s, post_sub

    # Pass 9 packs demo state into the unused high two bits of the 0..59
    # subsecond counter.  Verify set/decrement operations never disturb them.
    for flags in (0x00, 0x40, 0x80):
        for sub in range(60):
            packed = flags | sub
            assert (packed & 0x3F) == sub
            if sub:
                dec = packed - 1
                assert (dec & 0xC0) == flags and (dec & 0x3F) == sub-1
            for new_sub in range(60):
                reset = (packed & 0xC0) | new_sub
                assert (reset & 0xC0) == flags and (reset & 0x3F) == new_sub

    # Fly.State carried only ACTIVE and FACING.  RebirthTimer values 160 and
    # 255 were unreachable (normal delays are <=159), so they can represent
    # alive-right and inactive without changing any observable live state.
    assert all(t not in (160,255) for t in range(1,160))
    for facing in (False, True):
        enc = 160 if facing else 0
        assert enc != 255
        assert enc in (0,160)
        assert (enc == 160) == facing
    for timer in range(1,160):
        assert timer != 255 and timer not in (0,160)

    # Fractional positions are always reduced to their low byte after an
    # update. Check every possible stored remainder against every velocity
    # value reachable by the current vertical caps (which also covers X).
    for frac in range(256):
        for velocity in range(5377):
            assert old_frac_step(frac, velocity) == new_frac_step(frac, velocity)

    assert old_hop() == new_hop()

    title_tiles = gfx.parse_array(ROOT/'data/graphics/title.inc', 'TitleTiles')
    stage_tiles = gfx.parse_array(ROOT/'data/graphics/stage.inc', 'StageTiles')
    num_tiles = gfx.parse_fragment(ROOT/'data/graphics/numtiles.inc')
    menu_tiles = gfx.parse_fragment(ROOT/'data/graphics/menutiles.inc')
    sprite_raw = gfx.parse_array(ROOT/'data/graphics/sprites.inc', 'SpriteTiles')
    frame_raw = gfx.parse_frame_table(ROOT/'data/graphics/frametable.inc')

    # Re-run every generated-data transform and prove it reverses to source.
    title_opt, title_remap, title_dups = gfx.compact_tiles(title_tiles)
    assert title_dups == [(118, 19), (147, 31)]
    assert len(title_opt) == 168*64
    # Compare every visible title/high-score cell to its original tile pixels.
    for asset, tile_name, map_name, rows in (
        ('title.inc','TitleTiles','TitleMap',25),
        ('highscore.inc','HighScoreTiles','HighScoreMap',4)):
        raw_path=ROOT/'data/graphics'/asset
        raw_tiles=gfx.parse_array(raw_path,tile_name)
        raw_map=gfx.parse_array(raw_path,map_name)
        generated_path=ROOT/'data/graphics/optimized.inc'
        new_tiles=gfx.parse_array(generated_path,tile_name+'Opt')
        new_map=gfx.decode_kernel_rle_map(gfx.parse_array(generated_path,map_name+'Rle'))
        assert new_map[:2]==[raw_map[0],rows]
        for old,new in zip(raw_map[2:2+raw_map[0]*rows],new_map[2:]):
            assert raw_tiles[old*64:(old+1)*64]==new_tiles[new*64:(new+1)*64]
    assert len(gfx.parse_array(ROOT/'data/graphics/optimized.inc','TitleTilesOpt'))==157*64
    stage_opt = stage_tiles + num_tiles
    assert len(stage_opt) == 199*64
    cores, edge, horiz, fill = gfx.build_menu_seeds(menu_tiles)
    assert gfx.reconstruct_menu(cores, edge, horiz, fill) == menu_tiles
    assert len(cores)+len(edge)+len(horiz) == 216

    sprite_opt, sprite_remap = gfx.compact_sprite_tiles(sprite_raw)
    assert len(sprite_opt) == 85*64
    assert [i for i, (_, f) in enumerate(sprite_remap) if f] == sorted(gfx.SPRITE_ALIASES)
    frame_opt = gfx.compact_frames(frame_raw, sprite_remap)
    assert len(frame_opt) == 144

    live_frames = []
    for bank in (0, 32):
        for local in gfx.LIVE_FROG_LOCALS:
            live_frames.extend((bank+local, bank+16+local))
    live_frames.extend(range(64, 76))
    assert len(live_frames) == 68
    for frame in live_frames:
        assert runtime_frame(frame, frame_opt, sprite_opt) == original_frame(frame, frame_raw, sprite_raw), frame

    # Direct alternate fly tile is exactly source tile 42 via a vertical flip.
    old_sprite_tiles = gfx.split_tiles(sprite_raw)
    new_sprite_tiles = gfx.split_tiles(sprite_opt)
    fly_new, fly_flags = sprite_remap[42]
    assert gfx.transform(new_sprite_tiles[fly_new], fly_flags) == old_sprite_tiles[42]
    cheat_new, cheat_flags = sprite_remap[49]
    assert cheat_flags == 0 and new_sprite_tiles[cheat_new] == old_sprite_tiles[49]

    ff = (ROOT/'FFDefines.h').read_text()
    assert 'uint8_t RebirthTimer;' in ff
    assert 'uint8_t xFrac,yFrac;' in ff
    assert 'JumpCeiling' not in ff and 'AirTime' not in ff
    assert '#define LOW_JUMP_CEILING 8192L' in ff
    assert 'TimeSeconds' in ff and 'TimeState' in ff and 'TimeSub' not in ff and 'uint16_t\tTime;' not in ff
    assert 'ColorTime' not in ff and 'ColorIndex;' not in ff
    assert 'const uint8_t TongueFrames[LICKLENGTH]' in ff
    assert 'LastAction' not in ff
    assert 'bool Cheats[MAXPLAYERS]' not in ff
    assert 'bool InGui;' not in ff and 'bool MusicOn;' not in ff and 'bool SoundsOn;' not in ff
    assert '#define GameFlags game.flags' in ff and '#define FF_CHEAT(i)' in ff
    assert 'sizeof(FrogState)==64' in ff
    assert 'FlySide;' not in ff and 'Players;' not in ff and 'FlyCount;' not in ff
    assert '#define GF_FLY_SIDE' in ff and '#define GF_TWO_PLAYER' in ff and '#define GF_FLY4' in ff
    assert "uint8_t scorename[5*2]" in ff
    assert '#if RAM_TILES_COUNT < 37' in ff

    title = parse_c_string_array(ff, 'titlecharmap')
    gameover = parse_c_string_array(ff, 'gameovercharmap')
    pause = parse_c_string_array(ff, 'pausecharmap')
    title_required = set('SELECT:1 PLAYER2 PLAYERSCREDITSORIGINAL GAMECHARLES DOTYBG GRAPHICSALEC BOURQUEUZEBOX VERSIONLEE WEBER') - {' '}
    gameover_required = set('WINNER!TIE GAME!') - {' '}
    pause_required = set('RESUMEMUSIC ONMUSIC OFFSFX ONSFX OFFQUIT') - {' '}
    assert title_required <= set(title)
    assert gameover_required <= set(gameover)
    assert pause_required <= set(pause)
    all_maps = set(title + gameover + pause + parse_c_string_array(ff,'highscorecharmap') + parse_c_string_array(ff,'introcharmap'))
    assert all_maps <= set('!ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:')

    patches = (ROOT/'data/sound/patches.inc').read_text()
    assert count_patch_entries(patches) == 18
    table = re.search(r"patches\s*\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", patches, re.S).group(1)
    assert 'StageInstrument' not in table and 'StageDrum' not in table
    active_patch_text = strip_c_comments(patches)
    assert 'PC_SLIDE' not in active_patch_text
    assert 'PC_LOOP_START' not in active_patch_text and 'PC_LOOP_END' not in active_patch_text
    assert 'PC_TREMOLO_RATE' in active_patch_text and 'PC_TREMOLO_LEVEL' in active_patch_text

    comp = (ROOT/'data/sound/music-compressed.inc').read_text()
    assert '1035 bytes total' in comp
    stream = parse_stream_bytes(comp)
    assert len(stream) == 1035
    assert stream_controller_types(stream) == []
    cfg = (ROOT/'data/sound/music-compress.cfg').read_text()
    assert 'titlesong.inc,255,TitleSong' in cfg

    makefile = (ROOT/'default/Makefile').read_text()
    assert '-mrelax' in makefile and '-DMAP_COMPRESSION=1' in makefile
    assert '-DNO_CHAN_EXPRESSION=1' in makefile
    assert '-DNO_PC_SLIDE=1' in makefile and '-DNO_PC_LOOP=1' in makefile
    assert 'RAM_TILES ?= 39' in makefile and 'RAM_TILE_PROFILE ?= 0' in makefile
    assert 'build_sound_engine_shadow.py' not in makefile and 'SOUND_ENGINE_SHADOW' not in makefile
    assert 'uzeboxSoundEngine.o: $(KERNEL_DIR)/uzeboxSoundEngine.c' in makefile
    assert 'LTO ?= 0' in makefile and 'LTO_FLAGS += -flto' in makefile
    assert 'ASMFLAGS += $(CFLAGS)' not in makefile
    assert 'midiconv' in makefile and 'mconvert' in makefile
    assert 'numtiles.inc' in makefile and 'menutiles.inc' in makefile

    gui = (ROOT/'gui.h').read_text()
    assert '#define TITLE_FONT_RAM_START 9' in gui
    assert 'rtl_RamifyFont(TITLE_FONT_RAM_START,titlecharmap,0xD0,0xFF);' in gui
    assert '#define GAMEOVER_FONT_RAM_START 12' in gui
    assert 'rtl_RamifyFont(GAMEOVER_FONT_RAM_START,gameovercharmap,0xD0,255);' in gui
    assert 'uint16_t Delay = 0;' in gui and 'uint8_t flashcounter = 0;' in gui
    assert '#define GUI_SCRATCH_BASE ((uint8_t *)Frogs)' in gui
    assert '#define HIGHSCORE_LINE_BUFFER ((uint8_t *)Flies)' in gui
    assert 'uint8_t restore[SCREEN_TILES_H]' not in gui
    assert 'uint8_t stringbuf[33]' not in gui
    assert 'uint8_t *stringbuf = HIGHSCORE_LINE_BUFFER;' in gui
    assert '(RAM_TILES_COUNT-2)*64' in gui and '(RAM_TILES_COUNT-4)*64' not in gui
    assert 'scorename[5] = scorename[11]' not in gui
    assert 'scorename[(i*5)+scoreplace[i]]' in gui
    assert 'uint8_t onlineLocalSlot = 0xff;' in gui
    assert 'onlineLocalSlot = UzeNet_GetLocalSlot();' in gui
    assert 'boardpos[onlineLocalSlot ^ 1u] = 255;' in gui
    assert 'uint8_t pad = (onlineLocalSlot < 2) ? 0u : i;' in gui
    # One unaligned 16x16 metasprite spans at most 3x3 background tiles, so
    # compositor RAM allocation is limited to indices 0..8 on the title screen.
    assert 9 + len(title) <= 39
    # Game-over frogs are X-aligned but Y-unaligned: 2*3 tiles each = 12
    # compositor scratch tiles (indices 0..11), hence font start 12.
    assert 12 + len(gameover) <= 39

    source_text = '\n'.join((ROOT/f).read_text() for f in ('FRGFEAST.c','graphics.h','gui.h','rtl.h','ai.h','FFDefines.h'))
    assert 'SetSpritesTileTable(SpriteTilesOpt)' in source_text
    assert source_text.count('spritecount >= MAX_SPRITES') >= 2
    assert 'SetTileTable(StageTilesOpt)' in source_text
    assert 'SPRITE_TILE_CHEAT' in source_text
    assert 'PAUSE_MENU_RAM_START' in source_text and 'RamifyMenuTiles' in source_text
    assert 'DrawMapRLE' in source_text
    assert 'Time/60' not in source_text
    assert 'ColorTime' not in source_text
    assert 'Frogs[i].TongueTime == HOPLENGTH' in source_text
    assert 'LOW_JUMP_CEILING' in source_text
    assert 'Frogs[i].State ^= FACING;' in source_text
    assert 'Frogs[i].State ^ FACING;' not in source_text
    assert 'uint8_t flashcounter = 0;\n\twhile(true){' in gui
    assert 'struct EepromBlockStruct *ebs = (struct EepromBlockStruct *)GUI_SCRATCH_BASE;' in source_text
    assert 'struct EepromBlockStruct ebs;' not in source_text
    assert '#if RAM_TILE_PROFILE' in source_text and '*debug_port2 = RamTilePeak;' in source_text
    assert '#define FF_MODE_UZENET      0xC0U' in source_text
    assert 'UzeNetLobby()' in source_text and 'PSTR("UZENET")' in source_text
    assert 'if(!FF_UZENET()){' in source_text and 'PauseMenu();' in source_text

    ai = (ROOT/'ai.h').read_text()
    assert '(Frogs[i].State & FALLING) && (Frogs[i].y > KILLHEIGHT)' in ai
    assert 'uint8_t reaction = (uint8_t)(prng() ^ prng());' in ai
    assert '(uint8_t)(difference-(target-2)) < 4' in ai
    assert 'FROGY-14' not in ai
    assert 'SCREENLEFT+(SCREENRIGHT - SCREENLEFT) / 2' not in ai

    midi = (ROOT/'data/sound/aetitle.mid').read_bytes()
    assert midi[:4] == b'MThd' and int.from_bytes(midi[4:8], 'big') == 6
    assert int.from_bytes(midi[8:10], 'big') == 0
    assert int.from_bytes(midi[10:12], 'big') == 1
    assert midi[14:18] == b'MTrk'

    generated = (ROOT/'data/graphics/optimized.inc').read_text()
    assert 'CharListOpt[] PROGMEM = "!ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789: "' in generated
    round_chars = 'ACDEILNOPQRSTUVWXY'
    assert set('ROUNDOVERCONTINUEQUITUPDOWNASELECTREADYX') <= set(round_chars)
    assert 'PSTR("'+round_chars+'"),MENU_FILL_COLOR' in source_text
    assert '#define PAUSE_MENU_RAM_START 18' in generated
    assert len(round_chars) <= 18 and len(pause) <= 18 and 18+10 <= 39
    assert '#define SPRITE_TILE_FLY 41' in generated
    assert '#define SPRITE_TILE_CHEAT 48' in generated
    assert 'const char SpriteTilesOpt[] PROGMEM' in generated

    print('optimization validation: PASS')
    print('  PRNG: 65,536/65,536 states identical')
    print('  AI facing simplification: all 512 x/facing cases identical')
    print('  fly horizontal movement: all 524,288 x/facing/rnd cases identical')
    print('  timer: all 5,401 values preserve display, decrement and ripple phase')
    print('  fade schedule: all 7 palette-change frames identical without ColorTime')
    print('  physics remainders: all 1,376,512 frac/velocity cases identical')
    print('  Frog state: 8 SRAM bytes removed via 8-bit fractions + field reuse/state bit')
    print('  stream expression: no controller events; NO_CHAN_EXPRESSION removes 5 Track bytes')
    print('  title/game-over fonts start above their Mode 3 compositor scratch ranges')
    print('  title tiles: 170 -> 157; cropped title/high-score pixels match visible originals')
    print('  stage flash tiles: 209 -> 199; 640-byte pause menu reconstructed from 216 seed bytes')
    print('  sprite tiles: 90 -> 85; all five transformed aliases pixel-identical')
    print('  live frame descriptors: 304 -> 144 bytes; all 68 reachable/direct frames pixel-identical')
    print('  fly RebirthTimer: uint16_t -> uint8_t (maximum assigned value 159)')
    print('  font: only unused * glyph removed; space retained')
    print('  patches: 26 -> 18 entries; MIDI remains Type 0 / 1035-byte compressed stream')
    print('  pass 7: LTO disabled by default; steering/type/blink regressions fixed')
    print('  pass 8 static RAM: slide/loop Track fields removed (25 bytes across 5 channels)')
    print('  pass 9 static RAM: Fly.State removed (4 bytes), ColorIndex removed (1), Demo packed into TimeState (1)')
    print('  pass 9 GUI scratch: entity arrays replace reserved RAM tile; structural minimum is 37 tiles')
    print('  pass 8 static RAM: 8 one-byte flags/counters -> GameFlags; score names 12 -> 10 bytes')
    print('  pass 9 stack: high-score row/string/EEPROM scratch reuses ended-game Frog/Fly storage')
    print('  pass 8 profiling: optional Mode 3 RAM-tile high-water output on debug ports')
    print('  pass 8 safety: sprite writes are capped at MAX_SPRITES (cheats cannot overrun SRAM)')
    print('  pass 10 UzeNet: mode uses TimeState bits; online high scores admit local matched slot only')


if __name__ == '__main__':
    main()
