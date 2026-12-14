# Pass 18: Makefile default-goal fix

Pass 17 added a phony `FORCE_CONFIG` target before `all`. GNU make therefore
selected `FORCE_CONFIG` as the default goal, so a plain `make` only checked the
configuration stamp and then exited.

Pass 18 explicitly declares:

    .DEFAULT_GOAL := all

No game, input, UzeNet, audio, graphics, or RAM-tile runtime code changed.
The configuration stamp remains in place so changing KERNEL_OPTIONS still
invalidates objects built with a different Mode 3/UART/RAM-tile ABI.
