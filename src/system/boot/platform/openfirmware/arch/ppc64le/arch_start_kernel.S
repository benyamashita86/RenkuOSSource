/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>


	.abiversion 2

	.text

/*	status_t arch_start_kernel(struct kernel_args *kernelArgs,
		addr_t kernelEntry, addr_t kernelStackTop);

	r3	- kernelArgs
	r4	- kernelEntry
	r5	- kernelStackTop
*/
FUNCTION(arch_start_kernel):
	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -48(%r1)

	// save the old stack pointer in r29
	std	%r29, 32(%r1)
	mr	%r29, %r1

	// set up the kernel stack, and clear the pointer to the previous frame
	subi	%r1, %r5, 64
	li	%r0, 0
	std	%r0, 0(%r1)

	// enter the kernel
	mr	%r12, %r4
	mtctr	%r12
	li	%r4, 0
	bctrl

	/* Actually we should never get here, but at least for debugging purposes
	   it's quite nice to return in an orderly manner. */

	// reset the boot loader stack
	mr	%r1, %r29
	ld	%r29, 32(%r1)

	addi	%r1, %r1, 48
	ld	%r0, 16(%r1)
	mtlr	%r0
	blr
FUNCTION_END(arch_start_kernel)
