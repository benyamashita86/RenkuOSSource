/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch_int.h>
#include <asm_defs.h>


// The stack frame of the exception handler: the frame header, followed by
// the iframe. See struct iframe in arch_cpu.h.
#define IFRAME_VECTOR		64
#define IFRAME_SRR0		72
#define IFRAME_SRR1		80
#define IFRAME_DAR		88
#define IFRAME_DSISR		96
#define IFRAME_LR		104
#define IFRAME_CR		112
#define IFRAME_XER		120
#define IFRAME_CTR		128
#define IFRAME_FPSCR		136
#define IFRAME_R(n)			(144 + (n) * 8)
#define IFRAME_F(n)			(400 + (n) * 8)
#define IFRAME_VSR_LOW(n)	(656 + (n) * 8)
#define EXCEPTION_FRAME_SIZE	912

// With the ELFv2 ABI a function may use the 288 bytes below the stack pointer
// without moving it, so that is off limits when the kernel was interrupted.
#define RED_ZONE_SIZE		288


	.abiversion 2

	.text

/*	The exception vectors. This block is copied to low memory, so it must
	not refer to anything in the kernel but through the exception context of
	the CPU, which SPRG0 points to.

	Each vector frees up r12 and r13 and passes its offset on. Some of them
	have no more room than this.
*/
	.balign 256
SYMBOL(ppc64le_exception_vectors):

	. = ppc64le_exception_vectors + 0x100		// system reset
.Lsystem_reset:
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x100
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x200		// machine check
.Lmachine_check:
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x200
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x300		// data storage
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x300
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x380		// data segment
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x380
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x400		// instruction storage
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x400
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x480		// instruction segment
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x480
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x500		// external
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x500
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x600		// alignment
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x600
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x700		// program
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x700
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x800		// floating point unavailable
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x800
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x900		// decrementer
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x900
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x980		// hypervisor decrementer
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0x980
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xa00		// directed privileged doorbell
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xa00
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xc00		// system call
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xc00
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xd00		// trace
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xd00
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xe00		// hypervisor data storage
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xe00
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xe20		// hypervisor instruction storage
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xe20
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xe40		// hypervisor emulation assistance
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xe40
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xe60		// hypervisor maintenance
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xe60
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xe80		// directed hypervisor doorbell
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xe80
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xea0		// hypervisor virtualization
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xea0
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xf00		// performance monitor
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xf00
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xf20		// vector unavailable
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xf20
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xf40		// VSX unavailable
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xf40
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xf60		// facility unavailable
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xf60
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0xf80		// hypervisor facility unavailable
	mtsprg1	%r13
	mfsprg0	%r13
	std	%r12, CPU_EXCEPTION_CONTEXT_R12(%r13)
	li	%r12, 0xf80
	b	exception_vector_common

	. = ppc64le_exception_vectors + 0x1000
exception_vector_common:
	std	%r10, CPU_EXCEPTION_CONTEXT_R10(%r13)
	std	%r11, CPU_EXCEPTION_CONTEXT_R11(%r13)
	mflr	%r11
	std	%r11, CPU_EXCEPTION_CONTEXT_LR(%r13)
	ld	%r11, CPU_EXCEPTION_CONTEXT_HANDLER(%r13)
	mtlr	%r11
	blr



/*	System reset and machine check are always taken in real mode, at their
	original vectors. The code put there, see below, frees r12 and r13 and
	jumps here with the count register in r13: we are still in real mode,
	but at the address this block has in the mapping of the physical memory,
	so that turning on address translation leaves us where we are. From then
	on it is an exception like any other. The branches must not name a global
	symbol: the linker would send them through its own code, which is not
	part of what gets copied.
*/
#define ENTER_FROM_REAL_MODE \
	mfmsr	%r12; \
	ori	%r12, %r12, 0x30;		/* MSR[IR] and MSR[DR] */ \
	mtmsrd	%r12; \
	isync; \
	mtctr	%r13; \
	mfspr	%r12, 275;			/* SPRG3 */ \
	mfsprg1	%r13

