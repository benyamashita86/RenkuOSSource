/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <KernelExport.h>

#include <kernel.h>

#include <arch_mmu.h>
#include <arch/vm_translation_map.h>
#include <boot/kernel_args.h>
#include <vm/vm.h>
#include <vm/vm_priv.h>
#include <vm/VMAddressSpace.h>

#include <new>
#include <string.h>

#include "PPC64LEVMTranslationMap.h"


//#define TRACE_VM_TMAP
#ifdef TRACE_VM_TMAP
#	define TRACE(x...) dprintf(x)
#else
#	define TRACE(x...) ;
#endif


addr_t gPhysicalMapBase;

static phys_addr_t sKernelRoot;
static char sPhysicalPageMapperData[sizeof(PPC64LEVMPhysicalPageMapper)];


status_t
arch_vm_translation_map_create_map(bool kernel, VMTranslationMap** _map)
{
	PPC64LEVMTranslationMap* map = new(std::nothrow) PPC64LEVMTranslationMap(
		kernel, kernel ? sKernelRoot : 0);
	if (map == NULL)
		return B_NO_MEMORY;

	status_t status = map->Init();
	if (status != B_OK) {
		delete map;
		return status;
	}

	*_map = map;
	return B_OK;
}


status_t
arch_vm_translation_map_init(kernel_args* args,
	VMPhysicalPageMapper** _physicalPageMapper)
{
	TRACE("arch_vm_translation_map_init()\n");

	// The boot loader has built the kernel's tree, and mapped all of the
	// physical memory, which is how the tables themselves are accessed.
	gPhysicalMapBase = args->arch_args.physical_map.start;
	sKernelRoot = args->arch_args.page_table_root;

	ppc64le_process_table_init(args->arch_args.process_table.start,
		args->arch_args.process_table.size);

	*_physicalPageMapper = new(&sPhysicalPageMapperData)
		PPC64LEVMPhysicalPageMapper();

	return B_OK;
}


status_t
arch_vm_translation_map_init_post_sem(kernel_args* args)
{
	return B_OK;
}


status_t
arch_vm_translation_map_init_post_area(kernel_args* args)
{
	// Keep the lower half of the kernel address space, where the physical
	// memory is mapped, out of the hands of the VM.
	void* address = (void*)KERNEL_BASE;
	area_id area = vm_create_null_area(VMAddressSpace::KernelID(),
		"physical map area", &address, B_EXACT_ADDRESS,
		KERNEL_LOAD_BASE - KERNEL_BASE, 0);
	if (area < B_OK)
		return area;

	return B_OK;
}


/*!	Maps a page while the VM is not up yet. The tables that are missing are
	taken from the physical memory the boot loader has left.
*/
status_t
arch_vm_translation_map_early_map(kernel_args* args, addr_t virtualAddress,
	phys_addr_t physicalAddress, uint8 attributes)
{
	uint64* table = (uint64*)VirtFromPhys(sKernelRoot);

	for (int32 level = 0; level < RADIX_LEVELS - 1; level++) {
		uint64* entry = &table[radix_index(virtualAddress, level)];
		uint64 value = radix_entry_get(entry);

		if ((value & RADIX_PTE_VALID) == 0) {
			phys_addr_t next = (phys_addr_t)vm_allocate_early_physical_page(
				args) * B_PAGE_SIZE;
			if (next == 0)
				return B_NO_MEMORY;

			memset(VirtFromPhys(next), 0, B_PAGE_SIZE);
			value = RADIX_PTE_VALID | next | RADIX_INDEX_BITS;
			radix_entry_set(entry, value);
		}

		table = (uint64*)VirtFromPhys(value & RADIX_PTE_ADDRESS_MASK);
	}

	uint64 flags = RADIX_PTE_VALID | RADIX_PTE_LEAF | RADIX_PTE_PRIVILEGED
		| RADIX_PTE_REFERENCED | RADIX_PTE_CHANGED;
	if ((attributes & B_KERNEL_READ_AREA) != 0)
		flags |= RADIX_PTE_READ;
	if ((attributes & B_KERNEL_WRITE_AREA) != 0)
		flags |= RADIX_PTE_READ | RADIX_PTE_WRITE;
	if ((attributes & B_KERNEL_EXECUTE_AREA) != 0)
		flags |= RADIX_PTE_EXECUTE;

	radix_entry_set(&table[radix_index(virtualAddress, RADIX_LEVELS - 1)],
		physicalAddress | flags);
	radix_invalidate_page(virtualAddress, 0);

	return B_OK;
}


bool
arch_vm_translation_map_is_kernel_page_accessible(addr_t virtualAddress,
	uint32 protection)
{
	// This serves the kernel debugger, so it takes no lock and reads the tree
	// as it stands.
	if (virtualAddress < KERNEL_BASE)
		return false;

	uint64* table = (uint64*)VirtFromPhys(sKernelRoot);
	uint64 value = 0;
	for (int32 level = 0; level < RADIX_LEVELS; level++) {
		value = radix_entry_get(&table[radix_index(virtualAddress, level)]);
		if ((value & RADIX_PTE_VALID) == 0)
			return false;
		if ((value & RADIX_PTE_LEAF) != 0)
			break;

		table = (uint64*)VirtFromPhys(value & RADIX_PTE_ADDRESS_MASK);
	}

	if ((value & RADIX_PTE_LEAF) == 0)
		return false;

	if ((protection & B_KERNEL_WRITE_AREA) != 0
		&& (value & RADIX_PTE_WRITE) == 0) {
		return false;
	}

	return (value & RADIX_PTE_READ) != 0;
}
