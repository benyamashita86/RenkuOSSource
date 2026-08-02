/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>

	.text

/* uint16 __swap_int16(uint16 value) */
FUNCTION(__swap_int16):
	rlwinm	%r4, %r3, 8, 16, 23
	rlwinm	%r3, %r3, 24, 24, 31
	or	%r3, %r3, %r4
	blr
FUNCTION_END(__swap_int16)


/* uint32 __swap_int32(uint32 value) */
FUNCTION(__swap_int32):
	rotlwi	%r4, %r3, 8
	rlwimi	%r4, %r3, 24, 0, 7
	rlwimi	%r4, %r3, 24, 16, 23
	clrldi	%r3, %r4, 32
	blr
FUNCTION_END(__swap_int32)


/* uint64 __swap_int64(uint64 value) */
FUNCTION(__swap_int64):
	srdi	%r5, %r3, 32
	rotlwi	%r4, %r3, 8
	rlwimi	%r4, %r3, 24, 0, 7
	rlwimi	%r4, %r3, 24, 16, 23
	rotlwi	%r6, %r5, 8
	rlwimi	%r6, %r5, 24, 0, 7
	rlwimi	%r6, %r5, 24, 16, 23
	clrldi	%r6, %r6, 32
	sldi	%r3, %r4, 32
	or	%r3, %r3, %r6
	blr
FUNCTION_END(__swap_int64)


/* float __swap_float(float value) */
FUNCTION(__swap_float):
	stfs	%f1, -8(%r1)
	addi	%r4, %r1, -8
	lwbrx	%r0, 0, %r4
	stw	%r0, -8(%r1)
	lfs	%f1, -8(%r1)
	blr
FUNCTION_END(__swap_float)


/* double __swap_double(double value) */
FUNCTION(__swap_double):
	stfd	%f1, -8(%r1)
	addi	%r4, %r1, -8
	ldbrx	%r0, 0, %r4
	std	%r0, -8(%r1)
	lfd	%f1, -8(%r1)
	blr
FUNCTION_END(__swap_double)
