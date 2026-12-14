# Pass 19: foreground UzeVBP mouse polling

Pass 11 copied UzeVBP's verified Hyperkin-compatible timing correctly, but
placed the slow controller transaction in FrogFeast's post-VSync callback.
That callback executes from the video interrupt path after nested interrupts
are enabled, so the long C polling loop can materially increase interrupt-stack
pressure.

Pass 19 restores UzeVBP's execution model as well as its electrical timing:

- `CONTROLLERS_VSYNC_READ=0` remains enabled.
- Every game-side `WaitVsync()` is routed through `FFInput_WaitVsync()`.
- `FFInput_WaitVsync()` calls `FFInput_Poll()` in foreground immediately before
  entering the kernel `WaitVsync()`.
- The existing post-VSync callback then sees the freshly sampled controller
  word on the upcoming frame, preserving the old FrogFeast input-update model.
- The post-VSync callback no longer performs the slow mouse transaction.
- Network gameplay also no longer parses/pumps UzeNet from that callback; the
  existing foreground `UzeNet_Update()` / `UzeNet_ExchangeInputs()` calls do it.
- UzeVBP latch, clock, mouse signature, axis and button timing/mapping are
  otherwise unchanged.

`RAM_TILES_COUNT` remains 39. No high-score/font optimization is included.
