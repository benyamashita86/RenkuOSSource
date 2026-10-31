/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <KernelExport.h>

#include <arch/cpu.h>
#include <arch/int.h>
#include <arch_hypercall.h>
#include <arch_mmu.h>
#include <arch_rtas.h>
#include <boot/kernel_args.h>
#include <commpage.h>
#include <cpu.h>
#include <elf.h>


extern "C" void __ppc64le_setup_system_time(uint64 conversionFactor);


status_t
arch_cpu_preboot_init_percpu(kernel_args* args, int cpu)
{
	// The kernel does not use the vector registers, but saves and restores
	// those of userland.
	set_msr(get_msr() | MSR_FP | MSR_VEC | MSR_VSX);

	// The boot CPU gets its exception context together with the vectors,
	// see arch_int_init(). The others need it before they do anything else,
	// and their timer kept quiet until it is programmed.
	if (cpu != 0) {
		ppc64le_init_cpu_exception_context(cpu);
		asm volatile("mtdec %0" : : "r" (0x7fffffffUL));
	}

	// The boot loader has figured out the time base frequency. Compute the
	// factor that turns time base ticks into microseconds, as a 32.32 fixed
	// point number.
	if (cpu == 0) {
		__ppc64le_setup_system_time(((uint64)1000000 << 32)
			/ args->arch_args.time_base_frequency);
	}

	return B_OK;
}


status_t
arch_cpu_init_percpu(kernel_args* args, int cpu)
{
	return B_OK;
}


status_t
arch_cpu_init(kernel_args* args)
{
	// The scheduler wants to know how the CPUs relate to each other. Until
	// the device tree is asked about it, each is a core of its own in one
	// package, and none of them share a cache.
	for (uint32 i = 0; i < args->num_cpus; i++) {
		cpu_ent* cpu = &gCPU[i];

		cpu->topology_id[CPU_TOPOLOGY_PACKAGE] = 0;
		cpu->topology_id[CPU_TOPOLOGY_CORE] = i;
		cpu->topology_id[CPU_TOPOLOGY_SMT] = 0;

		for (int32 level = 0; level < CPU_MAX_CACHE_LEVEL; level++)
			cpu->cache_id[level] = -1;
	}

	return B_OK;
}


status_t
arch_cpu_init_post_vm(kernel_args* args)
{
	return B_OK;
}


status_t
arch_cpu_init_post_modules(kernel_args* args)
{
	return B_OK;
}


void
arch_cpu_idle(void)
{
	// Hand the processor back to the hypervisor until there is an interrupt
	// for us. It enables them on our behalf.
	ppc64le_hypercall(H_CEDE, 0, 0, 0, 0);
}


void
arch_cpu_sync_icache(void* address, size_t length)
{
	if (length == 0)
		return;

	addr_t start = (addr_t)address & ~((addr_t)CACHE_LINE_SIZE - 1);
	addr_t end = (addr_t)address + length;

	// Since POWER9 the caches are coherent: one icbi on any address makes
	// the processor discard all instructions it has already fetched. Flush
	// the whole range anyway, it is the documented sequence for everything
	// before that.
	for (addr_t line = start; line < end; line += CACHE_LINE_SIZE)
		asm volatile("dcbst 0, %0" : : "r" (line));
	asm volatile("sync");
	for (addr_t line = start; line < end; line += CACHE_LINE_SIZE)
		asm volatile("icbi 0, %0" : : "r" (line));
	asm volatile("isync");
}


void
arch_cpu_invalidate_tlb_range(intptr_t context, addr_t start, addr_t end)
{
	for (addr_t page = ROUNDDOWN(start, B_PAGE_SIZE); page < end;
			page += B_PAGE_SIZE) {
		radix_invalidate_page(page, context);
	}
}


void
arch_cpu_invalidate_tlb_list(intptr_t context, addr_t pages[], int pageCount)
{
	for (int i = 0; i < pageCount; i++)
		radix_invalidate_page(pages[i], context);
}


void
arch_cpu_global_tlb_invalidate(void)
{
	radix_invalidate_address_space(0);
}


void
arch_cpu_user_tlb_invalidate(intptr_t context)
{
	radix_invalidate_address_space(context);
}


status_t
arch_cpu_shutdown(bool reboot)
{
	uint32 status;

	if (reboot) {
		ppc64le_rtas_call(ppc64le_rtas_token("system-reboot"), 0, NULL, 1,
			&status);
	} else {
		// both arguments are about powering on again by itself: never
		uint32 arguments[2] = { (uint32)-1, (uint32)-1 };
		ppc64le_rtas_call(ppc64le_rtas_token("power-off"), 2, arguments, 1,
			&status);
	}

	// only reached if that did not work
	return B_ERROR;
}
