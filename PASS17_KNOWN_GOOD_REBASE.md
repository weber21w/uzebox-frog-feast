# Pass 17: known-good rebase + build-configuration guard

Pass 17 deliberately returns runtime source to the pass-13 39-RAM-tile baseline.
The pass-15/16 high-score font experiment is removed because hardware reported a
black screen immediately after the intro.

The only new change is a Makefile configuration stamp. `RAM_TILES_COUNT` is a
Mode-3 ABI setting: both the kernel and game must be compiled with the same value.
Changing `RAM_TILES`, UART, UzeNet, mouse deadzone, or another `KERNEL_OPTIONS`
setting now updates `.frogfeast-build-config`, forcing all objects to rebuild even
when `make clean` was omitted.

Default remains `RAM_TILES=39`. High-score font optimization will be retried only
after this baseline is confirmed on hardware.
