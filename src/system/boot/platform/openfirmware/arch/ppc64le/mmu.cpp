/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "mmu.h"

#include <string.h>

#include <ByteOrder.h>

#include <arch_kernel.h>
#include <arch_mmu.h>
#include <boot/addr_range.h>
#include <boot/kernel_args.h>
#include <boot/platform.h>
#include <boot/stage2.h>
#include <boot/stdio.h>
#include <kernel.h>
#include <platform_arch.h>
#include <platform/openfirmware/devices.h>
#include <platform/openfirmware/openfirmware.h>

#include "support.h"


//#define TRACE_MMU
#ifdef TRACE_MMU
#	define TRACE(x...) dprintf(x)
#else
#	define TRACE(x...) ;
#endif


// The firmware starts us in real mode, and that is where the boot loader
// stays: it accesses all memory by its physical address, and leaves it to
// the firmware to keep track of what is free.
//
// The kernel, however, runs in its own address space. Everything that is
// allocated on its behalf therefore gets a virtual address as well, counted
// up from KERNEL_LOAD_BASE. The generic boot loader code only sees the
// physical side, and asks for the translation where it needs it.
//
// Right before the kernel is started, the regions are entered into a radix
// tree, together with a mapping of the complete physical memory at
// KERNEL_BASE.


struct memory_region {
	addr_t		virtual_address;
	phys_addr_t	physical_address;
	size_t		size;
	uint32		protection;
	size_t		allocated;
		// how much of it has been handed out; that is what the kernel gets
	bool		used;
};

// The boot loader's heap is one of the regions, so the bookkeeping cannot
// be allocated from it.
static const int32 kMaxMemoryRegions = 64;

// What is allocated for the kernel comes out of chunks of this size: the
// kernel arguments have room for few ranges of allocated memory, while a
// system with all of its boot modules needs more than a hundred allocations.
static const size_t kChunkSize = 16 * 1024 * 1024;

// GCC defined globals
extern uint8 __text_begin;
extern uint8 __text_end;
extern uint8 __data_begin;
extern uint8 __stack_top;

// the physical memory that is reserved for the exception vectors
static const size_t kLowMemorySize = 0x10000;

// what the page tables are allocated from
static const size_t kTablePoolSize = 2 * 1024 * 1024;

static memory_region sRegions[kMaxMemoryRegions];
static memory_region* sCurrentChunk;
static addr_t sTablePool;
static addr_t sTablePoolEnd;

// memory that is handed to the kernel as allocated, but not mapped
static const uint32 kMaxReservedRanges = 4;
static addr_range sReservedRanges[kMaxReservedRanges];
static uint32 sReservedRangeCount;
static addr_t sNextVirtualAddress = KERNEL_LOAD_BASE;
static uint64* sPageTableRoot;


static memory_region*
allocate_region(phys_addr_t physicalAddress, size_t size, uint32 protection)
{
	for (int32 i = 0; i < kMaxMemoryRegions; i++) {
		memory_region& region = sRegions[i];
		if (region.used)
			continue;

		region.virtual_address = sNextVirtualAddress;
		region.physical_address = physicalAddress;
		region.size = size;
		region.protection = protection;
		region.allocated = size;
		region.used = true;

		// leave a page unmapped between the regions
		sNextVirtualAddress += size + B_PAGE_SIZE;
		return &region;
	}

	return NULL;
}


static void*
allocate_physical(size_t size, size_t alignment)
{
	while (true) {
		void* address = of_claim(NULL, size, alignment);
		if (address == (void*)(addr_t)OF_FAILED)
			return NULL;

		// The firmware considers the memory it has loaded us through free
		// again, but the first pages are where the kernel puts its exception
		// vectors. Whatever lies there stays claimed and unused.
		if ((addr_t)address >= kLowMemorySize)
			return address;

		dprintf("not using low memory at %p\n", address);
	}
}


/*!	Allocates memory that the kernel has to leave alone: it is not part of
	its address space, and stays out of the hands of its page allocator.
*/
void*
mmu_allocate_reserved_memory(size_t size)
{
	if (sReservedRangeCount == kMaxReservedRanges)
		return NULL;

	size = ROUNDUP(size, B_PAGE_SIZE);
	void* address = allocate_physical(size, B_PAGE_SIZE);
	if (address == NULL)
		return NULL;

	sReservedRanges[sReservedRangeCount].start = (addr_t)address;
	sReservedRanges[sReservedRangeCount].size = size;
	sReservedRangeCount++;

	return address;
}


