/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef KERNEL_ARCH_PPC64LE_KERNEL_ARGS_H
#define KERNEL_ARCH_PPC64LE_KERNEL_ARGS_H


#ifndef KERNEL_BOOT_KERNEL_ARGS_H
#	error This file is included from <boot/kernel_args.h> only
#endif

#include <util/FixedWidthPointer.h>

#define _PACKED __attribute__((packed))

#define MAX_VIRTUAL_RANGES_TO_KEEP	32

// kernel args
typedef struct {
	uint64		cpu_frequency;
	uint64		bus_frequency;
	uint64		time_base_frequency;

	// physical address of the root of the kernel's radix tree
	uint64		page_table_root;
	// physical address and size of the process table
	addr_range	process_table;
	// virtual address range of the mapping of the physical memory
	addr_range	physical_map;

	addr_range	framebuffer;
		// where the framebuffer is located, in physical memory
	int			screen_x, screen_y, screen_depth;

	// The virtual ranges we want to keep in the kernel.
	uint32		num_virtual_ranges_to_keep;
	addr_range	virtual_ranges_to_keep[MAX_VIRTUAL_RANGES_TO_KEEP];

	// The Open Firmware device tree, flattened by the boot loader. The
	// firmware itself is gone by the time the kernel runs.
	FixedWidthPointer<void> fdt;

	// RTAS, as instantiated by the boot loader (physical addresses)
	uint64		rtas_base;
	uint64		rtas_entry;
	uint64		rtas_size;

	// what the firmware and the hypervisor call the CPUs
	uint32		cpu_ids[SMP_MAX_CPUS];
} _PACKED arch_kernel_args;


#endif	/* KERNEL_ARCH_PPC64LE_KERNEL_ARGS_H */
