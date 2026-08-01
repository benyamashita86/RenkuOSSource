/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_INT_H
#define _KERNEL_ARCH_PPC64LE_INT_H


#include <SupportDefs.h>


#define NUM_IO_VECTORS	256


#ifndef _ASSEMBLER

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
