/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_INT_H
#define _KERNEL_ARCH_PPC64LE_INT_H


#ifndef _ASSEMBLER
#	include <SupportDefs.h>
#endif


#define NUM_IO_VECTORS	256


// The exception vectors are copied to low memory, far away from the kernel,
// and find everything they need through the structure below. SPRG0 points to
// the one of the current CPU. The offsets are used by the assembly code.
#define CPU_EXCEPTION_CONTEXT_R10			0
#define CPU_EXCEPTION_CONTEXT_R11			8
#define CPU_EXCEPTION_CONTEXT_R12			16
#define CPU_EXCEPTION_CONTEXT_LR			24
#define CPU_EXCEPTION_CONTEXT_HANDLER		32
#define CPU_EXCEPTION_CONTEXT_TOC			40
#define CPU_EXCEPTION_CONTEXT_KERNEL_STACK	48

// Where the processor enters the vectors when it has been told to leave
// address translation on: 0xc000000000004000 plus the offset of the vector.
// That is physical address 0x4000 in our mapping of the physical memory.
#define EXCEPTION_VECTORS_PHYSICAL_BASE		0x4000

// The argument buffer for RTAS calls has to be accessible in real mode, too.
// It gets the page at this address, in the low memory the boot loader has
// set aside.
#define RTAS_ARGUMENTS_PHYSICAL_ADDRESS		0x8000


#ifndef _ASSEMBLER

struct ppc64le_cpu_exception_context {
	// registers the vector code has to free up before it can do anything
	uint64	scratch_r10;
	uint64	scratch_r11;
	uint64	scratch_r12;
	uint64	scratch_lr;

	uint64	handler;		// the common exception entry in the kernel
	uint64	toc;			// the kernel's TOC pointer
	uint64	kernel_stack;	// top of the kernel stack of the current thread,
							// used when coming from userland
};

#ifdef __cplusplus
extern "C" {
#endif

struct ppc64le_cpu_exception_context* ppc64le_get_cpu_exception_context(
	int32 cpu);

// The interrupt sources of the machine have numbers of their own, which are
// too large to be used as vectors. This returns the vector for a source,
// assigning one if it has none yet, or a negative value if there is none
// left.
int32 ppc64le_allocate_interrupt_vector(uint32 source);

// The same for several sources at once, which get consecutive vectors, the
// first of which is returned.
int32 ppc64le_allocate_interrupt_vectors(const uint32* sources, uint32 count);
void ppc64le_free_interrupt_vectors(int32 first, uint32 count);

void ppc64le_init_cpu_exception_context(int32 cpu);
void ppc64le_accept_interrupts(void);
void ppc64le_send_inter_processor_interrupt(int32 cpu);

// what the firmware and the hypervisor call a CPU
uint32 ppc64le_cpu_id(int32 cpu);

#ifdef __cplusplus
}
#endif


static inline void
arch_int_enable_interrupts_inline(void)
{
	uint64 msr;
	asm volatile("mfmsr %0" : "=r" (msr));
	msr |= 1UL << 15;
	asm volatile("mtmsrd %0, 1" : : "r" (msr));
}


static inline int
arch_int_disable_interrupts_inline(void)
{
	uint64 msr;
	asm volatile("mfmsr %0" : "=r" (msr));
	asm volatile("mtmsrd %0, 1" : : "r" (msr & ~(1UL << 15)));
	return (int)((msr >> 15) & 1);
}


static inline void
arch_int_restore_interrupts_inline(int oldState)
{
	if (oldState != 0)
		arch_int_enable_interrupts_inline();
}


static inline bool
arch_int_are_interrupts_enabled_inline(void)
{
	uint64 msr;
	asm volatile("mfmsr %0" : "=r" (msr));
	return (msr & (1UL << 15)) != 0;
}


// map the functions to the inline versions
#define arch_int_enable_interrupts()	arch_int_enable_interrupts_inline()
#define arch_int_disable_interrupts()	arch_int_disable_interrupts_inline()
#define arch_int_restore_interrupts(status)	\
	arch_int_restore_interrupts_inline(status)
#define arch_int_are_interrupts_enabled()	\
	arch_int_are_interrupts_enabled_inline()

#endif	// !_ASSEMBLER


#endif /* _KERNEL_ARCH_PPC64LE_INT_H */
