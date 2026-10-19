/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>

#include "syscall_numbers.h"


// The frame ppc64le_context_switch() pushes: the frame header, r14 - r31,
// and f14 - f31. arch_thread.cpp builds the same for new threads.
#define CONTEXT_SWITCH_FRAME_SIZE	320

// struct arch_vector_context, after its 32 registers
#define VECTOR_CONTEXT_VSCR		512
#define VECTOR_CONTEXT_VRSAVE	528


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


/*	uint64 ppc64le_hypercall_result(uint64 opcode, uint64 arg1, uint64 arg2,
		uint64 arg3, uint64* _result);

	Like ppc64le_hypercall(), for the calls that return a value besides their
	status.
*/
FUNCTION(ppc64le_hypercall_result):
	mfcr	%r0
	stw	%r0, 8(%r1)
	std	%r7, -8(%r1)
	sc	1
	ld	%r7, -8(%r1)
	std	%r4, 0(%r7)
	lwz	%r0, 8(%r1)
	mtcrf	0xff, %r0
	blr
FUNCTION_END(ppc64le_hypercall_result)


/*	uint64 ppc64le_hypercall_results(uint64 opcode, uint64 arg1, uint64 arg2,
		uint64 arg3, uint64* _results);

	For the calls that return more than one value: it stores
	HYPERCALL_RESULT_COUNT of them.
*/
FUNCTION(ppc64le_hypercall_results):
	mfcr	%r0
	stw	%r0, 8(%r1)
	std	%r7, -8(%r1)
	sc	1
	ld	%r7, -8(%r1)
	std	%r4, 0(%r7)
	std	%r5, 8(%r7)
	std	%r6, 16(%r7)
	lwz	%r0, 8(%r1)
	mtcrf	0xff, %r0
	blr
FUNCTION_END(ppc64le_hypercall_results)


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


/*	void ppc64le_context_switch(void** _oldStackPointer,
		void* newStackPointer);

	Saves the registers a function has to preserve on the stack of the
	current thread, stores its stack pointer, and continues with the thread
	the new stack pointer belongs to. See arch_thread_init_kthread_stack()
	for what a thread that has never run finds there.
*/
FUNCTION(ppc64le_context_switch):
	mflr	%r0
	std	%r0, 16(%r1)
	mfcr	%r0
	stw	%r0, 8(%r1)
	stdu	%r1, -CONTEXT_SWITCH_FRAME_SIZE(%r1)

	std	%r14, 32(%r1)
	std	%r15, 40(%r1)
	std	%r16, 48(%r1)
	std	%r17, 56(%r1)
	std	%r18, 64(%r1)
	std	%r19, 72(%r1)
	std	%r20, 80(%r1)
	std	%r21, 88(%r1)
	std	%r22, 96(%r1)
	std	%r23, 104(%r1)
	std	%r24, 112(%r1)
	std	%r25, 120(%r1)
	std	%r26, 128(%r1)
	std	%r27, 136(%r1)
	std	%r28, 144(%r1)
	std	%r29, 152(%r1)
	std	%r30, 160(%r1)
	std	%r31, 168(%r1)
	stfd	%f14, 176(%r1)
	stfd	%f15, 184(%r1)
	stfd	%f16, 192(%r1)
	stfd	%f17, 200(%r1)
	stfd	%f18, 208(%r1)
	stfd	%f19, 216(%r1)
	stfd	%f20, 224(%r1)
	stfd	%f21, 232(%r1)
	stfd	%f22, 240(%r1)
	stfd	%f23, 248(%r1)
	stfd	%f24, 256(%r1)
	stfd	%f25, 264(%r1)
	stfd	%f26, 272(%r1)
	stfd	%f27, 280(%r1)
	stfd	%f28, 288(%r1)
	stfd	%f29, 296(%r1)
	stfd	%f30, 304(%r1)
	stfd	%f31, 312(%r1)

	std	%r1, 0(%r3)
	mr	%r1, %r4

	ld	%r14, 32(%r1)
	ld	%r15, 40(%r1)
	ld	%r16, 48(%r1)
	ld	%r17, 56(%r1)
	ld	%r18, 64(%r1)
	ld	%r19, 72(%r1)
	ld	%r20, 80(%r1)
	ld	%r21, 88(%r1)
	ld	%r22, 96(%r1)
	ld	%r23, 104(%r1)
	ld	%r24, 112(%r1)
	ld	%r25, 120(%r1)
	ld	%r26, 128(%r1)
	ld	%r27, 136(%r1)
	ld	%r28, 144(%r1)
	ld	%r29, 152(%r1)
	ld	%r30, 160(%r1)
	ld	%r31, 168(%r1)
	lfd	%f14, 176(%r1)
	lfd	%f15, 184(%r1)
	lfd	%f16, 192(%r1)
	lfd	%f17, 200(%r1)
	lfd	%f18, 208(%r1)
	lfd	%f19, 216(%r1)
	lfd	%f20, 224(%r1)
	lfd	%f21, 232(%r1)
	lfd	%f22, 240(%r1)
	lfd	%f23, 248(%r1)
	lfd	%f24, 256(%r1)
	lfd	%f25, 264(%r1)
	lfd	%f26, 272(%r1)
	lfd	%f27, 280(%r1)
	lfd	%f28, 288(%r1)
	lfd	%f29, 296(%r1)
	lfd	%f30, 304(%r1)
	lfd	%f31, 312(%r1)

	addi	%r1, %r1, CONTEXT_SWITCH_FRAME_SIZE
	lwz	%r0, 8(%r1)
	mtcr	%r0
	ld	%r0, 16(%r1)
	mtlr	%r0
	blr