//	#pragma mark - radix tree


/*!	Tells the kernel that the range is in use. There is only room for a few
	of them in the kernel args, and memory the kernel does not know about gets
	handed out again, so running out is fatal.
*/
static void
mark_physical_allocated(phys_addr_t address, size_t size)
{
	if (insert_physical_allocated_range(address, size) != B_OK)
		panic("too many allocated physical memory ranges");
}


/*!	The tables come out of a single block of memory, so that they don't take
	a range each in the kernel args.
*/
static uint64*
allocate_table(size_t entries)
{
	if (sTablePool == 0) {
		sTablePool = (addr_t)allocate_physical(kTablePoolSize,
			RADIX_ROOT_ENTRIES * sizeof(uint64));
		if (sTablePool == 0)
			panic("out of memory for the page tables");

		sTablePoolEnd = sTablePool + kTablePoolSize;
		mark_physical_allocated(sTablePool, kTablePoolSize);
	}

	// a table has to be aligned to its size
	size_t size = entries * sizeof(uint64);
	addr_t table = ROUNDUP(sTablePool, size);
	if (table + size > sTablePoolEnd)
		panic("out of memory for the page tables");

	sTablePool = table + size;

	memset((void*)table, 0, size);
	return (uint64*)table;
}


/*!	Returns the table of the given level that is responsible for the address,
	creating the ones on the way as needed. Level 0 is the root.
*/
static uint64*
get_table(addr_t virtualAddress, int32 level)
{
	uint64* table = sPageTableRoot;

	for (int32 i = 0; i < level; i++) {
		uint64* entry = &table[radix_index(virtualAddress, i)];
		uint64 value = radix_entry_get(entry);
		if ((value & RADIX_PTE_VALID) == 0) {
			uint64* next = allocate_table(RADIX_ENTRIES);
			value = RADIX_PTE_VALID | (addr_t)next | RADIX_INDEX_BITS;
			radix_entry_set(entry, value);
		}

		table = (uint64*)(value & RADIX_PTE_ADDRESS_MASK);
	}

	return table;
}


static void
map_range(addr_t virtualAddress, phys_addr_t physicalAddress, size_t size,
	uint64 flags, bool largePages)
{
	TRACE("map_range(): %#lx -> %#lx, %#lx bytes\n", virtualAddress,
		physicalAddress, size);

	flags |= RADIX_PTE_VALID | RADIX_PTE_LEAF | RADIX_PTE_PRIVILEGED
		| RADIX_PTE_REFERENCED | RADIX_PTE_CHANGED;

	while (size > 0) {
		// use the largest page that fits, if allowed to: 1 GB, 2 MB, or 4 kB
		int32 level = 3;
		size_t pageSize = B_PAGE_SIZE;
		if (!largePages) {
			// nothing to choose
		} else if (((virtualAddress | physicalAddress) & ((1UL << 30) - 1))
				== 0
			&& size >= (1UL << 30)) {
			level = 1;
			pageSize = 1UL << 30;
		} else if (((virtualAddress | physicalAddress) & ((1UL << 21) - 1))
				== 0
			&& size >= (1UL << 21)) {
			level = 2;
			pageSize = 1UL << 21;
		}

		uint64* table = get_table(virtualAddress, level);
		radix_entry_set(&table[radix_index(virtualAddress, level)],
			physicalAddress | flags);

		virtualAddress += pageSize;
		physicalAddress += pageSize;
		size -= pageSize;
	}
}


//	#pragma mark -


static void
find_physical_memory_ranges(phys_addr_t& _end)
{
	intptr_t root = of_finddevice("/");
	int32 addressCells = of_address_cells(root);
	int32 sizeCells = of_size_cells(root);
	if (addressCells < 1 || addressCells > 2 || sizeCells < 1
		|| sizeCells > 2) {
		panic("unsupported cell sizes for the memory nodes");
	}

	_end = 0;

	char path[256];
	intptr_t cookie = 0;
	while (of_get_next_device(&cookie, root, "memory", path, sizeof(path))
			== B_OK) {
		intptr_t node = of_finddevice(path);
		if (node == OF_FAILED)
			continue;

		// "reg" is a list of big endian address and size pairs
		uint32 cells[64];
		int length = of_getprop(node, "reg", cells, sizeof(cells));
		if (length <= 0)
			continue;

		int32 count = length / sizeof(uint32);
		for (int32 i = 0; i + addressCells + sizeCells <= count;) {
			uint64 start = 0;
			for (int32 k = 0; k < addressCells; k++)
				start = (start << 32) | B_BENDIAN_TO_HOST_INT32(cells[i++]);
			uint64 size = 0;
			for (int32 k = 0; k < sizeCells; k++)
				size = (size << 32) | B_BENDIAN_TO_HOST_INT32(cells[i++]);

			if (size == 0)
				continue;

			dprintf("physical memory: %#" B_PRIx64 " - %#" B_PRIx64 "\n",
				start, start + size);
			if (insert_physical_memory_range(start, size) != B_OK)
				panic("too many physical memory ranges");
			if (start + size > _end)
				_end = start + size;
		}
	}

	if (_end == 0)
		panic("found no physical memory");
}


