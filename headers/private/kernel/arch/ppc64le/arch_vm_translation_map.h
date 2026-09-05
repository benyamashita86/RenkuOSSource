/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_VM_TRANSLATION_MAP_H
#define _KERNEL_ARCH_PPC64LE_VM_TRANSLATION_MAP_H


#include <arch/vm_translation_map.h>


// where the boot loader has mapped the physical memory
extern addr_t gPhysicalMapBase;


static inline void*
VirtFromPhys(phys_addr_t physicalAddress)
{
	return (void*)(physicalAddress + gPhysicalMapBase);
}


static inline phys_addr_t
PhysFromVirt(void* virtualAddress)
{
	return (phys_addr_t)virtualAddress - gPhysicalMapBase;
}


#endif /* _KERNEL_ARCH_PPC64LE_VM_TRANSLATION_MAP_H */
