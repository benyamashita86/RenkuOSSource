/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <platform_arch.h>

#include <boot/platform.h>
#include <boot/stage2.h>
#include <boot/stdio.h>
#include <kernel.h>
#include <platform/openfirmware/openfirmware.h>


//#define TRACE_MMU
#ifdef TRACE_MMU
#	define TRACE(x...) dprintf(x)
#else
#	define TRACE(x...) ;
#endif


// The firmware starts us in real mode, and that is where the boot loader
// stays: all memory is accessed by its physical address, and the firmware
// keeps track of who owns what.
//
// TODO: The kernel has to be entered with the MMU enabled and running at
// KERNEL_LOAD_BASE. Building the radix tree for that, and translating
// between the two address spaces, is still missing.


extern "C" void*
arch_mmu_allocate(void* address, size_t size, uint8 protection,
	bool exactAddress)
{
	size = ROUNDUP(size, B_PAGE_SIZE);

	if (exactAddress) {
		if (of_claim(address, size, 0) == address)
			return address;
		return NULL;
	}

	// let the firmware pick the place
	void* base = of_claim(NULL, size, B_PAGE_SIZE);
	if (base == (void*)(addr_t)OF_FAILED)
		return NULL;

	TRACE("arch_mmu_allocate(): %p, %lu bytes\n", base, size);
	return base;
}


extern "C" status_t
arch_mmu_free(void* address, size_t size)
{
	of_release(address, ROUNDUP(size, B_PAGE_SIZE));
	return B_OK;
}


extern "C" void*
arch_mmu_map_device(void* physicalAddress, size_t size)
{
	// nothing to map in real mode
	return physicalAddress;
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
	return B_OK;
}