void
mmu_init_for_kernel(void)
{
	gKernelArgs.num_physical_memory_ranges = 0;
	gKernelArgs.num_physical_allocated_ranges = 0;
	gKernelArgs.num_virtual_allocated_ranges = 0;
	gKernelArgs.arch_args.num_virtual_ranges_to_keep = 0;

	phys_addr_t physicalEnd;
	find_physical_memory_ranges(physicalEnd);

	sPageTableRoot = allocate_table(RADIX_ROOT_ENTRIES);

	// map the complete physical memory at the base of the kernel address
	// space
	for (uint32 i = 0; i < gKernelArgs.num_physical_memory_ranges; i++) {
		const addr_range& range = gKernelArgs.physical_memory_range[i];
		map_range(KERNEL_BASE + range.start, range.start, range.size,
			RADIX_PTE_READ | RADIX_PTE_WRITE | RADIX_PTE_EXECUTE, true);
			// executable, since the exception vectors are entered through
			// this mapping
	}

	// The first pages of the physical memory belong to the exception
	// vectors.
	mark_physical_allocated(0, kLowMemorySize);

	for (uint32 i = 0; i < sReservedRangeCount; i++) {
		mark_physical_allocated(sReservedRanges[i].start,
			sReservedRanges[i].size);
	}

	gKernelArgs.arch_args.physical_map.start = KERNEL_BASE;
	gKernelArgs.arch_args.physical_map.size = physicalEnd;

	// and whatever has been allocated for the kernel where it expects it
	for (int32 i = 0; i < kMaxMemoryRegions; i++) {
		const memory_region& region = sRegions[i];
		if (!region.used)
			continue;

		uint64 flags = RADIX_PTE_READ;
		if ((region.protection & B_WRITE_AREA) != 0)
			flags |= RADIX_PTE_WRITE;
		if ((region.protection & B_EXECUTE_AREA) != 0)
			flags |= RADIX_PTE_EXECUTE;

		// The part of a chunk nobody has asked for stays out of it.
		if (region.allocated == 0)
			continue;

		// in small pages only: the kernel takes this apart again, page by
		// page
		map_range(region.virtual_address, region.physical_address,
			region.allocated, flags, false);

		if (insert_virtual_allocated_range(region.virtual_address,
				region.allocated) != B_OK) {
			panic("too many allocated virtual memory ranges");
		}
		mark_physical_allocated(region.physical_address, region.allocated);
	}

	// The process table. Its first entry is the one of the kernel, and the
	// only one that matters until the kernel sets up its own.
	radix_process_table_entry* processTable
		= (radix_process_table_entry*)allocate_physical(B_PAGE_SIZE,
			B_PAGE_SIZE);
	if (processTable == NULL)
		panic("out of memory for the process table");

	memset(processTable, 0, B_PAGE_SIZE);
	mark_physical_allocated((addr_t)processTable, B_PAGE_SIZE);
	radix_entry_set(&processTable[0].tree, RADIX_PRTE_TREE_SIZE
		| (addr_t)sPageTableRoot | RADIX_ROOT_INDEX_BITS);

	gKernelArgs.arch_args.page_table_root = (addr_t)sPageTableRoot;
	gKernelArgs.arch_args.process_table.start = (addr_t)processTable;
	gKernelArgs.arch_args.process_table.size = B_PAGE_SIZE;

	sort_address_ranges(gKernelArgs.physical_allocated_range,
		gKernelArgs.num_physical_allocated_ranges);
	sort_address_ranges(gKernelArgs.virtual_allocated_range,
		gKernelArgs.num_virtual_allocated_ranges);

	dprintf("page table root at %p, process table at %p\n", sPageTableRoot,
		processTable);
}


//	#pragma mark - platform and architecture hooks


