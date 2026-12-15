# Build dependencies

Required source snapshots are included so Frog Feast builds independently:

- `kernel/`: Uzebox Mode 3, audio, controller, and SPI RAM code, from
  `uzebox-master/kernel`, including Frog Feast's required kernel fixes.
- `uzenet/`: custom UzeNet UART v4 AVR client and cancellation helper, from
  `uzenet-master/custom-firmware`. ESP firmware is installed separately.
- `packrom/`: Uzebox Packrom with single-file dependency append/padding support.
- `midiconv/`: Uzebox MIDI converter and MIDI library; see
  [midiconv/LICENSE.txt](midiconv/LICENSE.txt).
- `mconvert/`: Uzebox music stream compressor.

Original copyright/license notices remain in these sources. The snapshots were
collected on December 14, 2026; repository history identifies their contents.
