/*
 * Uzebox null sound mixer for SMB bring-up.
 *
 * This object is linked by default/Makefile when KERNEL_SOUND_MIXER=2.
 * It supplies the symbols the kernel HSYNC/VSYNC path expects without pulling
 * in the stock channel mixer, wave tables, or music engine.
 *
 * The important part is that update_sound() still raises SYNC at fixed points.
 * A "no audio" mixer cannot just return immediately; the video core delegates
 * the sync-high edge to the mixer hook.
 */

#include <avr/io.h>
#include <defines.h>

#ifndef AUDIO_OUT_HSYNC_CYCLES
#define AUDIO_OUT_HSYNC_CYCLES 135
#endif

#ifndef NULL_MIXER_SYNC0_WAIT
#define NULL_MIXER_SYNC0_WAIT 62
#endif

#ifndef NULL_MIXER_HSYNC_WAIT
#define NULL_MIXER_HSYNC_WAIT 62
#endif

.macro SMB_NULL_WAIT_CYCLES count

#if defined(NULL_MIXER_COMPACT_WAIT)
	/* The caller already saved r18, and the phase remains in ZL. */
	ldi r18, (\count)/3
.Lnullwait\@:
	dec r18
	brne .Lnullwait\@
	.if ((\count)%3) == 2
		rjmp .
	.elseif ((\count)%3) == 1
		nop
	.endif
#elif UART == 3
	/* Compact, cycle-identical waits. UART mode already permits Z clobbers. */
	.if (\count) >= 3
		ldi ZL, (\count)/3
.Lnullwait\@:
		dec ZL
		brne .Lnullwait\@
	.endif
	.rept (\count)%3
		nop
	.endr
#else
	.rept \count
		nop
	.endr
#endif
.endm

.global InitSound
.global process_music
.global update_sound
.global update_sound_buffer
.global update_sound_buffer_2
.global update_sound_buffer_fast
.global sound_enabled
.global mixer

.section .bss
sound_enabled:
	.space 1
mixer:
	.space 1

.section .text

/* Kernel init compatibility. */
InitSound:
	ldi r24, 1
	sts sound_enabled, r24
	ret

/* Null VSYNC music hook. */
process_music:
	ret

/* Null buffer hooks. */
update_sound_buffer:
update_sound_buffer_2:
update_sound_buffer_fast:
	ret

/*
 * Null HSYNC/equalization sound hook.
 *
 * In:       ZL = video phase from uzeboxVideoEngineCore.s
 *           bit 0: pre/post-eq sync pulse; raise SYNC and return early
 *           bit 1: HSYNC pulse; raise SYNC near the normal HSYNC point
 *           bit 2: equalization/serration path; no SYNC raise here
 * Destroys: flags
 * Preserves: r18, Z (UART=0); UART=3 permits the normal r0/r1/Z clobbers.
 */
update_sound:
	push r18
#ifdef NULL_MIXER_COMPACT_WAIT
#define NULL_MIXER_PHASE ZL
	SMB_NULL_WAIT_CYCLES (NULL_MIXER_SYNC0_WAIT + 1)
#else
#define NULL_MIXER_PHASE r18
	mov  r18, ZL

	/* First sync-high slot.  Used by pre/post equalization phases. */
	SMB_NULL_WAIT_CYCLES NULL_MIXER_SYNC0_WAIT
#endif
	sbrc NULL_MIXER_PHASE, 0
	sbi  _SFR_IO_ADDR(SYNC_PORT), SYNC_PIN

	/* If bit 0 was set, this phase is complete.  Returning here matters;
	 * staying until the HSYNC slot stretches the blanking/equalization timing.
	 */
	sbrs NULL_MIXER_PHASE, 0
	rjmp 1f
#if UART == 3
	rcall uart_null_fast
#endif
	pop  r18
	ret

1:
	/* Second sync-high slot.  Used by the normal HSYNC phase. */
	SMB_NULL_WAIT_CYCLES NULL_MIXER_HSYNC_WAIT
	sbrc NULL_MIXER_PHASE, 1
	sbi  _SFR_IO_ADDR(SYNC_PORT), SYNC_PIN

#if UART == 3
	rcall uart_null_fast
#endif
	pop  r18
	ret

#if UART == 3
/* CALL + fixed 66-cycle service + RET adds 73 cycles after the sync edge. */
uart_null_fast:
#include "uartFast.s"
	ret
#endif
