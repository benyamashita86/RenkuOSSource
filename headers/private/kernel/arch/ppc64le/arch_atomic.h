/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_ATOMIC_H
#define _KERNEL_ARCH_PPC64LE_ATOMIC_H


static inline void
memory_read_barrier_inline(void)
{
	asm volatile("lwsync" : : : "memory");
}


static inline void
memory_write_barrier_inline(void)
{
	asm volatile("lwsync" : : : "memory");
}


static inline void
memory_full_barrier_inline(void)
{
	asm volatile("sync" : : : "memory");
}


#define memory_read_barrier		memory_read_barrier_inline
#define memory_write_barrier	memory_write_barrier_inline
#define memory_full_barrier		memory_full_barrier_inline


#endif	// _KERNEL_ARCH_PPC64LE_ATOMIC_H
