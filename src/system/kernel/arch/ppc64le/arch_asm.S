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

	Calls the hypervisor of a logical partition. The opcode and arguments are
	passed in r3 and following, just like they arrive here, and the status
	comes back in r3.
*/
FUNCTION(ppc64le_hypercall):
	mfcr	%r0
	stw	%r0, 8(%r1)
	sc	1
	lwz	%r0, 8(%r1)
	mtcrf	0xff, %r0
	blr
FUNCTION_END(ppc64le_hypercall)


/*	void arch_debug_call_with_fault_handler(cpu_ent* cpu, jmp_buf jumpBuffer,
		void (*function)(void*), void* parameter);

	TODO: The fault handler is not installed yet, the function is simply
	called.
*/
FUNCTION(arch_debug_call_with_fault_handler):
0:	addis	%r2, %r12, (.TOC. - 0b)@ha
	addi	%r2, %r2, (.TOC. - 0b)@l
	.localentry	arch_debug_call_with_fault_handler, . - arch_debug_call_with_fault_handler

	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -48(%r1)
	std	%r2, 24(%r1)

	mr	%r12, %r5
	mr	%r3, %r6
	mtctr	%r12
	bctrl

	ld	%r2, 24(%r1)
	addi	%r1, %r1, 48
	ld	%r0, 16(%r1)
	mtlr	%r0
	blr
FUNCTION_END(arch_debug_call_with_fault_handler)
