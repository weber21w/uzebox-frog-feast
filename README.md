# Frog Feast

A frog-catching arcade game for the Uzebox, by Lee Weber (D3thAdd3r).
Catch flies, chain catches, and stomp your opponent during 90-second rounds.
Play against the computer, a second local player, or a friend over UzeNet.

**[Download the latest FRGFEAST.uze](https://github.com/weber21w/uzebox-frog-feast/releases/latest/download/FRGFEAST.uze)**
· **[Latest release and notes](https://github.com/weber21w/uzebox-frog-feast/releases/latest)**

The same multiplayer-verified UZE is available from
**[uzenet.us](https://uzenet.us/api/roms/19/download)** and through the UzeNet ROM catalog.

## Play

Copy only `FRGFEAST.uze` to your Uzebox SD card, or open it in a compatible
emulator. All graphics, music, and sounds are embedded. The release is one padded
UZE containing its appended build-data payload; no separate runtime data files
are needed.

- Left/right: move. Up, A, or Y: jump; press again in the air to double jump.
- B, X, L, or R: catch flies with your tongue. Down: stomp.
- Start: confirm menus or pause local play.
- SNES/Hyperkin mouse: horizontal movement, left click to lick, right click to
  jump; vertical motion selects menu entries. Right click confirms a selection.

Online play requires the custom UzeNet UART v4 ESP firmware, saved Wi-Fi/Room
provisioning, and SPI RAM. Both consoles must use the identical ROM. Select
**UZENET** on both consoles; controller port 1 controls your assigned frog.
**B** cancels matchmaking, **A** retries, and **Start + Select** quits a match.
Each player independently selects Continue or Quit at the end of an online round.
Local play does not require SPI RAM or a network connection.

Canceling matchmaking immediately displays **CANCELING** while the bounded
connection cleanup completes. Returning to the title resets the cursor frog
position and blink timer, including storage borrowed by the network handshake.

Sound variation and title/menu animation use a separate cosmetic RNG outside
rollback snapshots. Gameplay keeps its checkpointed RNG; the in-game blink
clock also stays there because the computer opponent uses it for decisions.
Every fly slot consumes one random draw per tick, even while inactive. Catch
cooldowns and spawn sides no longer consume draws or alternate a shared side
flag, so catching one fly cannot change the other flies' random trajectories.

Online controls normalize equivalent X/B and R/L inputs and remove Select when
Start is absent before prediction. Real movement and attack corrections still
replay the correction window. Distance alone does not make a correction safe to
ignore: the opponent's own movement and button-edge history still need repair.
Fly isolation prepares for narrower repairs without risking divergent scores.

## Build from source

The required kernel, AVR network client, and asset/packaging tool sources are
pinned in `vendor/`, so this repository builds independently of other checkouts.
On Debian/Ubuntu, install the AVR and host toolchains:

```sh
sudo apt-get install make gcc-avr avr-libc binutils-avr g++ python3
make -C default -j2
```

The result is `default/FRGFEAST.uze`. AVR-GCC **5.4.0** is the tested compiler;
the default network build uses **61,322 of 61,440 application flash bytes** and
**3,868 static SRAM bytes**. Larger builds are rejected before packaging.
LTO is disabled because this compiler produces problematic links with this kernel.

Useful variants:

```sh
make -C default WITH_UZENET=0   # Local-only build
make -C default INPUT_DELAY=1  # One-frame online input delay (default: two)
make -C default                # Restore the default network build
```

The default online build supports four-frame rollback and keeps background video
visible during replay. Build configuration changes automatically rebuild objects.
`make -C default clean` removes intermediate files; host tools rebuild as needed.

## Validate

```sh
make -C default validate-randomness validate-uzenet validate-uzenet-uart validate-mouse validate-optimization validate-package
python3 tools/test_ui_emulator.py /path/to/cuzebox
```

Host checks, local gameplay/UI, and waiting-lobby artwork checks pass. Network
rounds now show the normal winner/score screen, local qualifying name entry, and
the high-score table before Continue/Quit. Both consoles wait for score entry to
finish, including when one player takes more than 15 seconds. Canonical game
state is preserved in a separate 64-byte SPI RAM scratch area while these local
screens use entity storage. The eight rollback slots remain intact.

Paired tests cover a full match plus qualifying score entry followed by Continue
and Quit, with an 18-second name-entry delay on one console. See
[postgame validation](validation/postgame-20261214.json). Earlier multiplayer
measurements remain in [the original validation](validation/online-20261214.json).

[RNG and input-filter validation](validation/randomness-20261214.json) records
the current ROM's paired tests. The host checks exercise the actual C RNG/fly
routines over 40,000 ticks and all 65,536 controller words. In a paired AVR
alias-noise comparison, normalization reduced restores from 19 to 1 and replayed
ticks from 23 to 2. This isolates equivalent-button noise; it does not measure
an overall movement-latency improvement. Additional paired tests use different
cosmetic seeds and sound preferences on each console.

Run the paired test using the same directly provisioned TLS fixture as Bone
Shakers, with actual AVR execution, SPI RAM, UART-v4 firmware endpoint, and a
private TLS/UDP Room:

```sh
python3 tools/test_online_native.py --emulator-root /path/to/cuzebox-source \
  --uzenet-root /path/to/uzenet-source --skew --quit-after 350
python3 tools/test_online_native.py --emulator-root /path/to/cuzebox-source \
  --uzenet-root /path/to/uzenet-source --skew --quit-after 0
python3 tools/test_online_native.py --emulator-root /path/to/cuzebox-source \
  --uzenet-root /path/to/uzenet-source --skew --round-flow continue
python3 tools/test_online_native.py --emulator-root /path/to/cuzebox-source \
  --uzenet-root /path/to/uzenet-source --skew --round-flow quit
```

These tests require a host C compiler, OpenSSL development libraries/tools, and
permission to bind localhost sockets. They use temporary mutual TLS certificates
and the Room's identity authorization test hook. The fixture supplies an already
open TLS connection, exercising the game independently of the full emulator's
saved-ESP-connection startup. The tested CUzeBox source checkout was
`cuzebox-ex-web-merge-20261208`. Logs and results are saved under
`build/native-online-*/`. Physical hardware and public-Room gameplay remain
untested.

The UI check needs a CUzeBox build with its JSON debug API. The older
`test_rollback_emulator.py` additionally tests the full emulator's saved ESP
connection, whose startup did not open the TLS tunnel in this environment.
See [UzeNet development notes](UZENET_DIRECT_PIPE.md) for that harness and earlier
measurements; historical results describe the builds named there.

Packaging uses Packrom's `dependency=` support to append a build manifest after
the 512-byte header and 60 KiB program area. The packager verifies the program
CRC, erased-byte padding, dependency length, and embedded SHA-256 before replacing
the output. Release assets keep the name `FRGFEAST.uze` so the latest-download
link above continues to work when a newer GitHub release is published.

## License

Frog Feast and the GPL components are distributed under [GPL-3.0](LICENSE).
Vendored components retain their original notices; the MIDI library's license
is in [vendor/midiconv/LICENSE.txt](vendor/midiconv/LICENSE.txt).