extern "C" void*
arch_mmu_allocate(void* address, size_t size, uint8 protection,
	bool exactAddress)
{
	// The requested address is ignored: the kernel and its modules are
	// relocatable, and nothing else cares.
	if (exactAddress)
		return NULL;

	size = ROUNDUP(size, B_PAGE_SIZE);

	// from the chunk in use, if it has the room
	if (sCurrentChunk != NULL
		&& sCurrentChunk->size - sCurrentChunk->allocated >= size) {
		void* base = (void*)(sCurrentChunk->physical_address
			+ sCurrentChunk->allocated);
		sCurrentChunk->allocated += size;
		return base;
	}

	// Otherwise start a new one. Whatever is left of the old one is lost.
	size_t chunkSize = max_c(size, kChunkSize);
	void* base = allocate_physical(chunkSize, B_PAGE_SIZE);
	if (base == NULL && chunkSize > size) {
		chunkSize = size;
		base = allocate_physical(chunkSize, B_PAGE_SIZE);
	}
	if (base == NULL)
		return NULL;

	memory_region* region = allocate_region((addr_t)base, chunkSize,
		B_READ_AREA | B_WRITE_AREA | B_EXECUTE_AREA);
	if (region == NULL) {
		of_release(base, chunkSize);
		return NULL;
	}

	region->allocated = size;
	sCurrentChunk = region;

	TRACE("arch_mmu_allocate(): %p -> %#lx, %lu bytes\n", base,
		region->virtual_address, size);
	return base;
}


extern "C" status_t
arch_mmu_free(void* address, size_t size)
{
	size = ROUNDUP(size, B_PAGE_SIZE);

	for (int32 i = 0; i < kMaxMemoryRegions; i++) {
		memory_region& region = sRegions[i];
		if (!region.used || (addr_t)address < region.physical_address
			|| (addr_t)address >= region.physical_address + region.size) {
			continue;
		}

		// Only what has been allocated last can be given back. Anything
		// else stays with the kernel, which has no use for it.
		if ((addr_t)address + size
				== region.physical_address + region.allocated) {
			region.allocated -= size;
		}

		return B_OK;
	}

	return B_BAD_VALUE;
}


extern "C" void*
arch_mmu_map_device(void* physicalAddress, size_t size)
{
	// nothing to map in real mode
	return physicalAddress;
}


extern "C" status_t
platform_bootloader_address_to_kernel_address(void* address, addr_t* _result)
{
	for (int32 i = 0; i < kMaxMemoryRegions; i++) {
		const memory_region& region = sRegions[i];
		if (region.used && (addr_t)address >= region.physical_address
			&& (addr_t)address < region.physical_address + region.size) {
			*_result = (addr_t)address - region.physical_address
				+ region.virtual_address;
			return B_OK;
		}
	}

	return B_ERROR;
}


extern "C" status_t
platform_kernel_address_to_bootloader_address(addr_t address, void **_result)
{
	for (int32 i = 0; i < kMaxMemoryRegions; i++) {
		const memory_region& region = sRegions[i];
		if (region.used && address >= region.virtual_address
			&& address < region.virtual_address + region.size) {
			*_result = (void*)(address - region.virtual_address
				+ region.physical_address);
			return B_OK;
		}
	}

	return B_ERROR;
}


extern "C" status_t
arch_set_callback(void)
{
	// we don't take over memory management from the firmware
	return B_OK;
}


extern "C" status_t
arch_mmu_init(void)
{
	// The kernel gets its arguments from our data segment, so the boot
	// loader itself has to be part of its address space.
	addr_t start = ROUNDDOWN((addr_t)&__text_begin, B_PAGE_SIZE);
	addr_t end = ROUNDUP((addr_t)&__stack_top, B_PAGE_SIZE);

	// The firmware has only claimed the two segments it has loaded. Take
	// the space between them as well, or it hands that out to us later, in
	// the middle of what is entered as a single region here.
	addr_t gapStart = ROUNDUP((addr_t)&__text_end, B_PAGE_SIZE);
	addr_t gapEnd = ROUNDDOWN((addr_t)&__data_begin, B_PAGE_SIZE);
	if (gapEnd > gapStart
		&& of_claim((void*)gapStart, gapEnd - gapStart, 0)
			!= (void*)gapStart) {
		panic("failed to claim the boot loader's own memory");
	}

	if (allocate_region(start, end - start,
			B_READ_AREA | B_WRITE_AREA | B_EXECUTE_AREA) == NULL) {
		return B_NO_MEMORY;
	}

	return B_OK;
}