system_reset_from_real_mode:
	ENTER_FROM_REAL_MODE
	b	.Lsystem_reset

machine_check_from_real_mode:
	ENTER_FROM_REAL_MODE
	b	.Lmachine_check


/*	Where RTAS returns to. It does so in big endian real mode, so this has to
	be in low memory as well, and cannot use anything but registers RTAS
	preserves: ppc64le_rtas_enter() has left
	r14	- where to continue in the kernel
	r15	- the machine state to continue with
*/
SYMBOL(ppc64le_rtas_return):
	FIXUP_ENDIAN
	mtsrr0	%r14
	mtsrr1	%r15
	rfid

SYMBOL(ppc64le_exception_vectors_end):


/*	What goes to the vectors of system reset and machine check themselves.
	The upper bits of an address do not matter in real mode.
*/
#define REAL_MODE_VECTOR(continuation) \
	mtsprg1	%r13; \
	mtspr	275, %r12;			/* SPRG3 */ \
	lis	%r12, 0xc000; \
	sldi	%r12, %r12, 32; \
	ori	%r12, %r12, EXCEPTION_VECTORS_PHYSICAL_BASE \
		+ (continuation - ppc64le_exception_vectors); \
	mfctr	%r13; \
	mtctr	%r12; \
	bctr

SYMBOL(ppc64le_system_reset_vector):
	REAL_MODE_VECTOR(system_reset_from_real_mode)
SYMBOL(ppc64le_machine_check_vector):
	REAL_MODE_VECTOR(machine_check_from_real_mode)
SYMBOL(ppc64le_real_mode_vectors_end):


/*	The common part of all exceptions, entered from the vectors with
	r12	- the vector
	r13	- the exception context of the CPU, holding r10, r11, r12 and lr
	SPRG1 - r13
*/
FUNCTION(ppc64le_exception_entry):
	mfcr	%r10

	// When coming from userland, switch to the kernel stack of the thread.
	// Otherwise continue on the current one.
	mfsrr1	%r11
	andi.	%r11, %r11, 0x4000		// MSR[PR]
	mr	%r11, %r1
	beq	1f
	ld	%r1, CPU_EXCEPTION_CONTEXT_KERNEL_STACK(%r13)
	b	2f
