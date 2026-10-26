/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>


	.abiversion 2

	.text

/*	The jump buffer:
	  0	r1
	  8	r2
	 16	lr
	 24	cr
	 32	r14 - r31
	176	f14 - f31
	320	vrsave
	336	v20 - v31
*/


/* int sigsetjmp(jmp_buf buffer, int saveMask) */
FUNCTION(__sigsetjmp):
FUNCTION(sigsetjmp):
0:	addis	%r2, %r12, (.TOC. - 0b)@ha
	addi	%r2, %r2, (.TOC. - 0b)@l
	.localentry	__sigsetjmp, . - __sigsetjmp
	.localentry	sigsetjmp, . - sigsetjmp

	// where setjmp() joins in
.Lsave_registers:
	mflr	%r0
	std	%r1, 0(%r3)
	std	%r2, 8(%r3)
	std	%r0, 16(%r3)
	mfcr	%r5
	std	%r5, 24(%r3)
	std	%r14, 32(%r3)
	std	%r15, 40(%r3)
	std	%r16, 48(%r3)
	std	%r17, 56(%r3)
	std	%r18, 64(%r3)
	std	%r19, 72(%r3)
	std	%r20, 80(%r3)
	std	%r21, 88(%r3)
	std	%r22, 96(%r3)
	std	%r23, 104(%r3)
	std	%r24, 112(%r3)
	std	%r25, 120(%r3)
	std	%r26, 128(%r3)
	std	%r27, 136(%r3)
	std	%r28, 144(%r3)
	std	%r29, 152(%r3)
	std	%r30, 160(%r3)
	std	%r31, 168(%r3)

#ifndef _KERNEL_MODE
	stfd	%f14, 176(%r3)
	stfd	%f15, 184(%r3)
	stfd	%f16, 192(%r3)
	stfd	%f17, 200(%r3)
	stfd	%f18, 208(%r3)
	stfd	%f19, 216(%r3)
	stfd	%f20, 224(%r3)
	stfd	%f21, 232(%r3)
	stfd	%f22, 240(%r3)
	stfd	%f23, 248(%r3)
	stfd	%f24, 256(%r3)
	stfd	%f25, 264(%r3)
	stfd	%f26, 272(%r3)
	stfd	%f27, 280(%r3)
	stfd	%f28, 288(%r3)
	stfd	%f29, 296(%r3)
	stfd	%f30, 304(%r3)
	stfd	%f31, 312(%r3)

	mfvrsave	%r5
	stw	%r5, 320(%r3)
	li	%r5, 336
	stvx	%v20, %r5, %r3
	li	%r5, 352
	stvx	%v21, %r5, %r3
	li	%r5, 368
	stvx	%v22, %r5, %r3
	li	%r5, 384
	stvx	%v23, %r5, %r3
	li	%r5, 400
	stvx	%v24, %r5, %r3
	li	%r5, 416
	stvx	%v25, %r5, %r3
	li	%r5, 432
	stvx	%v26, %r5, %r3
	li	%r5, 448
	stvx	%v27, %r5, %r3
	li	%r5, 464
	stvx	%v28, %r5, %r3
	li	%r5, 480
	stvx	%v29, %r5, %r3
	li	%r5, 496
	stvx	%v30, %r5, %r3
	li	%r5, 512
	stvx	%v31, %r5, %r3
#endif

	std	%r0, 16(%r1)
	stdu	%r1, -32(%r1)
	bl	__setjmp_save_sigs
	nop
	addi	%r1, %r1, 32
	ld	%r0, 16(%r1)
	mtlr	%r0
	blr
FUNCTION_END(sigsetjmp)


/* int setjmp(jmp_buf buffer) */
FUNCTION(setjmp):
FUNCTION(_setjmp):
0:	addis	%r2, %r12, (.TOC. - 0b)@ha
	addi	%r2, %r2, (.TOC. - 0b)@l
	.localentry	setjmp, . - setjmp
	.localentry	_setjmp, . - _setjmp

	// Not by name: that would lead through the procedure linkage table,
	// whose code stores our TOC pointer in the stack frame of the caller,
	// as there is none of our own.
	li	%r4, 0
	b	.Lsave_registers
FUNCTION_END(setjmp)
