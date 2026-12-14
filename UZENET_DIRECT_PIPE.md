# FrogFeast Uzenet rollback (UART v4)

Choose **UZENET** on both consoles, using identical ROMs and the custom ESP
firmware used by SFA2. Controller port 1 controls the assigned frog; mouse
controls still work. **B** cancels matchmaking, **A** retries, and
**START + SELECT** quits a match. The local pause menu is disabled online.

Online play now requires SPI RAM. Local play does not. The ESP still owns
Wi-Fi, authenticated Room matchmaking, input prediction, reliability, and
input history. The AVR owns simulation, snapshots, and replay.

## Build and hardware

Use the existing SFA2 ESP setup: 115200 baud, PA7 to ESP GPIO0 with its 3.3 V
pull-up, and PD3 to reset. SPI RAM uses PA4 for chip select and the shared SPI
bus; SD chip select is PD6. The ROM issues SD CMD0 at low speed to enter SPI
mode, leaves the card idle and deselected, tests RAM, and selects sequential
RAM access. It does not mount or read a filesystem. An absent SD card is fine.
A failed RAM probe stops online play (the generic connection-error screen).

```sh
cd /mnt/c/uzebox-master/demos/FrogFeast/default
make                              # Four-frame rollback, two-frame delay, visible replay
make INPUT_DELAY=1                # Alternative one-frame delay
make ROLLBACK_BLANK=1              # Optional faster repair with visible flashes
make WITH_UZENET=0                # Local-only ROM, no SPI RAM requirement
make                              # Restore defaults
```

`UZENET_FIRMWARE` defaults to `../../../../uzenet-master/custom-firmware`.
Configuration stamps rebuild objects when options change. The compatibility
fingerprint includes these settings, so both consoles must use the same build.
The packager now depends on the generated HEX file and rejects images larger
than the 61,440-byte bootloader limit, rather than publishing a truncated ROM.

## State and replay

- START selects fixed delay 2 (or 1), rollback window 4, two seats, two-byte
  input words, redundancy, and deferred replies. Both returned pad words are
  used, including delayed local input. If the window fills, the ESP stalls.
- `FrogState` is exactly 64 bytes: two frogs, four flies, old/current inputs,
  RNG, timer, game flags, and a terminal counter. Eight slots occupy SPI RAM
  addresses 0–511. Four prior states and the current boundary are retained;
  extra slots allow hashing an older confirmed state. There is no SRAM copy
  buffer. The initialization probe also touches addresses elsewhere in RAM.
- A REPAIR validates its suffix and count against the local frame index,
  restores the preceding snapshot, then consumes REPLAY_READ/REPLAY_NEXT.
  Each replay step overwrites its corrected snapshot. Replay does not advance
  the ordinary frame index or submit new input. Corrections received during
  replay may produce another repair through the normal firmware protocol.
- `FrogStep` is shared by normal play and replay. Rendering no longer advances
  gameplay RNG. Sound arguments still consume their deterministic randomness,
  but replay suppresses sound triggers and sprite preparation. Only the final
  corrected state is drawn. Already-played speculative effects cannot be undone.
- Every 64 frames, the explicit frame/hash CHECK hashes a confirmed SPI state
  five completed steps behind the current state, including the terminal flag.
  Local music/sound preferences are masked out. Compact lockstep CHECK is not
  used with prediction.
- A quit or end-of-round freezes gameplay, then completes five further grants
  so the terminal frame is outside the prediction window. Both consoles submit
  that confirmed terminal hash and wait for matching hashes from both seats
  before END and the score screen. This avoids trying to enter a barrier with
  newer speculative grants. Errors fail closed; no partial predicted result is
  accepted as a completed match.

By default, rollback keeps the background visible and suppresses sprites while
the simulation repairs itself. It does not draw intermediate replay states.
The online frame-wait loop pumps UART and executes pending replay steps before
the next VSync; ordinary live steps still require that boundary. Sprites are
re-enabled after drawing the repaired state. `ROLLBACK_BLANK=1` retains the
full-screen diagnostic option, restoring video at the next VSync boundary.

The default picture is now 25 rows / 200 scanlines, centered at line 32.
VRAM stays 26 rows so the original compressed maps remain safe to unpack.
The old bottom HUD row is copied to the top: timer, separator and both scores
remain visible without taking a row from the playfield. This saves eight
rendered scanlines (about 0.51 ms per field).