1:	subi	%r1, %r1, RED_ZONE_SIZE
2:	subi	%r1, %r1, EXCEPTION_FRAME_SIZE
	clrrdi	%r1, %r1, 4

	// the back chain, so that stack traces get past us
	std	%r11, 0(%r1)

	std	%r12, IFRAME_VECTOR(%r1)
	std	%r10, IFRAME_CR(%r1)
	std	%r0, IFRAME_R(0)(%r1)
	std	%r11, IFRAME_R(1)(%r1)
	std	%r2, IFRAME_R(2)(%r1)
	std	%r3, IFRAME_R(3)(%r1)
	std	%r4, IFRAME_R(4)(%r1)
	std	%r5, IFRAME_R(5)(%r1)
	std	%r6, IFRAME_R(6)(%r1)
	std	%r7, IFRAME_R(7)(%r1)
	std	%r8, IFRAME_R(8)(%r1)
	std	%r9, IFRAME_R(9)(%r1)
	std	%r14, IFRAME_R(14)(%r1)
	std	%r15, IFRAME_R(15)(%r1)
	std	%r16, IFRAME_R(16)(%r1)
	std	%r17, IFRAME_R(17)(%r1)
	std	%r18, IFRAME_R(18)(%r1)
	std	%r19, IFRAME_R(19)(%r1)
	std	%r20, IFRAME_R(20)(%r1)
	std	%r21, IFRAME_R(21)(%r1)
	std	%r22, IFRAME_R(22)(%r1)
	std	%r23, IFRAME_R(23)(%r1)
	std	%r24, IFRAME_R(24)(%r1)
	std	%r25, IFRAME_R(25)(%r1)
	std	%r26, IFRAME_R(26)(%r1)
	std	%r27, IFRAME_R(27)(%r1)
	std	%r28, IFRAME_R(28)(%r1)
	std	%r29, IFRAME_R(29)(%r1)
	std	%r30, IFRAME_R(30)(%r1)
	std	%r31, IFRAME_R(31)(%r1)

	// the registers the vector code has stored away
	ld	%r3, CPU_EXCEPTION_CONTEXT_R10(%r13)
	ld	%r4, CPU_EXCEPTION_CONTEXT_R11(%r13)
	ld	%r5, CPU_EXCEPTION_CONTEXT_R12(%r13)
	ld	%r6, CPU_EXCEPTION_CONTEXT_LR(%r13)
	mfsprg1	%r7
	std	%r3, IFRAME_R(10)(%r1)
	std	%r4, IFRAME_R(11)(%r1)
	std	%r5, IFRAME_R(12)(%r1)
	std	%r6, IFRAME_LR(%r1)
	std	%r7, IFRAME_R(13)(%r1)

	mfsrr0	%r3
	mfsrr1	%r4
	mfdar	%r5
	mfdsisr	%r6
	mfxer	%r7
	mfctr	%r8
	std	%r3, IFRAME_SRR0(%r1)
	std	%r4, IFRAME_SRR1(%r1)
	std	%r5, IFRAME_DAR(%r1)
	std	%r6, IFRAME_DSISR(%r1)
	std	%r7, IFRAME_XER(%r1)
	std	%r8, IFRAME_CTR(%r1)

	ld	%r2, CPU_EXCEPTION_CONTEXT_TOC(%r13)

	// Everything another exception would destroy is saved now. Declare us
	// recoverable again, and turn the FPU on: the kernel uses it, so its
	// registers are part of the frame. The vector registers it leaves alone,
	// but it has to be able to get at them.
	mfmsr	%r3
	ori	%r3, %r3, 0x2002		// MSR[FP] and MSR[RI]
	oris	%r3, %r3, 0x0280		// MSR[VEC] and MSR[VSX]
	mtmsrd	%r3
	isync

	stfd	%f0, IFRAME_F(0)(%r1)
	stfd	%f1, IFRAME_F(1)(%r1)
	stfd	%f2, IFRAME_F(2)(%r1)
	stfd	%f3, IFRAME_F(3)(%r1)
	stfd	%f4, IFRAME_F(4)(%r1)
	stfd	%f5, IFRAME_F(5)(%r1)
	stfd	%f6, IFRAME_F(6)(%r1)
	stfd	%f7, IFRAME_F(7)(%r1)
	stfd	%f8, IFRAME_F(8)(%r1)
	stfd	%f9, IFRAME_F(9)(%r1)
	stfd	%f10, IFRAME_F(10)(%r1)
	stfd	%f11, IFRAME_F(11)(%r1)
	stfd	%f12, IFRAME_F(12)(%r1)
	stfd	%f13, IFRAME_F(13)(%r1)
	stfd	%f14, IFRAME_F(14)(%r1)
	stfd	%f15, IFRAME_F(15)(%r1)
	stfd	%f16, IFRAME_F(16)(%r1)
	stfd	%f17, IFRAME_F(17)(%r1)
	stfd	%f18, IFRAME_F(18)(%r1)
	stfd	%f19, IFRAME_F(19)(%r1)
	stfd	%f20, IFRAME_F(20)(%r1)
	stfd	%f21, IFRAME_F(21)(%r1)
	stfd	%f22, IFRAME_F(22)(%r1)
	stfd	%f23, IFRAME_F(23)(%r1)
	stfd	%f24, IFRAME_F(24)(%r1)
	stfd	%f25, IFRAME_F(25)(%r1)
	stfd	%f26, IFRAME_F(26)(%r1)
	stfd	%f27, IFRAME_F(27)(%r1)
	stfd	%f28, IFRAME_F(28)(%r1)
	stfd	%f29, IFRAME_F(29)(%r1)
	stfd	%f30, IFRAME_F(30)(%r1)
	stfd	%f31, IFRAME_F(31)(%r1)

	// A floating point register is one half of a VSX register, and whatever
	// writes to it leaves the other half undefined. Userland uses these, so
	// they have to be saved before anything of that kind is done.
	andi.	%r0, %r4, 0x4000		// MSR[PR]
	beq	3f
	.irp	n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, \
		18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	mfvsrld	%r5, \n
	std	%r5, IFRAME_VSR_LOW(\n)(%r1)
	.endr
