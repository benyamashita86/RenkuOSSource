/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>


/* The firmware runs big endian, and that is how it enters us and how it
   wants to be called. This sequence switches to the endianness the code was
   assembled for when it is executed in the other one: its first word is a
   trap that is never taken in our endianness and "b .+8" in the other, where
   it leads into the byte swapped instructions that flip MSR[LE] and return
   past them. Clobbers r10, r11, lr, srr0 and srr1. */
#define FIXUP_ENDIAN \
	tdi	0, 0, 0x48; \
	b	191f; \
	.long	0xa600607d;	/* mfmsr r11 */ \
	.long	0x01006b69;	/* xori r11, r11, 1 */ \
	.long	0x00004039;	/* li r10, 0 */ \
	.long	0x6401417d;	/* mtmsrd r10, 1 */ \
	.long	0x05009f42;	/* bcl 20, 31, $+4 */ \
	.long	0xa602487d;	/* mflr r10 */ \
	.long	0x14004a39;	/* addi r10, r10, 20 */ \
	.long	0xa6035a7d;	/* mtsrr0 r10 */ \
	.long	0xa6037b7d;	/* mtsrr1 r11 */ \
	.long	0x2400004c;	/* rfid */ \
191:

#define OF_FRAME_SIZE	256


	.abiversion 2

	.section ".text.start", "ax"

/*	Entered by the firmware in big endian real mode, with
	r5	- the client interface entry point
*/
FUNCTION(_start):
	FIXUP_ENDIAN

	// make sure we are in 64 bit mode
	mfmsr	%r6
	li	%r0, 1
	sldi	%r0, %r0, 63
	or	%r6, %r6, %r0
	mtmsrd	%r6
	isync

	bcl	20, 31, 1f
1:	mflr	%r8

	// switch to our own stack
	addis	%r1, %r8, (__stack_top - 1b)@ha
	addi	%r1, %r1, (__stack_top - 1b)@l
	li	%r0, 0
	stdu	%r0, -64(%r1)

	// The global entry point of a function derives its TOC pointer from
	// r12.
	mr	%r3, %r5
	addis	%r12, %r8, (start_loader - 1b)@ha
	addi	%r12, %r12, (start_loader - 1b)@l
	mtctr	%r12
	bctrl

2:	b	2b
FUNCTION_END(_start)


	.text

/*	intptr_t of_client_call(void *args, addr_t entry)

	Calls the client interface of the firmware. It has to be entered in 32 bit
	big endian mode, which means that args, the stack and everything args
	refers to has to be located below 4 GB, and that the upper halves of the
	registers the firmware saves and restores are lost.
*/
FUNCTION(of_client_call):
	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -OF_FRAME_SIZE(%r1)

	std	%r2, 32(%r1)
	std	%r13, 40(%r1)
	std	%r14, 48(%r1)
	std	%r15, 56(%r1)
	std	%r16, 64(%r1)
	std	%r17, 72(%r1)
	std	%r18, 80(%r1)
	std	%r19, 88(%r1)
	std	%r20, 96(%r1)
	std	%r21, 104(%r1)
	std	%r22, 112(%r1)
	std	%r23, 120(%r1)
	std	%r24, 128(%r1)
	std	%r25, 136(%r1)
	std	%r26, 144(%r1)
	std	%r27, 152(%r1)
	std	%r28, 160(%r1)
	std	%r29, 168(%r1)
	std	%r30, 176(%r1)
	std	%r31, 184(%r1)
	mfcr	%r10
	mfmsr	%r11
	std	%r10, 192(%r1)
	std	%r11, 200(%r1)

	// the firmware returns to where the link register points
	mtsrr0	%r4
	bcl	20, 31, 1f
1:	mflr	%r4
	addi	%r4, %r4, 2f - 1b
	mtlr	%r4

	// clear MSR[SF] and MSR[LE]
	li	%r12, 1
	li	%r0, 1
	sldi	%r0, %r0, 63
	or	%r12, %r12, %r0
	andc	%r11, %r11, %r12
	mtsrr1	%r11
	rfid

2:	FIXUP_ENDIAN

	// the upper half of the stack pointer may be gone
	clrldi	%r1, %r1, 32

	ld	%r0, 200(%r1)
	mtmsrd	%r0
	isync

	extsw	%r3, %r3

	ld	%r2, 32(%r1)
	ld	%r13, 40(%r1)
	ld	%r14, 48(%r1)
	ld	%r15, 56(%r1)
	ld	%r16, 64(%r1)
	ld	%r17, 72(%r1)
	ld	%r18, 80(%r1)
	ld	%r19, 88(%r1)
	ld	%r20, 96(%r1)
	ld	%r21, 104(%r1)
	ld	%r22, 112(%r1)
	ld	%r23, 120(%r1)
	ld	%r24, 128(%r1)
	ld	%r25, 136(%r1)
	ld	%r26, 144(%r1)
	ld	%r27, 152(%r1)
	ld	%r28, 160(%r1)
	ld	%r29, 168(%r1)
	ld	%r30, 176(%r1)
	ld	%r31, 184(%r1)
	ld	%r10, 192(%r1)
	mtcr	%r10

	addi	%r1, %r1, OF_FRAME_SIZE
	ld	%r0, 16(%r1)
	mtlr	%r0
	blr
FUNCTION_END(of_client_call)