Credits now appear once at startup, fade in, hold for two seconds (or a fresh
button press), fade out, then hand off to the title's asynchronous fade-in.
The intro advances one tick per field while input/UART service continues.
The title menu contains only 1 PLAYER, 2 PLAYERS and UZENET.

Updated build: 61,204 flash bytes (236 bytes free), 3,869 static SRAM bytes.
Host tests cover both replay video policies, and linked UART timing, mouse,
logic/assets equivalence, plus the packaged-ROM credits/title/HUD/local-play
emulator checks passed. New physical hardware and paired-network timing tests
are still pending. The following timing measurements and release evidence
refer to the earlier 26-row build.

## Cycle and memory measurements

These are emulator measurements at 28,636,360 Hz with video, five-channel
audio, real firmware UART replies, and SPI RAM emulation. They are observed
cases, not an exhaustive worst-case execution-time proof.

| Measurement | Observed cycles | Approximate time |
|---|---:|---:|
| Normal logic, 300-frame exercise, maximum including interrupts | 3,438 | 0.120 ms |
| Replayed logic with visible scanlines disabled | 1,188–2,203 per step | 0.041–0.077 ms |
| SPI restore, visible-video build, including wrapper and interrupts | 1,585 | 0.055 ms |
| Replay completion, including snapshot write and NEXT submission | 1,894–2,213 per step | 0.066–0.077 ms |
| Four-step repair with blanking, restore through final replay reply | 390,454–401,057 | 13.6–14.0 ms |
| Four-step repair with video visible, two-frame-delay variant | 1,009,302–1,020,186 | 35.2–35.6 ms |
| Four-step repair with video visible, one-frame-delay variant | 1,429,481 | 49.9 ms |

The one-frame-delay visible-video sample included a 382,545-cycle interval
interrupted by video rendering. Game logic itself is inexpensive; UART round
trips competing with video account for much of the catch-up time. Batch timings
exclude the wait before REPAIR is noticed and optional final VSync alignment.
Different input trajectories and interrupt phases mean these are not identical
workload microbenchmarks. Use `--measure --skew` below to reproduce timings.

Default ROM: **61,430 flash bytes**, **10 bytes free** below the application
limit; **3,867 static SRAM bytes**, leaving **229 bytes** gross for stack.
The visible-video variant uses 61,392 flash bytes, leaving 48 bytes. The snapshot
ring uses 512 external RAM bytes. Internal SRAM increased by eight bytes over
the preceding lockstep build.

The initial implementation used 62,216 flash bytes. Shared AVR compiler
prologues recovered 438 bytes. Replacing filesystem-oriented SD initialization
with the required SPI-mode entry recovered another 366 bytes in that build.
Deriving the palette from time and simplifying quit handling recovered further
space. Graphics, music, and sound samples were retained. `SPIRAM_RELAX_GUARD`
preserves the assembly driver's minimum SPI timing under linker relaxation.

## Validation

```sh
cd default
make validate-uzenet validate-uzenet-uart validate-mouse validate-optimization
cd ..
python3 tools/test_rollback_emulator.py EMULATOR EMULATOR_SOURCE
python3 tools/test_rollback_emulator.py EMULATOR EMULATOR_SOURCE \
  --quit-after 52 --measure --skew
```

`test_room_emulator.py` forwards to the new rollback test. The host test checks
1,040 grants and 312 replayed steps, including suffix/tag wrap, retries,
malformed repairs, CHECK backpressure, timeouts, and terminal agreement.
The linked UART test verifies the 28-cycle receiver and 2,048 dirty-audio/TX
pointer cases. Mouse timing and lossless graphics/music checks also pass.

Paired emulator tests use private Identity/Room services, mutual TLS,
authenticated UDP, and the real UART v4 endpoint. Confirmed SPI snapshots are
compared; speculative current states are deliberately not compared. `--skew`
periodically holds one emulator back to force real firmware prediction and
four-frame repair. `--measure` records CPU-cycle intervals, including any
interrupts inside them. Both peers must agree on final state and terminate.
Tests watch a 16-byte guard above static SRAM and check UART error counters.

Evidence is saved in `build/network-room/<timestamp>/result.json`. Hardware,
electrical SPI timing, real Wi-Fi jitter, and exhaustive stack depth still
need testing on consoles. The shared kernel and ESP firmware are unchanged.

Final evidence (2026-10-23):

- `build/network-room/20261023-132038/result.json`: complete match, 5,406
  steps per console, 86 matching checkpoints, scores 2 and 8.
