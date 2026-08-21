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
#include <vm/vm_types.h>
#include <vm/VMAddressSpace.h>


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
	// TODO: switch to the radix tree of the new address space (PIDR)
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
