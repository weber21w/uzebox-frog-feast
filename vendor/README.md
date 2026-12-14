# Pinned build dependencies

These source snapshots make the game build from a standalone checkout.
Original copyright and license notices remain in the source files.

- `kernel/`: Uzebox kernel, including Mode 3, SPI RAM, stream music, and the
  patch-command dispatch fix required by Frog Feast. Snapshot from the local
  `uzebox-master/kernel` used for this release.
- `uzenet/`: the custom UzeNet UART v4 minimal AVR client, cancellation helper,
  and portable framing implementation. Snapshot from `uzenet-master/custom-firmware`.
  This is the AVR build dependency, not the ESP firmware image.
- `packrom/`: Packrom with dependency append/padding support and extended UZE
  metadata, from `uzebox-master/tools/packrom`.
- `midiconv/`: Uzebox MIDI stream converter and its MIDI library sources, from
  `uzebox-master/tools/midiconv`; see `midiconv/LICENSE.txt`.
- `mconvert/`: Uzebox music stream compressor, from `uzebox-master/tools/mconvert`.

Snapshots were collected for the December 14, 2026 release. Git records their
exact source contents. Generated binaries live under `build/bin/` and are ignored.