- `build/network-room/20261023-133534/result.json`: packaged default-blanking
  ROM, four-frame repair in 401,057 cycles (14.0 ms), subsequent one-frame
  repair, matching confirmed snapshots, and coordinated quit.
- `build/network-room/20261023-132734/result.json`: previous visible-video ROM, forced
  four-frame repair followed by another one-frame repair, 55 matching confirmed
  snapshots, and coordinated quit. SPI restores took 1,275 and 1,585 cycles.
- `build/network-room/20261023-131244/result.json`: earlier blanking build,
  four-frame repair and safe VSync-aligned rendering restoration.
- The full match preceded the final UART teardown retry fix; that fix passed
  the host regression and the packaged-ROM repair/quit run. All listed runs
  reported zero UART errors and preserved the 16-byte stack guard.
- `build/rollback-validation.json` records ROM hashes and the evidence used.
  Regenerate it with `python3 tools/summarize_rollback.py` after a default build
  and successful emulator testing.

Historical packaged ROM SHA-256:
`5a52c270ef566e4a327300771f0ab41a0bb42a5b53d268f080e89b2516aabe74`.

## Lobby video fix (2026-10-25)

The published ROM's whole-picture flicker was reproducible immediately after
UART startup, with no rollback running. `UzeNet_Pump` masked interrupts across
the receive-count and flow-control calls, delaying HSYNC. It now leaves video
interrupts enabled and only resumes reception after observing an empty ring.
An intervening ISR can admit at most 13 ESP tail bytes plus two hardware bytes;
another burst after resuming still fits within the 31 usable ring slots. The
host test covers all 256 combinations of these two bursts, and the linked-code
check rejects interrupt masking in the pump.

`build/lobby-video-published-20261025-012233/result.json` records black lobby
frames and frame intervals from 2,730 to 487,550 CPU cycles. The fixed ROM in
`build/lobby-video-current-20261025-012605/result.json` holds the logo unchanged,
keeps 200 visible lines, never enters replay, and has 476,638 cycles per frame
through all 90 sampled frames. Intro, asynchronous title fade, top-row HUD and
local gameplay also pass on the packaged ROM. These are emulator observations;
physical hardware still needs verification.

The packaged release also passed
`build/network-room/20261025-013122/result.json`: 308 steps per player,
303 matching confirmed checkpoints, five four-frame and five one-frame repairs,
zero UART errors, preserved stack guards, and coordinated quit. This is a
forced-repair/quit test, not a complete timed round.

Published as catalog build `4000996201` (network compatibility fingerprint),
ROM SHA-256 `c820a1e9258ccf70b57f2fbf370c3f89c5051959c61f2a8fcfa2c7a6452590f0`.
Deployment evidence and the previous catalog record are retained in
`build/release-video-20261025/`; both players must update together.

## Network diagnostics and impairment (2026-10-25)

Diagnostics use the published ROM unchanged: no additional AVR flash, SRAM or
runtime instructions. `tools/test_rollback_emulator.py --diagnostics` captures
repair frequency/length, repair elapsed cycles and completed-step intervals.
`--measure` additionally measures logic, snapshot restore and completion work.
`--balanced` advances the peer with less elapsed emulated time first, bounding
unintentional clock skew to about one video field. Do not treat the older
intentional `--skew` fixture as a realistic latency measurement.

The private emulator's `tools/network_probe.inc` delays incoming UDP using
emulated milliseconds and injects seeded packet loss. Both Room and direct-peer
datagrams pass through it; TCP remains unimpaired. The emulator's ordinary
serial impairment settings do not cover this path. No shared emulator or
production service source is modified. Queue overflow is a test failure.

To reproduce with an isolated copy of the cycle-scheduled CUzeBox emulator:

```sh
python3 tools/install_network_probe.py /tmp/frog-network-probe
make -C /tmp/frog-network-probe TSYS=linux FLAG_OPENSSL=1 -j4
python3 tools/test_rollback_emulator.py /tmp/frog-network-probe/cuzebox EMULATOR_SOURCE \
  --quit-after 160 --diagnostics --balanced
python3 tools/test_rollback_emulator.py /tmp/frog-network-probe/cuzebox EMULATOR_SOURCE \
  --quit-after 160 --diagnostics --balanced --delay-ms 25 --jitter-ms 10 --loss-per-mille 10
python3 tools/test_rollback_emulator.py /tmp/frog-network-probe/cuzebox EMULATOR_SOURCE \
  --quit-after 160 --diagnostics --balanced --delay-ms 50 --jitter-ms 20 --loss-per-mille 30
python3 tools/summarize_network.py REPORT_JSON [REPORT_JSON ...]
```

