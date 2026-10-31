/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_MMU_H
#define _KERNEL_ARCH_PPC64LE_MMU_H


#include <ByteOrder.h>
#include <SupportDefs.h>


// The radix tree MMU of the ISA 3.0 (POWER9).
//
// An address space is described by a tree with four levels. With 4 kB
// pages and 52 address bits the root indexes 13 bits, and each of the
// following levels 9. Unlike everything else in a little endian system, the
// tables are always stored big endian.
//
// The tree of a process is found through the process table, which is
// indexed by the PID register. Entry 0 belongs to the kernel: addresses
// whose two top bits are set are always translated through it.

#define RADIX_ADDRESS_BITS		52
#define RADIX_ROOT_INDEX_BITS	13
#define RADIX_INDEX_BITS		9
#define RADIX_ROOT_ENTRIES		(1 << RADIX_ROOT_INDEX_BITS)
#define RADIX_ENTRIES			(1 << RADIX_INDEX_BITS)
#define RADIX_LEVELS			4

// the number of address bits a single entry of each level covers
#define RADIX_ROOT_SHIFT		39
#define RADIX_LEVEL2_SHIFT		30
#define RADIX_LEVEL3_SHIFT		21
#define RADIX_PAGE_SHIFT		12

// page table and page directory entries
#define RADIX_PTE_VALID			0x8000000000000000UL
#define RADIX_PTE_LEAF			0x4000000000000000UL
#define RADIX_PTE_ADDRESS_MASK	0x01fffffffffff000UL
#define RADIX_PTE_REFERENCED	0x0000000000000100UL
#define RADIX_PTE_CHANGED		0x0000000000000080UL
#define RADIX_PTE_PRIVILEGED	0x0000000000000008UL
#define RADIX_PTE_READ			0x0000000000000004UL
#define RADIX_PTE_WRITE			0x0000000000000002UL
#define RADIX_PTE_EXECUTE		0x0000000000000001UL

// A directory entry holds the address of the next table and the number of
// address bits it indexes.
#define RADIX_PDE_INDEX_MASK	0x000000000000001fUL

// process table entry: the size of the address space is split in two fields
#define RADIX_PRTE_TREE_SIZE \
	((((uint64)(RADIX_ADDRESS_BITS - 31) >> 3) << 61) \
		| (((uint64)(RADIX_ADDRESS_BITS - 31) & 7) << 5))

#define RADIX_PROCESS_TABLE_ENTRY_SIZE	16


#ifndef _ASSEMBLER

struct radix_process_table_entry {
	uint64	tree;		// size and root of the radix tree
	uint64	reserved;
};


static inline uint64
radix_entry_get(const uint64* entry)
{
	return B_BENDIAN_TO_HOST_INT64(*entry);
}


static inline void
radix_entry_set(uint64* entry, uint64 value)
{
	*entry = B_HOST_TO_BENDIAN_INT64(value);
}


static inline uint32
radix_index(addr_t address, int32 level)
{
	// level 0 is the root
	if (level == 0) {
		return (address >> RADIX_ROOT_SHIFT) & (RADIX_ROOT_ENTRIES - 1);
	}

	return (address >> (RADIX_LEVEL2_SHIFT - (level - 1) * RADIX_INDEX_BITS))
		& (RADIX_ENTRIES - 1);
}



// POWER9 has two errata that let a translation survive a tlbie: one leaves it
// in the ERAT, which takes a second tlbie with PID 0 to get rid of, the other
// affects stores in flight and takes a repetition of the tlbie. Since nothing
// here is specific to a processor revision yet, both are always worked
// around.


/*!	Removes the translation of a single 4 kB page of the address space with
	the given PID from the TLBs of all CPUs.
*/
static inline void
radix_invalidate_page(addr_t address, uint32 pid)
{
	uint64 rb = address & ~(addr_t)0xfff;
	uint64 rs = (uint64)pid << 32;
	uint64 zero = 0;
	asm volatile("ptesync; tlbie %0, %1, 0, 1, 1;"
		"ptesync; tlbie %0, %2, 0, 1, 1;"
		"ptesync; tlbie %0, %1, 0, 1, 1;"
		"eieio; tlbsync; ptesync"
		: : "r" (rb), "r" (rs), "r" (zero) : "memory");
}


/*!	Removes all translations of the address space with the given PID,
	including the cached upper levels of its tree.
*/
static inline void
radix_invalidate_address_space(uint32 pid)
{
	uint64 all = 0x400;
		// IS = 1: everything that matches the PID
	uint64 rs = (uint64)pid << 32;
	uint64 zero = 0;
	uint64 unused = (((uint64)1 << RADIX_ADDRESS_BITS) - 1) & ~(uint64)0xfff;
		// any single address will do for the repetition
	asm volatile("ptesync; tlbie %0, %1, 2, 1, 1;"
		"ptesync; tlbie %0, %2, 0, 1, 1;"
		"ptesync; tlbie %3, %1, 0, 1, 1;"
		"eieio; tlbsync; ptesync"
		: : "r" (all), "r" (rs), "r" (zero), "r" (unused) : "memory");
}

#endif	// !_ASSEMBLER


// hypervisor calls of a logical partition
#define H_SUCCESS				0
#define H_GET_TERM_CHAR			0x54
#define H_PUT_TERM_CHAR			0x58
#define H_EOI					0x64
#define H_CPPR					0x68
#define H_IPI					0x6c
#define H_XIRR					0x74
#define H_CEDE					0xe0
#define H_SET_MODE				0x31c
#define H_REGISTER_PROC_TBL		0x37c

// H_SET_MODE: the endianness exceptions are taken in
#define H_SET_MODE_RESOURCE_LE	4
#define H_SET_MODE_ENDIAN_LITTLE	1

// H_REGISTER_PROC_TBL
#define H_PROC_TABLE_NEW		0x18
#define H_PROC_TABLE_RADIX		0x04
#define H_PROC_TABLE_GTSE		0x01
	// the guest invalidates its translations itself


#endif	/* _KERNEL_ARCH_PPC64LE_MMU_H */
