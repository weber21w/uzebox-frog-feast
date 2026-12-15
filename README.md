# Frog Feast

Catch flies, chain catches, and stomp your opponent in 90-second rounds.
For Uzebox, by Lee Weber (D3thAdd3r). Supports computer, local two-player,
and UzeNet opponents.

**[Download the latest FRGFEAST.uze](https://github.com/weber21w/uzebox-frog-feast/releases/latest/download/FRGFEAST.uze)**
· [uzenet.us](https://uzenet.us/api/roms/19/download)

Copy only `FRGFEAST.uze` to your SD card or load it in an emulator. Graphics,
music, sounds, and the appended data payload are included in this single padded
cartridge; no separate runtime data files are needed.

## Controls

- Left/right: move. Up, A, or Y: jump; press again in the air to double jump.
- B, X, L, or R: lick. Down: stomp. Start: confirm or pause local play.
- Mouse: horizontal movement, left click to lick, right click to jump/confirm;
  vertical movement selects menu entries.
- Online: select **UZENET**; B cancels matchmaking, A retries, and
  Start + Select quits a match. Scores and local name entry precede Continue/Quit.

Online play requires **128 KB SPI RAM**, the custom **UzeNet UART v4 ESP
firmware**, and saved Wi-Fi/Room provisioning. Both consoles must use the same
ROM. In an emulator, enable the equivalent ESP and 128 KB SPI RAM hardware.
Local play needs neither network hardware nor SPI RAM.

## Build

Build dependencies are included under `vendor/`. The tested AVR compiler is
**AVR-GCC 5.4.0** (available in Debian 12/bookworm).

```sh
sudo apt-get install make gcc-avr avr-libc binutils-avr g++ python3
make -C default -j2
```

The output is `default/FRGFEAST.uze`. Use `make -C default WITH_UZENET=0` for a
local-only build; run `make -C default` to restore the default online build.
`make -C default clean` removes generated files.

GitHub Actions builds from source on every push and pull request. Successful
builds on `main` publish `FRGFEAST.uze` as the latest GitHub release, keeping the
download link above current. The workflow can also be run manually on `main`.

## License

[GPL-3.0](LICENSE). Vendored sources retain their copyright notices and licenses;
see [vendor/README.md](vendor/README.md).