`EMULATOR_SOURCE/tools` supplies `uzenet_local.py` and its dependencies;
`tools/network_services.py` adapts its private server build to current audit
linkage and OpenSSL 1.1. Hosts without AVR tools can use `--symbols` with an
export from the exact ELF and its matching `build/ui-flash.bin`.

Results are collected in `build/network-diagnostics.json`. Each balanced run
completed 168 steps on each player, matched 163 confirmed checkpoints, kept
the 16-byte stack guard intact, reported zero UART errors and quit cleanly.
Repair counts below combine both consoles; delay is per receiving endpoint.

| Added one-way delay / jitter / loss | Repairs | Replayed steps | Largest repair | Longest completed-step gap |
| --- | ---: | ---: | ---: | ---: |
| None | 1 | 1 | 1 | 49.9 ms |
| 25 ms / ±10 ms / 1% | 22 | 31 | 2 | 50.0 ms |
| 50 ms / ±20 ms / 3% | 42 | 84 | 4 | 99.9 ms |

The mild and heavier fixtures actually dropped 18 of 1,513 and 49 of 1,784
incoming packets respectively; random samples need not exactly match the
configured probability. Neither impairment queue overflowed. Sources:
`20261025-181319-527587`, `20261025-181319-033893`, and
`20261025-181319-309095`, beneath `build/network-room/`.

The separate cycle profile in `20261025-180921` measured four-frame repairs
at 35.65–35.85 ms with video visible. Replayed logic steps were 1,298–2,511
cycles (0.045–0.088 ms); restores were 1,275–1,585 cycles (0.045–0.055 ms).
The stress fixture measured four-frame repairs at 35.50–35.92 ms. These numbers
point to video/serial scheduling and replay handshakes as the larger cost,
rather than the game logic itself. Keep two-frame input delay for now. The next
experiment should batch the up-to-four replay input records into one reply,
then acknowledge the completed repair once, with retry and ordering tests.
That requires a coordinated AVR/firmware protocol change and is not implemented
by these diagnostics.

These are short scripted tests, not sustained real-time or console validation.
Completed-step gaps include VSync, rendering, repair and input waits; they are
not direct input-to-display latency measurements. Host socket ordering can
vary even though each receiver's loss generator has a fixed seed. The live ROM
remains the already published video-fix build.

## Sprite-only repair and useful video waits (local experiment)

The online loop now pumps networking while waiting for the next video boundary
and can restore/replay immediately during that wait. Live steps remain limited
to one per video field. Repair disables sprite compositing while retaining the
200-line background; drawing the repaired state restores sprite visibility.
Local play keeps its ordinary VSync wait. Full scanline blanking remains an
explicit profiling option, with its field-boundary restore guard.

The first build passed the UI/local-play checks and two paired emulator runs:
`20261025-182201-947539` (forced repairs) and `20261025-182201-947439`
(50 ms one-way delay, ±20 ms jitter, 3% loss). The latter completed 168 steps
per player and matched 163 confirmed checkpoints. It checked sprite suppression,
200 visible lines, no duplicate live step within a field, zero UART errors,
preserved stack guards and coordinated quit. Of 44 repairs, 43 started during
the video wait. The network probe dropped 50 of 1,855 packets without overflow.

This did **not** improve repair elapsed time: four-frame repairs took about
47–49 ms, versus 35–36 ms in the baseline above. Keeping background scanout
still consumes CPU, and per-step replay communication remains a cost. Do not
describe sprite suppression as equivalent to the CPU savings of blanking.
Detailed results are in `build/repair-wait-diagnostics-first.json`.

The final optional-blanking guard constant-folds away in the default build;
`build/repair-wait-equivalence.json` confirms that only four compatibility-ID
bytes changed from the tested first build. Final ROM SHA-256:
`13d9c73141ac0105b72338f44870d643af72bdec30be9070793fccd0ebbee6e8`.
Flash is 61,204 bytes (236 below the 61,440-byte application limit), with
3,869 bytes static SRAM. This experiment has not been published and has not
been tested on physical hardware.

Final-ROM startup validation remains unresolved: fresh-service runs
`20261025-182915-135112` and `20261025-183413-722506` both authenticated the
two clients but timed out in NET_CONNECT before gameplay, with zero received
UDP probe packets and zero UART errors. The earlier first-build gameplay
results therefore do not establish that the final packaged ROM is ready to
release. The cause of this startup failure has not been established.

