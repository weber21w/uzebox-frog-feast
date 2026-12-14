#ifndef FROG_INPUT_H
#define FROG_INPUT_H

#include <stdint.h>
#include <stdbool.h>

/* Poll both controller ports with the hardware timing copied from UzeVBP.
 * Kernel CONTROLLERS_VSYNC_READ must be disabled so this is the only reader. */
void FFInput_Poll(void);

/* Foreground replacement for game-side WaitVsync().  The UzeVBP-timed
 * transaction is deliberately done before entering the kernel wait, never
 * from the post-VSync ISR callback. */
void FFInput_WaitVsync(int count);

/* Return an ordinary FrogFeast gameplay joypad word. Normal SNES joypads are
 * returned unchanged. A detected mouse maps horizontal motion to LEFT/RIGHT,
 * LMB to BTN_B (lick), RMB to BTN_A (jump), and deliberately ignores Y. */
uint16_t FFInput_Read(uint8_t port);

/* GUI variant for detected mice: X -> LEFT/RIGHT, Y -> UP/DOWN, LMB -> BTN_B,
 * RMB -> BTN_A. Ordinary joypads are still returned unchanged. */
uint16_t FFInput_ReadUI(uint8_t port);
bool FFInput_IsMouse(uint8_t port);

#endif