FUNCTION_END(ppc64le_context_switch)


/*	Where a new kernel thread starts out: the context switch has loaded
	r14	- the function to call
	r15	- its argument
*/
FUNCTION(ppc64le_kernel_thread_root):
	mr	%r12, %r14
	mr	%r3, %r15
	mtctr	%r12
	bctrl

	// the function is not supposed to return
	trap
FUNCTION_END(ppc64le_kernel_thread_root)


/*	void ppc64le_rtas_enter(phys_addr_t arguments, phys_addr_t base,
		phys_addr_t entry, phys_addr_t returnAddress);

	Calls RTAS, which runs in 32 bit big endian real mode. It returns to the
	given address in that mode, where ppc64le_rtas_return in low memory gets
	us back here. Interrupts have to be disabled.

	r3	- arguments
	r4	- base
	r5	- entry
	r6	- returnAddress
*/
FUNCTION(ppc64le_rtas_enter):
	mflr	%r0
	std	%r0, 16(%r1)
	stdu	%r1, -256(%r1)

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
	std	%r10, 192(%r1)

	// what ppc64le_rtas_return continues with
	mfmsr	%r15
	bcl	20, 31, 1f
1:	mflr	%r14
	addi	%r14, %r14, 2f - 1b

	mtlr	%r6
	mtsrr0	%r5
	li	%r0, 0x1002		// MSR[ME] and MSR[RI], everything else off
	mtsrr1	%r0
	rfid

2:	ld	%r2, 32(%r1)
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

	addi	%r1, %r1, 256
	ld	%r0, 16(%r1)
	mtlr	%r0
	blr
FUNCTION_END(ppc64le_rtas_enter)


/*	void ppc64le_save_vector_context(struct arch_vector_context* context);

	Stores the AltiVec registers of the thread that is running, and leaves
	them as they are.
*/
FUNCTION(ppc64le_save_vector_context):
	.irp	n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, \
		18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	stxv	32 + \n, 16 * \n(%r3)
	.endr

	// the status and control register can only be moved to another vector
	// register
	mfvscr	%v0
	stxv	32, VECTOR_CONTEXT_VSCR(%r3)
	mfspr	%r4, 256			// VRSAVE
	std	%r4, VECTOR_CONTEXT_VRSAVE(%r3)
	lxv	32, 0(%r3)
	blr
FUNCTION_END(ppc64le_save_vector_context)


/*	void ppc64le_restore_vector_context(struct arch_vector_context* context);
*/
FUNCTION(ppc64le_restore_vector_context):
	lxv	32, VECTOR_CONTEXT_VSCR(%r3)
	mtvscr	%v0
	ld	%r4, VECTOR_CONTEXT_VRSAVE(%r3)
	mtspr	256, %r4			// VRSAVE

	.irp	n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, \
		18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	lxv	32 + \n, 16 * \n(%r3)
	.endr
	blr
FUNCTION_END(ppc64le_restore_vector_context)


/*	Where the entry function of a userland thread returns to: this is copied
	to the commpage, and ends the thread with what the function has returned.
*/
FUNCTION(ppc64le_user_thread_exit):
	li	%r0, SYSCALL_EXIT_THREAD
	sc
FUNCTION_END(ppc64le_user_thread_exit)


/*	Where a thread continues in userland when it has got a signal to handle:
	this is copied to the commpage as well. arch_setup_signal_frame() has put
	the arguments of the handler in place, and
	r12	- the handler
	r14	- the signal frame data, to give back when the handler is done
*/
FUNCTION(ppc64le_user_signal_handler):
	mtctr	%r12
	bctrl

	mr	%r3, %r14
	li	%r0, SYSCALL_RESTORE_SIGNAL_FRAME
	sc
FUNCTION_END(ppc64le_user_signal_handler)