## Endpoint and video instrumentation (2026-10-25)

`tools/install_endpoint_trace.py` adds at most 2,048 metadata-only log lines
per emulator process in a private `/tmp/` source copy. It records START,
control-send sizes/results, ticket status, client state/error, and replay
command/reply timing. It does not log keys, certificates, or packet payloads.
Rebuild that private emulator with OpenSSL enabled after installation.
`test_rollback_emulator.py --measure-video` measures `sub_video_mode3` only
inside repairs using debugger breakpoints. Neither changes the AVR ROM.
The harness also retains bounded startup-state events and exact ROM/emulator
hashes on failure, so subsequent startup failures can be compared accurately.

The exact final ROM above passed three fresh paired tests, each with 60 steps
per player, 55 matching confirmed checkpoints, intact stack guards, zero UART
errors and coordinated quit:

| Evidence directory under build/network-room | Instrumentation | Four-frame repair |
| --- | --- | ---: |
| 20261025-194459-828770 | Endpoint trace | 46.97 ms |
| 20261025-194609-042904 | Uninstrumented cycle emulator | 46.37 ms |
| 20261025-194746-738299 | Endpoint trace plus video breakpoints | 35.32 ms |

In the last run, two background scanouts consumed 731,474 cycles / 25.54 ms,
about 72% of the four-frame repair. A two-frame repair took 30.26 ms, including
25.55 ms of scanout. The largest measured replay logic step was 2,515 cycles
(0.088 ms); the largest restore was 1,584 cycles (0.055 ms). These elapsed
measurements must not be treated as a controlled speed comparison: peer socket
scheduling and breakpoint placement affect when a repair begins in the field.
The same sprite-only ROM can take about 35 ms or 47 ms depending on alignment.

The first trace shows REPLAY_READ followed by four REPLAY_NEXT commands at
9069, 9083, 9086, 9100 and 9103 emulated ms. Every command received an immediate
successful endpoint result in the same millisecond; the long gaps precede
the next UART command. This identifies background video and serial round trips
as the optimization targets, rather than server processing or game logic.
Batching the four replay input records with one completion acknowledgement
would remove serial exchanges; it remains a proposed coordinated protocol
change, not an implemented or measured improvement.

Startup succeeded both with and without tracing. The earlier recorded failure
was a UART backend error (reply `b1 01 10 04`), after authentication and before
any observed UDP input. Old captures lack the underlying ESP client error and
emulator hash, so its root cause cannot be established from those captures.
Rebuilding/tracing is not proven to have fixed it. The new instrumentation is
intended to preserve those details if it recurs. Nothing was published.
Derived timing data: `build/endpoint-timing-summary.json`.

## Shared replay burst (2026-10-26)

The coordinated firmware/client change proposed above is now implemented.
On REPAIR, FrogFeast requests source 1 of UART BURST (36), with its repair count
and a 16-byte input budget. All four two-player input sets fit in the existing
reply buffer. Resimulation reads that immutable reply directly, saves each SPI
RAM snapshot, and sends one BURST_ACK (37) containing the exclusive end suffix.
There are two UART transactions per repair instead of REPLAY_READ plus one
REPLAY_NEXT per step. The final ACK is retried using the existing transaction
cache; live input cannot overwrite the replay buffer before completion.

Sprite suppression and repair during the video wait remain the default.
Background scanlines are retained. This does not increase the replay window,
change input delay, or grant multiple live simulation ticks within a field.
The migrated ROM requires the new endpoint in both firmware and emulator;
older games can continue using the original endpoint operations.

Flash is 61,296 bytes (144 below the application limit), up 92 bytes. Static
SRAM remains 3,869 bytes. The escaped-reply host fixture passes both blanking
policies, including suffix/tag wrap, 312 replay steps and flow-control races.
Linked UART/mouse timing and optimization checks also pass.

Paired ROM run `build/network-room/20261026-021736-841955/result.json` completed
108 steps per player with 103 matching confirmed snapshots. Its three four-frame
repairs took 869,060-875,439 cycles (30.35-30.57 ms), including approximately
731,450 cycles / 25.54 ms of background scanout. Earlier single-record samples
were approximately 35-47 ms; field alignment and debugger scheduling prevent
treating these as a controlled, universal speedup.

