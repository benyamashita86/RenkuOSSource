/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "start.h"

#include <string.h>

#include <OS.h>

#include <arch_mmu.h>
#include <boot/kernel_args.h>
#include <boot/stage2.h>
#include <boot/stdio.h>
#include <platform_arch.h>
#include <platform/openfirmware/openfirmware.h>

#include "device_tree.h"
#include "machine.h"
#include "mmu.h"


extern "C" void start_loader(void* openFirmwareEntry);
extern "C" intptr_t of_client_call(void* args, addr_t entry);
extern "C" uint64 ppc64le_hypercall(uint64 opcode, uint64 arg1, uint64 arg2,
	uint64 arg3, uint64 arg4);
extern "C" void ppc64le_enter_kernel(struct kernel_args* kernelArgs,
	addr_t kernelEntry, addr_t kernelStackTop);
extern "C" void ppc64le_secondary_entry();

extern intptr_t gCPUNodes[SMP_MAX_CPUS];

// What a CPU other than the one we are running on enters the kernel with. It
// is handed this by the firmware, and waits for the go ahead. The assembly
// code knows the layout.
struct secondary_cpu_start {
	uint64	kernel_entry;
	uint64	kernel_stack_top;
	uint64	kernel_args;
	uint64	cpu_index;
	uint64	go;
};

static secondary_cpu_start sSecondaryCPUs[SMP_MAX_CPUS];

// GCC defined globals
extern uint8 __bss_start;
extern uint8 _end;

static addr_t sOpenFirmwareEntry;


static void
clear_bss(void)
{
	memset(&__bss_start, 0, &_end - &__bss_start);
}


static intptr_t
call_open_firmware(void* args)
{
	return of_client_call(args, sOpenFirmwareEntry);
}


void
determine_machine(void)
{
	gMachine = MACHINE_CHRP;
}


static void
convert_preloaded_image(preloaded_elf64_image* image)
{
	fix_address(image->next);
	fix_address(image->name);
	fix_address(image->debug_string_table);
	fix_address(image->syms);
	fix_address(image->rel);
	fix_address(image->rela);
	fix_address(image->pltrel);
	fix_address(image->debug_symbols);
}


/*!	Replaces the pointers in the kernel args, which the generic code has
	filled in with boot loader addresses, by what the kernel will find the
	same memory at.
*/
static void
convert_kernel_args()
{
	fix_address(gKernelArgs.boot_volume);
	fix_address(gKernelArgs.vesa_modes);
	fix_address(gKernelArgs.edid_info);
	fix_address(gKernelArgs.debug_output);
	fix_address(gKernelArgs.boot_splash);
	fix_address(gKernelArgs.arch_args.fdt);

	convert_preloaded_image(static_cast<preloaded_elf64_image*>(
		gKernelArgs.kernel_image.Pointer()));
	fix_address(gKernelArgs.kernel_image);

	// Iterate over the preloaded images. Must save the next address before
	// converting, as the next pointer will be converted.
	preloaded_image* image = gKernelArgs.preloaded_images;
	fix_address(gKernelArgs.preloaded_images);
	while (image != NULL) {
		preloaded_image* next = image->next;
		convert_preloaded_image(static_cast<preloaded_elf64_image*>(image));
		image = next;
	}

	// Fix driver settings files.
	driver_settings_file* file = gKernelArgs.driver_settings;
	fix_address(gKernelArgs.driver_settings);
	while (file != NULL) {
		driver_settings_file* next = file->next;
		fix_address(file->next);
		fix_address(file->buffer);
		file = next;
	}
}


extern "C" status_t
arch_start_kernel(struct kernel_args* kernelArgs, addr_t kernelEntry,
	addr_t kernelStackTop)
{
	// the last things the firmware is asked for
	rtas_init();
	if (fdt_init() != B_OK)
		panic("failed to flatten the device tree");

	convert_kernel_args();
	mmu_init_for_kernel();

	addr_t args = fix_address((addr_t)kernelArgs);
	dprintf("entering the kernel at %#lx, args at %#lx, stack top %#lx\n",
		kernelEntry, args, kernelStackTop);

	// Have the firmware start the other CPUs. They wait in our code until
	// the address translation is set up for the kernel.
	for (uint32 i = 1; i < gKernelArgs.num_cpus; i++) {
		secondary_cpu_start& start = sSecondaryCPUs[i];
		start.kernel_entry = kernelEntry;
		start.kernel_stack_top = gKernelArgs.cpu_kstack[i].start
			+ gKernelArgs.cpu_kstack[i].size;
		start.kernel_args = args;
		start.cpu_index = i;
		start.go = 0;

		if (of_call_client_function("start-cpu", 3, 0, gCPUNodes[i],
				&ppc64le_secondary_entry, &start) == OF_FAILED) {
			panic("failed to start CPU %" B_PRIu32, i);
		}
	}

	// From here on the firmware must not be called anymore: it gives up
	// its devices, and we take the memory management away from it.
	of_call_client_function("quiesce", 0, 0);

	// take exceptions in little endian mode
	ppc64le_hypercall(H_SET_MODE, H_SET_MODE_ENDIAN_LITTLE,
		H_SET_MODE_RESOURCE_LE, 0, 0);

	// switch the partition to radix tree translation, with our process table
	uint64 status = ppc64le_hypercall(H_REGISTER_PROC_TBL,
		H_PROC_TABLE_NEW | H_PROC_TABLE_RADIX | H_PROC_TABLE_GTSE,
		gKernelArgs.arch_args.process_table.start, 0, 0);
	if (status != H_SUCCESS)
		return B_ERROR;

	for (uint32 i = 1; i < gKernelArgs.num_cpus; i++)
		sSecondaryCPUs[i].go = 1;

	ppc64le_enter_kernel((struct kernel_args*)args, kernelEntry,
		kernelStackTop);
	return B_ERROR;
}


extern "C" void
start_loader(void* openFirmwareEntry)
{
	// _start has put us on our own stack already

	clear_bss();
	call_ctors();
		// call C++ constructors before doing anything else

	sOpenFirmwareEntry = (addr_t)openFirmwareEntry;
	start((void*)&call_open_firmware);
}
