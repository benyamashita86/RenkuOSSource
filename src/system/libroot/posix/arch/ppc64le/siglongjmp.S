/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>


	.abiversion 2

	.text

/* void siglongjmp(jmp_buf buffer, int value) */
FUNCTION(siglongjmp):
FUNCTION(longjmp):
FUNCTION(_longjmp):
0:	addis	%r2, %r12, (.TOC. - 0b)@ha
	addi	%r2, %r2, (.TOC. - 0b)@l
	.localentry	siglongjmp, . - siglongjmp
	.localentry	longjmp, . - longjmp
	.localentry	_longjmp, . - _longjmp

	// Restore the signal mask and get the value to return while we are
	// still on our own stack and have our own TOC pointer.
	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -48(%r1)
	std	%r3, 32(%r1)
	bl	__longjmp_return
	nop
	ld	%r4, 32(%r1)

	ld	%r14, 32(%r4)
	ld	%r15, 40(%r4)
	ld	%r16, 48(%r4)
	ld	%r17, 56(%r4)
	ld	%r18, 64(%r4)
	ld	%r19, 72(%r4)
	ld	%r20, 80(%r4)
	ld	%r21, 88(%r4)
	ld	%r22, 96(%r4)
	ld	%r23, 104(%r4)
	ld	%r24, 112(%r4)
	ld	%r25, 120(%r4)
	ld	%r26, 128(%r4)
	ld	%r27, 136(%r4)
	ld	%r28, 144(%r4)
	ld	%r29, 152(%r4)
	ld	%r30, 160(%r4)
	ld	%r31, 168(%r4)

#ifndef _KERNEL_MODE
	lfd	%f14, 176(%r4)
	lfd	%f15, 184(%r4)
	lfd	%f16, 192(%r4)
	lfd	%f17, 200(%r4)
	lfd	%f18, 208(%r4)
	lfd	%f19, 216(%r4)
	lfd	%f20, 224(%r4)
	lfd	%f21, 232(%r4)
	lfd	%f22, 240(%r4)
	lfd	%f23, 248(%r4)
	lfd	%f24, 256(%r4)
	lfd	%f25, 264(%r4)
	lfd	%f26, 272(%r4)
	lfd	%f27, 280(%r4)
	lfd	%f28, 288(%r4)
	lfd	%f29, 296(%r4)
	lfd	%f30, 304(%r4)
	lfd	%f31, 312(%r4)

	lwz	%r5, 320(%r4)
	mtvrsave	%r5
	li	%r5, 336
	lvx	%v20, %r5, %r4
	li	%r5, 352
	lvx	%v21, %r5, %r4
	li	%r5, 368
	lvx	%v22, %r5, %r4
	li	%r5, 384
	lvx	%v23, %r5, %r4
	li	%r5, 400
	lvx	%v24, %r5, %r4
	li	%r5, 416
	lvx	%v25, %r5, %r4
	li	%r5, 432
	lvx	%v26, %r5, %r4
	li	%r5, 448
	lvx	%v27, %r5, %r4
	li	%r5, 464
	lvx	%v28, %r5, %r4
	li	%r5, 480
	lvx	%v29, %r5, %r4
	li	%r5, 496
	lvx	%v30, %r5, %r4
	li	%r5, 512
	lvx	%v31, %r5, %r4
#endif

	ld	%r5, 24(%r4)
	mtcr	%r5
	ld	%r0, 16(%r4)
	mtlr	%r0
	ld	%r2, 8(%r4)
	ld	%r1, 0(%r4)
	blr
FUNCTION_END(siglongjmp)
