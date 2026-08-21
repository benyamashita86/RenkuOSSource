/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <KernelExport.h>

#include <arch/vm_translation_map.h>
#include <boot/kernel_args.h>
#include <kernel.h>
#include <vm/vm.h>
#include <vm/VMTranslationMap.h>


// TODO: The radix tree translation map.


status_t
arch_vm_translation_map_create_map(bool kernel, VMTranslationMap** _map)
{
	return B_NOT_SUPPORTED;
}


status_t
arch_vm_translation_map_init(kernel_args* args,
	VMPhysicalPageMapper** _physicalPageMapper)
{
	return B_NOT_SUPPORTED;
}


status_t
arch_vm_translation_map_init_post_sem(kernel_args* args)
{
	return B_OK;
}


status_t
arch_vm_translation_map_init_post_area(kernel_args* args)
{
	return B_OK;
}


status_t
arch_vm_translation_map_early_map(kernel_args* args, addr_t va,
	phys_addr_t pa, uint8 attributes)
{
	return B_NOT_SUPPORTED;
}


bool
arch_vm_translation_map_is_kernel_page_accessible(addr_t virtualAddress,
	uint32 protection)
{
	return true;
}
