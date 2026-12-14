# Frog Feast

A frog-catching arcade game for the Uzebox, by Lee Weber (D3thAdd3r).
Catch flies, chain catches, and stomp your opponent during 90-second rounds.
Play against the computer, a second local player, or a friend over UzeNet.

**[Download the latest FRGFEAST.uze](https://github.com/weber21w/uzebox-frog-feast/releases/latest/download/FRGFEAST.uze)**
· **[Latest release and notes](https://github.com/weber21w/uzebox-frog-feast/releases/latest)**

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

## Build from source

The required kernel, AVR network client, and asset/packaging tool sources are
pinned in `vendor/`, so this repository builds independently of other checkouts.
On Debian/Ubuntu, install the AVR and host toolchains:

```sh
sudo apt-get install make gcc-avr avr-libc binutils-avr g++ python3
make -C default -j2
```

The result is `default/FRGFEAST.uze`. AVR-GCC **5.4.0** is the tested compiler;
the default network build uses **61,416 of 61,440 application flash bytes** and
**3,871 static SRAM bytes**. Larger builds are rejected before packaging.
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
make -C default validate-uzenet validate-uzenet-uart validate-mouse validate-optimization validate-package
python3 tools/test_ui_emulator.py /path/to/cuzebox
```

For this release, host checks and the packaged-ROM UI/local-play emulator check
passed. The paired online test could not establish the emulator's saved Room TLS
tunnel and did not reach gameplay; online gameplay and physical hardware remain
unverified.

The UI check needs a CUzeBox build with its JSON debug API. The paired network
harness additionally needs the CUzeBox source tree and a local UzeNet server
source tree; see [UzeNet development notes](UZENET_DIRECT_PIPE.md). Historical
measurements in those notes describe the builds named there.

Packaging uses Packrom's `dependency=` support to append a build manifest after
the 512-byte header and 60 KiB program area. The packager verifies the program
CRC, erased-byte padding, dependency length, and embedded SHA-256 before replacing
the output. Release assets keep the name `FRGFEAST.uze` so the latest-download
link above continues to work when a newer GitHub release is published.

## License

Frog Feast and the GPL components are distributed under [GPL-3.0](LICENSE).
Vendored components retain their original notices; the MIDI library's license
is in [vendor/midiconv/LICENSE.txt](vendor/midiconv/LICENSE.txt).
