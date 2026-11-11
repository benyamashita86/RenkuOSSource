/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_CPU_H
#define _KERNEL_ARCH_PPC64LE_CPU_H


// machine state register
#define MSR_SF		(1UL << 63)		// 64 bit mode
#define MSR_HV		(1UL << 60)		// hypervisor state
#define MSR_VEC		(1UL << 25)		// AltiVec available
#define MSR_VSX		(1UL << 23)		// VSX available
#define MSR_EE		(1UL << 15)		// external interrupts enabled
#define MSR_PR		(1UL << 14)		// problem state (userland)
#define MSR_FP		(1UL << 13)		// floating point available
#define MSR_ME		(1UL << 12)		// machine check enabled
#define MSR_SE		(1UL << 10)		// trace after each instruction
#define MSR_IR		(1UL << 5)		// instruction address translation
#define MSR_DR		(1UL << 4)		// data address translation
#define MSR_RI		(1UL << 1)		// recoverable interrupt
#define MSR_LE		(1UL << 0)		// little endian mode

// what userland runs with
#define MSR_USER_DEFAULT	(MSR_SF | MSR_VEC | MSR_VSX | MSR_EE | MSR_PR \
	| MSR_FP | MSR_ME | MSR_IR | MSR_DR | MSR_RI | MSR_LE)

// special purpose registers
#define SPR_XER		1
#define SPR_LR		8
#define SPR_CTR		9
#define SPR_DSISR	18
#define SPR_DAR		19
#define SPR_DEC		22
#define SPR_SRR0	26
#define SPR_SRR1	27
#define SPR_PIDR	48
#define SPR_TBL		268
#define SPR_SPRG0	272
#define SPR_SPRG1	273
#define SPR_SPRG2	274
#define SPR_SPRG3	275
#define SPR_PVR		287
#define SPR_LPCR	318
#define SPR_PTCR	464

#define CPU_MAX_CACHE_LEVEL	8

#define CACHE_LINE_SIZE		128


#ifndef _ASSEMBLER

#include <SupportDefs.h>


// The register state saved on the kernel stack when an exception is taken.
// arch_fork_arg embeds it by value, so it has to be complete before
// arch_thread_types.h is included below.
struct iframe {
	uint64 vector;
	uint64 srr0;
	uint64 srr1;
	uint64 dar;
	uint64 dsisr;
	uint64 lr;
	uint64 cr;
	uint64 xer;
	uint64 ctr;
	uint64 fpscr;
	uint64 r[32];
	double f[32];
	uint64 vsr_low[32];
		// the other halves of the VSX registers the floating point registers
		// are part of, only saved when the exception comes from userland
};

#include <arch/ppc64le/arch_thread_types.h>
#include <kernel.h>

#define arch_cpu_enable_user_access()
#define arch_cpu_disable_user_access()

typedef struct arch_cpu_info {
	int null;
} arch_cpu_info;

#define eieio()		asm volatile("eieio")
#define isync()		asm volatile("isync")
#define ppc_sync()	asm volatile("sync")


#ifdef __cplusplus
extern "C" {
#endif


static inline uint64
get_msr(void)
{
	uint64 value;
	asm volatile("mfmsr %0" : "=r" (value));
	return value;
}


static inline void
set_msr(uint64 value)
{
	asm volatile("mtmsrd %0" : : "r" (value));
}


static inline uint32
get_pvr(void)
{
	uint64 value;
	asm volatile("mfpvr %0" : "=r" (value));
	return (uint32)value;
}


static inline uint64
get_time_base(void)
{
	uint64 value;
	asm volatile("mftb %0" : "=r" (value));
	return value;
}


static inline void
arch_cpu_pause(void)
{
	// lower the SMT thread priority while spinning, and restore it
	asm volatile("or 1,1,1; or 2,2,2");
}


void arch_cpu_idle(void);


#ifdef __cplusplus
}
#endif


// PowerPC processor version (the upper 16 bits of the PVR).
enum ppc64le_processor_version {
	IBM_POWER8E		= 0x004b,
	IBM_POWER8NVL	= 0x004c,
	IBM_POWER8		= 0x004d,
	IBM_POWER9		= 0x004e,
	IBM_POWER10		= 0x0080,
};

#endif	// !_ASSEMBLER

// Use of the special purpose registers:
// SPRG0: per CPU exception context
// SPRG1: scratch
// SPRG2: current Thread*


#endif	/* _KERNEL_ARCH_PPC64LE_CPU_H */