The balanced 50 ms delay, +/-20 ms jitter and 3% loss fixture
`build/network-room/20261026-022226-013622/result.json` completed 168 steps per
player with 163 matching checkpoints. Of 42 repairs, 40 began during the video
wait. UART errors and impairment queue overflows were zero; the 16-byte stack
guards survived and both peers completed coordinated quit.

Current ROM SHA-256:
`787dff745857bf433277be1159e1f0be7ee4d4416d88d28f8fce43a523430d27`.
`build/shared-burst-validation.json` records the linked artifacts and checks.
Nothing in this change was published or tested on a physical console.


## Bottom HUD, names and round choices (2026-10-26)

Scores now occupy the outer parts of visible row 24; the clock uses columns
14-17 between the lily pads. Row 0 retains the original leaves. Physics and
200-line scanout are unchanged. The initial online match displays both firmware
profile names for approximately two seconds before the start barrier, with
16-character uppercase names rendered using the existing compressed font.
The native endpoint has no profile provider and returns PLAYER 1/2; the web
endpoint supplies its authenticated profile through `us_profile_read`.

After time expires, each player uses Up/Down to select CONTINUE or QUIT and
A/Start to confirm. Both Continue votes reset the deterministic game state
inside FrogStep, retaining the same session and monotonically increasing frame
sequence. Either Quit vote completes terminal agreement and returns both
players to the title. Votes use the normal rollback input stream and existing
snapshot fields; only one presentation byte was added to static SRAM. Held
buttons require a new edge. The READY display is cleared when rollback retracts
a predicted vote. START+SELECT remains the immediate gameplay exit chord.

Only artwork exclusively in the already-invisible 26th row was removed:
11 title tiles and 6 high-score tiles, saving 1,088 tile bytes plus map bytes.
The generator and validator compare retained pixels to the original assets.
Flash is 61,420 bytes, leaving 20 bytes below the 61,440-byte application limit;
static SRAM is 3,870 bytes. A full 39-glyph 8bpp flash font would require 2,496
bytes versus 312 compressed glyph bytes, so it still does not fit. Menus and
names use RAM-expanded glyphs while sprites are hidden.

Validation: local intro/title/HUD emulator, visible-art equivalence, the UART
host fixture including a delayed 16-character name reply, and linked 28-cycle
UART timing pass. Paired fixtures shorten the first round to one second at the
initial snapshot without changing the ROM, then exercise staggered votes.
Continue completed 408 steps with 403 matching confirmed snapshots. A second
Continue run with 35 ms one-way delay and +/-10 ms jitter exercised three
repairs (including menu and rematch input) with the same 403 matching snapshots.
Those runs precede the final four-byte PA7 release-before-name-retry-wait fix.
The final-ROM Quit fixture completed 248 steps and 243 matching checkpoints,
asserted the first vote waited for the second player, and exited both peers.
All passed with zero UART errors and intact 16-byte stack guards.

Evidence: `build/hud-round-validation.json`, linked result paths within it,
`build/ui-emulator/`, and the paired fixtures' name/menu screenshots.
Current ROM SHA-256: `c4e883dbe0adfcc3218b43813b87c9fba410d85aaa8f6a7e563415181ec0ae2b`.
No public deployment or physical hardware testing was performed.


## Reused menu border (2026-10-26)

The online result screen now uses the existing pause-menu border and fill.
It occupies columns 1-28, rows 6-19, leaving the bottom scores/timer visible.
The redundant score copies inside the result panel were removed. A restricted
18-letter font occupies RAM tiles 0-17; menu graphics occupy 18-27. The same
menu base is used by local pause, whose smaller font remains disjoint. Clearing
cursors or READY text restores the menu fill rather than stage tiles.

DrawMenu now fills each row with its left/middle/right tiles, sharing the
routine without duplicating coordinate calculations. No new graphic assets or
static SRAM were added. Flash is exactly 61,440 bytes; static SRAM remains 3,870.

The local pause/HUD emulator test and paired online menu test pass. The border
and lettering were inspected from a complete-field screenshot; snapshots at
instruction breakpoints can capture an unfinished black video buffer.
Font/menu separation and existing asset validation pass. The paired test
completed 248 steps per peer, with 241 matching checkpoints,
zero UART errors and intact stack guards. Evidence: `build/border-validation.json`.
Current ROM SHA-256: `bf7e28c75151a56ab744b8c9d746f843c1bda001f3d8999288a23f10356fa06e`. Not published or hardware-tested.
