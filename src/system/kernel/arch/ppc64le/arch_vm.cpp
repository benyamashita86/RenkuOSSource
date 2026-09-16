/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <KernelExport.h>

#include <arch/vm.h>
#include <boot/kernel_args.h>
#include <kernel.h>
#include <vm/vm.h>
#include <vm/vm_priv.h>
#include <vm/vm_types.h>
#include <vm/VMAddressSpace.h>

#include "PPC64LEVMTranslationMap.h"


status_t
arch_vm_init(kernel_args* args)
{
	return B_OK;
}


status_t
arch_vm_init_post_area(kernel_args* args)
{
	return B_OK;
}


status_t
arch_vm_init_end(kernel_args* args)
{
	// Throw away what the boot loader has mapped but nothing in the kernel
	// lays claim to, like the space between the segments of the images.
	// Everything of that sort lies at the start of the upper half of the
	// kernel address space.
	addr_t end = KERNEL_LOAD_BASE;
	for (uint32 i = 0; i < args->num_virtual_allocated_ranges; i++) {
		const addr_range& range = args->virtual_allocated_range[i];
		if (range.start + range.size > end)
			end = range.start + range.size;
	}

	vm_free_unused_boot_loader_range(KERNEL_LOAD_BASE,
		end - KERNEL_LOAD_BASE);

	return B_OK;
}


status_t
arch_vm_init_post_modules(kernel_args* args)
{
	return B_OK;
}


void
arch_vm_aspace_swap(struct VMAddressSpace* from, struct VMAddressSpace* to)
{
	// The PID register selects the tree that translates the addresses of the
	// lower half. The kernel's own addresses don't depend on it.
	uint64 pid = ((PPC64LEVMTranslationMap*)to->TranslationMap())->PID();
	asm volatile("mtspr 48, %0; isync" : : "r" (pid));
}


bool
arch_vm_supports_protection(team_id team, uint32 protection)
{
	return true;
}


void
arch_vm_unset_memory_type(VMArea* area)
{
}


status_t
arch_vm_set_memory_type(VMArea* area, phys_addr_t physicalBase, uint32 type,
	uint32* effectiveType)
{
	return B_OK;
}
