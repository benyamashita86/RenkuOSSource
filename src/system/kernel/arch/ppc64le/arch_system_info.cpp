/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/system_info.h>

#include <boot/kernel_args.h>
#include <kernel.h>
#include <smp.h>


static uint64 sCPUClockFrequency;


status_t
arch_get_frequency(uint64* frequency, int32 cpu)
{
	*frequency = sCPUClockFrequency;
	return B_OK;
}


void
arch_fill_topology_node(cpu_topology_node_info* node, int32 cpu)
{
	switch (node->type) {
		case B_TOPOLOGY_ROOT:
			node->data.root.platform = B_CPU_PPC_64;
			break;

		case B_TOPOLOGY_PACKAGE:
			node->data.package.vendor = B_CPU_VENDOR_IBM;
			node->data.package.cache_line_size = CACHE_LINE_SIZE;
			break;

		case B_TOPOLOGY_CORE:
			node->data.core.model = 0;
			node->data.core.default_frequency = sCPUClockFrequency;
			break;

		default:
			break;
	}
}


status_t
arch_system_info_init(kernel_args* args)
{
	sCPUClockFrequency = args->arch_args.cpu_frequency;
	return B_OK;
}


status_t
arch_get_system_info(system_info* info, size_t size)
{
	return B_OK;
}
