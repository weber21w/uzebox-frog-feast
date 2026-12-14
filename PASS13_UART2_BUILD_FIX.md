# Pass 13: UzeNet UART=2 build fix

The pass-12 UzeNet profile selected `-DUART=1`. With FrogFeast's Mode 3,
`SOUND_CHANNEL_5_ENABLE=1` PCM configuration, that causes the kernel HSYNC cycle
budget check to fail while assembling `uzeboxVideoEngineCore.s`.

The UzeNet profile now uses:

    -DUART=2 -DUART_RX_BUFFER_SIZE=32 -DUART_TX_BUFFER_SIZE=8

`UART=2` is the half-duplex UART mode used when PCM/audio output and serial I/O
need to coexist. The local `WITH_UZENET=0` build still does not enable UART.

No game, mouse, UzeNet protocol, audio, or RAM-tile logic changed.
