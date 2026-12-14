#include "frog_input.h"

#include <avr/io.h>
#include <uzebox.h>
#include "../net/uzenet_pipe.h"

/* UzeVBP intentionally uses its own controller reader with SNES_MOUSE disabled.
 * Keep the same globals and the same two-LPM ~200 ns delay primitive here. */
extern u16 joypad1_status_lo, joypad1_status_hi;
extern u16 joypad2_status_lo, joypad2_status_hi;

#ifdef __AVR__
#define FF_WAIT_200NS() asm volatile("lpm\n\tlpm\n\t")
#else
#define FF_WAIT_200NS() do { } while(0)
#endif

/* These are protocol bits, not the kernel SNES_MOUSE implementation. */
#define FF_MOUSE_SIGNATURE 0x8000u
#define FF_MOUSE_LEFT      0x0100u
#define FF_MOUSE_RIGHT     0x0200u

#ifndef FROG_MOUSE_DEADZONE
#define FROG_MOUSE_DEADZONE 2u
#endif

#if FROG_MOUSE_DEADZONE > 127
#error FROG_MOUSE_DEADZONE must be 0..127
#endif

void FFInput_Poll(void){
	u8 i;
	joypad1_status_lo = joypad2_status_lo = 0;
	joypad1_status_hi = joypad2_status_hi = 0;

	/* Exact UzeVBP latch delay: 8+1 Wait200ns units. */
	JOYPAD_OUT_PORT |= _BV(JOYPAD_LATCH_PIN);
	for(i=0;i<8+1;i++) FF_WAIT_200NS();
	JOYPAD_OUT_PORT &= (u8)~_BV(JOYPAD_LATCH_PIN);

	/* Exact UzeVBP first-word timing: sample on low clock, then leave 33+1
	 * Wait200ns units after the rising edge before the next bit. */
	for(i=0;i<16;i++){
		joypad1_status_lo >>= 1;
		joypad2_status_lo >>= 1;
		JOYPAD_OUT_PORT &= (u8)~_BV(JOYPAD_CLOCK_PIN);
		if((JOYPAD_IN_PORT & _BV(JOYPAD_DATA1_PIN)) == 0)
			joypad1_status_lo |= (1u<<15);
		if((JOYPAD_IN_PORT & _BV(JOYPAD_DATA2_PIN)) == 0)
			joypad2_status_lo |= (1u<<15);
		JOYPAD_OUT_PORT |= _BV(JOYPAD_CLOCK_PIN);
		for(u8 j=0;j<33+1;j++) FF_WAIT_200NS();
	}

	/* Preserve UzeVBP's controller soft-reset chord. */
	if(joypad1_status_lo == (BTN_START+BTN_SELECT+BTN_Y+BTN_B) ||
	   joypad2_status_lo == (BTN_START+BTN_SELECT+BTN_Y+BTN_B))
		SoftReset();

	/* Ordinary pads stop after 16 clocks. This is important both for latency and
	 * compatibility; only a port with the mouse signature needs the axis word. */
	if(!((joypad1_status_lo | joypad2_status_lo) & FF_MOUSE_SIGNATURE))
		return;

	/* Exact UzeVBP inter-word delay: 8+1 Wait200ns units. */
	for(i=0;i<8+1;i++) FF_WAIT_200NS();

	/* Exact UzeVBP extended-word timing and bit order. */
	for(i=0;i<16;i++){
		joypad1_status_hi <<= 1;
		joypad2_status_hi <<= 1;
		JOYPAD_OUT_PORT &= (u8)~_BV(JOYPAD_CLOCK_PIN);
		if((JOYPAD_IN_PORT & _BV(JOYPAD_DATA1_PIN)) == 0)
			joypad1_status_hi |= 1u;
		if((JOYPAD_IN_PORT & _BV(JOYPAD_DATA2_PIN)) == 0)
			joypad2_status_hi |= 1u;
		JOYPAD_OUT_PORT |= _BV(JOYPAD_CLOCK_PIN);
		for(u8 j=0;j<33+1;j++) FF_WAIT_200NS();
	}
}

void FFInput_WaitVsync(int count){
	/* UzeVBP calls its controller reader from foreground code.  Poll before
	 * sleeping so FrogFeast's existing post-VSync UpdatePads() callback sees
	 * this sample during the upcoming VSync without running the slow reader
	 * on the interrupt stack. */
	FFInput_Poll();
	/* Service retries and release backpressure while the video ISR runs. */
#if WITH_UZENET
	if(UzeNet_GetPhase()!=UZENET_PHASE_OFF){
		while(count-- > 0){
			ClearVsyncFlag();
			while(!GetVsyncFlag()){
				UzeNet_QueueInput(FFInput_Read(0));
				UzeNet_Pump();
			}
		}
		return;
	}
#endif
	WaitVsync(count);
}

bool FFInput_IsMouse(uint8_t port){
	return ((port ? joypad2_status_lo : joypad1_status_lo) & FF_MOUSE_SIGNATURE) != 0;
}

static uint16_t FFInput_ReadMouse(uint8_t port, bool ui){
	uint16_t raw = ReadJoypad(port);
	if(!(raw & FF_MOUSE_SIGNATURE))
		return raw;

	/* UzeVBP's extended word stores X sign/magnitude in the low byte and Y
	 * sign/magnitude in the high byte. Gameplay intentionally ignores Y; GUI
	 * contexts translate it to UP/DOWN while retaining X as LEFT/RIGHT. */
	uint16_t motion = port ? joypad2_status_hi : joypad1_status_hi;
	uint8_t xmag = (uint8_t)motion & 0x7fu;
	uint16_t pad = 0;

	if(raw & FF_MOUSE_LEFT)
		pad |= BTN_B; /* gameplay lick; GUI secondary/cancel */
	if(raw & FF_MOUSE_RIGHT)
		pad |= BTN_A; /* gameplay jump; GUI confirm */

	/* Ignore ±1 by default. No accumulator/state is needed, so mouse support
	 * adds no persistent SRAM beyond the kernel's existing controller words. */
	if(xmag >= FROG_MOUSE_DEADZONE && xmag != 0u)
		pad |= (motion & 0x0080u) ? BTN_LEFT : BTN_RIGHT;

	if(ui){
		uint8_t ymag = (uint8_t)(motion >> 8) & 0x7fu;
		if(ymag >= FROG_MOUSE_DEADZONE && ymag != 0u)
			pad |= (motion & 0x8000u) ? BTN_UP : BTN_DOWN;
	}

	return pad;
}

uint16_t FFInput_Read(uint8_t port){
	return FFInput_ReadMouse(port, false);
}

uint16_t FFInput_ReadUI(uint8_t port){
	return FFInput_ReadMouse(port, true);
}