3:
	mffs	%f0
	stfd	%f0, IFRAME_FPSCR(%r1)

	addi	%r3, %r1, IFRAME_VECTOR
	bl	ppc64le_exception_handler
	nop

	// fall through


/*	Returns from an exception. Also where a new thread starts out when it
	is supposed to begin its life with a prepared iframe.
*/
FUNCTION(ppc64le_exception_return):
	// no interrupts, and not recoverable while SRR0 and SRR1 are loaded
	mfmsr	%r3
	li	%r4, 0x2				// MSR[RI]
	ori	%r4, %r4, 0x8000		// MSR[EE]
	andc	%r3, %r3, %r4
	mtmsrd	%r3, 1

	lfd	%f0, IFRAME_FPSCR(%r1)
	mtfsf	0xff, %f0

	ld	%r4, IFRAME_SRR1(%r1)
	andi.	%r0, %r4, 0x4000		// MSR[PR]
	bne	1f

	lfd	%f0, IFRAME_F(0)(%r1)
	lfd	%f1, IFRAME_F(1)(%r1)
	lfd	%f2, IFRAME_F(2)(%r1)
	lfd	%f3, IFRAME_F(3)(%r1)
	lfd	%f4, IFRAME_F(4)(%r1)
	lfd	%f5, IFRAME_F(5)(%r1)
	lfd	%f6, IFRAME_F(6)(%r1)
	lfd	%f7, IFRAME_F(7)(%r1)
	lfd	%f8, IFRAME_F(8)(%r1)
	lfd	%f9, IFRAME_F(9)(%r1)
	lfd	%f10, IFRAME_F(10)(%r1)
	lfd	%f11, IFRAME_F(11)(%r1)
	lfd	%f12, IFRAME_F(12)(%r1)
	lfd	%f13, IFRAME_F(13)(%r1)
	lfd	%f14, IFRAME_F(14)(%r1)
	lfd	%f15, IFRAME_F(15)(%r1)
	lfd	%f16, IFRAME_F(16)(%r1)
	lfd	%f17, IFRAME_F(17)(%r1)
	lfd	%f18, IFRAME_F(18)(%r1)
	lfd	%f19, IFRAME_F(19)(%r1)
	lfd	%f20, IFRAME_F(20)(%r1)
	lfd	%f21, IFRAME_F(21)(%r1)
	lfd	%f22, IFRAME_F(22)(%r1)
	lfd	%f23, IFRAME_F(23)(%r1)
	lfd	%f24, IFRAME_F(24)(%r1)
	lfd	%f25, IFRAME_F(25)(%r1)
	lfd	%f26, IFRAME_F(26)(%r1)
	lfd	%f27, IFRAME_F(27)(%r1)
	lfd	%f28, IFRAME_F(28)(%r1)
	lfd	%f29, IFRAME_F(29)(%r1)
	lfd	%f30, IFRAME_F(30)(%r1)
	lfd	%f31, IFRAME_F(31)(%r1)
	b	2f

	// Userland gets both halves of its VSX registers back.
