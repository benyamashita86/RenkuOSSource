/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_KERNEL_H
#define _KERNEL_ARCH_PPC64LE_KERNEL_H


#ifndef _ASSEMBLER
#ifdef __cplusplus
#	include <arch/cpu.h>
#endif
#endif


// With the radix MMU the two top bits of an address select the translation
// tree: 0b00 is the tree of the current process, 0b11 the kernel's. Each of
// them covers 52 bits.

// Base of the kernel address space.
#define KERNEL_BASE				0xc000000000000000
#define KERNEL_SIZE				0x0001000000000000
#define KERNEL_TOP				(KERNEL_BASE + (KERNEL_SIZE - 1))

// The kernel image is linked here. The lower half of the kernel address
// space is left to the mapping of the physical memory.
#define KERNEL_LOAD_BASE		0xc000800000000000

// Userspace address space layout.
#define USER_BASE				0x0000000000100000
#define USER_BASE_ANY			USER_BASE
#define USER_TOP				(0x0000800000000000 - 1)
#define USER_SIZE				(USER_TOP - USER_BASE + 1)

#define KERNEL_USER_DATA_BASE	0x0000600000000000
#define USER_STACK_REGION		0x0000700000000000
#define USER_STACK_REGION_SIZE	((USER_TOP - USER_STACK_REGION) + 1)


#endif	/* _KERNEL_ARCH_PPC64LE_KERNEL_H */
