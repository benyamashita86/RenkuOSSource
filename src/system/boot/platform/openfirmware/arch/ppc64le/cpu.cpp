/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <platform_arch.h>

#include <ByteOrder.h>

#include <boot/kernel_args.h>
#include <boot/platform.h>
#include <boot/stage2.h>
#include <boot/stdio.h>
#include <kernel.h>
#include <platform/openfirmware/devices.h>
#include <platform/openfirmware/openfirmware.h>


#define TRACE_CPU
#ifdef TRACE_CPU
#	define TRACE(x) dprintf x
#else
#	define TRACE(x) ;
#endif


// the device tree nodes of the CPUs the kernel is told about
intptr_t gCPUNodes[SMP_MAX_CPUS];


static bool
get_frequency(intptr_t node, const char* name, uint64& _frequency)
{
	// The properties are a big endian 32 bit cell each.
	uint32 value;
	if (of_getprop(node, name, &value, sizeof(value)) != sizeof(value))
		return false;

	_frequency = B_BENDIAN_TO_HOST_INT32(value);
	return true;
}


status_t
boot_arch_cpu_init(void)
{
	intptr_t cpus = of_finddevice("/cpus");
	if (cpus == OF_FAILED) {
		printf("boot_arch_cpu_init(): Failed to open \"/cpus\"!\n");
		return B_ERROR;
	}

	char cpuPath[256];
	intptr_t cookie = 0;
	int cpuCount = 0;
	while (of_get_next_device(&cookie, cpus, "cpu", cpuPath,
			sizeof(cpuPath)) == B_OK) {
		TRACE(("found CPU: %s\n", cpuPath));

		// For the first CPU get the frequencies of CPU, bus, and time base.
		// We assume they are the same for all CPUs.
		if (cpuCount == 0) {
			intptr_t cpu = of_finddevice(cpuPath);
			if (cpu == OF_FAILED) {
				printf("boot_arch_cpu_init: Failed get CPU device node!\n");
				return B_ERROR;
			}

			uint64 clockFrequency = 0;
			uint64 busFrequency = 0;
			uint64 timeBaseFrequency;
			get_frequency(cpu, "clock-frequency", clockFrequency);
			get_frequency(cpu, "bus-frequency", busFrequency);
			if (!get_frequency(cpu, "timebase-frequency",
					timeBaseFrequency)) {
				printf("boot_arch_cpu_init: Failed to get time base "
					"frequency!\n");
				return B_ERROR;
			}

			gKernelArgs.arch_args.cpu_frequency = clockFrequency;
			gKernelArgs.arch_args.bus_frequency = busFrequency;
			gKernelArgs.arch_args.time_base_frequency = timeBaseFrequency;

			TRACE(("  CPU clock frequency: %" B_PRIu64 "\n", clockFrequency));
			TRACE(("  bus clock frequency: %" B_PRIu64 "\n", busFrequency));
			TRACE(("  time base frequency: %" B_PRIu64 "\n",
				timeBaseFrequency));
		}

		// The others are started later, by their node and under the number
		// the firmware knows them by.
		if (cpuCount < SMP_MAX_CPUS) {
			intptr_t cpu = of_finddevice(cpuPath);
			uint32 id;
			if (cpu == OF_FAILED
				|| of_getprop(cpu, "reg", &id, sizeof(id)) != sizeof(id)) {
				printf("boot_arch_cpu_init: Failed to get the number of %s\n",
					cpuPath);
				continue;
			}

			gCPUNodes[cpuCount] = cpu;
			gKernelArgs.arch_args.cpu_ids[cpuCount]
				= B_BENDIAN_TO_HOST_INT32(id);
			cpuCount++;
		}
	}

	if (cpuCount == 0) {
		printf("boot_arch_cpu_init(): Found no CPUs!\n");
		return B_ERROR;
	}

	gKernelArgs.num_cpus = cpuCount;

	for (int i = 0; i < cpuCount; i++) {
		addr_t stack = (addr_t)arch_mmu_allocate(NULL,
			KERNEL_STACK_SIZE + KERNEL_STACK_GUARD_PAGES * B_PAGE_SIZE,
			B_READ_AREA | B_WRITE_AREA, false);
		if (stack == 0) {
			printf("boot_arch_cpu_init(): Failed to allocate kernel stack!\n");
			return B_NO_MEMORY;
		}

		// the kernel wants to know where it finds the stack, not where we do
		platform_bootloader_address_to_kernel_address((void*)stack, &stack);
		gKernelArgs.cpu_kstack[i].start = stack;
		gKernelArgs.cpu_kstack[i].size = KERNEL_STACK_SIZE
			+ KERNEL_STACK_GUARD_PAGES * B_PAGE_SIZE;
	}

	return B_OK;
}
