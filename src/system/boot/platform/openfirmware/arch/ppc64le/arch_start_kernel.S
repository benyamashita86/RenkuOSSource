/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>


	.abiversion 2

	.text

/*	uint64 ppc64le_hypercall(uint64 opcode, uint64 arg1, uint64 arg2,
		uint64 arg3, uint64 arg4);
*/
FUNCTION(ppc64le_hypercall):
	mfcr	%r0
	stw	%r0, 8(%r1)
	sc	1
	lwz	%r0, 8(%r1)
	mtcrf	0xff, %r0
	blr
FUNCTION_END(ppc64le_hypercall)


/*	void ppc64le_enter_kernel(struct kernel_args *kernelArgs,
		addr_t kernelEntry, addr_t kernelStackTop);

	Turns on address translation and enters the kernel. All three arguments
	are addresses in the kernel address space, so nothing of this can be
	undone.

	r3	- kernelArgs
	r4	- kernelEntry
	r5	- kernelStackTop
*/
FUNCTION(ppc64le_enter_kernel):
	// addresses in the kernel's quadrant are translated with PID 0
	li	%r0, 0
	mtspr	48, %r0

	// the kernel stack, with room for the frame header
	subi	%r1, %r5, 64

	// the global entry point of the kernel derives its TOC pointer from r12
	mr	%r12, %r4
	mtsrr0	%r4

	// MSR[IR] and MSR[DR]
	mfmsr	%r10
	ori	%r10, %r10, 0x30
	mtsrr1	%r10

	// the CPU index
	li	%r4, 0

	rfid
FUNCTION_END(ppc64le_enter_kernel)


/*	Where the firmware starts the other CPUs: in big endian real mode, with
	r3	- the secondary_cpu_start of the CPU, see start.cpp

	They enter the kernel like the boot CPU does, as soon as that one has
	given them the go ahead.
*/
FUNCTION(ppc64le_secondary_entry):
	FIXUP_ENDIAN

2:	or	%r1, %r1, %r1			// lower the priority of the hardware thread
	ld	%r5, 32(%r3)
	cmpdi	%r5, 0
	beq	2b
	or	%r2, %r2, %r2			// and back to normal

	li	%r0, 0
	mtspr	48, %r0

	ld	%r1, 8(%r3)
	subi	%r1, %r1, 64

	ld	%r12, 0(%r3)
	mtsrr0	%r12

	// MSR[FP], MSR[IR] and MSR[DR]
	mfmsr	%r10
	ori	%r10, %r10, 0x2030
	mtsrr1	%r10

	ld	%r4, 24(%r3)
	ld	%r3, 16(%r3)
	rfid
FUNCTION_END(ppc64le_secondary_entry)