1:
	.irp	n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, \
		18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	ld	%r3, IFRAME_F(\n)(%r1)
	ld	%r4, IFRAME_VSR_LOW(\n)(%r1)
	mtvsrdd	\n, %r3, %r4
	.endr
2:

	ld	%r3, IFRAME_SRR0(%r1)
	ld	%r4, IFRAME_SRR1(%r1)
	ld	%r5, IFRAME_LR(%r1)
	ld	%r6, IFRAME_CTR(%r1)
	ld	%r7, IFRAME_XER(%r1)
	ld	%r8, IFRAME_CR(%r1)
	mtsrr0	%r3
	mtsrr1	%r4
	mtlr	%r5
	mtctr	%r6
	mtxer	%r7
	mtcr	%r8

	ld	%r0, IFRAME_R(0)(%r1)
	ld	%r2, IFRAME_R(2)(%r1)
	ld	%r3, IFRAME_R(3)(%r1)
	ld	%r4, IFRAME_R(4)(%r1)
	ld	%r5, IFRAME_R(5)(%r1)
	ld	%r6, IFRAME_R(6)(%r1)
	ld	%r7, IFRAME_R(7)(%r1)
	ld	%r8, IFRAME_R(8)(%r1)
	ld	%r9, IFRAME_R(9)(%r1)
	ld	%r10, IFRAME_R(10)(%r1)
	ld	%r11, IFRAME_R(11)(%r1)
	ld	%r12, IFRAME_R(12)(%r1)
	ld	%r13, IFRAME_R(13)(%r1)
	ld	%r14, IFRAME_R(14)(%r1)
	ld	%r15, IFRAME_R(15)(%r1)
	ld	%r16, IFRAME_R(16)(%r1)
	ld	%r17, IFRAME_R(17)(%r1)
	ld	%r18, IFRAME_R(18)(%r1)
	ld	%r19, IFRAME_R(19)(%r1)
	ld	%r20, IFRAME_R(20)(%r1)
	ld	%r21, IFRAME_R(21)(%r1)
	ld	%r22, IFRAME_R(22)(%r1)
	ld	%r23, IFRAME_R(23)(%r1)
	ld	%r24, IFRAME_R(24)(%r1)
	ld	%r25, IFRAME_R(25)(%r1)
	ld	%r26, IFRAME_R(26)(%r1)
	ld	%r27, IFRAME_R(27)(%r1)
	ld	%r28, IFRAME_R(28)(%r1)
	ld	%r29, IFRAME_R(29)(%r1)
	ld	%r30, IFRAME_R(30)(%r1)
	ld	%r31, IFRAME_R(31)(%r1)
	ld	%r1, IFRAME_R(1)(%r1)
	rfid
FUNCTION_END(ppc64le_exception_return)


/*	void ppc64le_enter_userspace(struct iframe* frame, addr_t kernelStackTop);

	Moves the frame to the top of the kernel stack, which is where an
	exception from userland would have put it, and returns from that
	exception. The frame may be anywhere below on the same stack. Interrupts
	have to be disabled.
*/
FUNCTION(ppc64le_enter_userspace):
	subi	%r1, %r4, EXCEPTION_FRAME_SIZE
	clrrdi	%r1, %r1, 4
	li	%r5, 0
	std	%r5, 0(%r1)

	// The two may overlap, and the destination is the upper one: copy from
	// the end.
	li	%r5, (EXCEPTION_FRAME_SIZE - IFRAME_VECTOR) / 8
	mtctr	%r5
	addi	%r3, %r3, EXCEPTION_FRAME_SIZE - IFRAME_VECTOR
	addi	%r4, %r1, EXCEPTION_FRAME_SIZE
1:	ldu	%r5, -8(%r3)
	stdu	%r5, -8(%r4)
	bdnz	1b

	b	ppc64le_exception_return
FUNCTION_END(ppc64le_enter_userspace)
