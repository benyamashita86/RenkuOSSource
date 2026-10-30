/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <KernelExport.h>

#include <arch/smp.h>

#include <arch/int.h>
#include <boot/stage2.h>
#include <smp.h>


// The boot loader has the firmware start all CPUs, and they enter the kernel
// together. What is left to do here is have them interrupt each other.

static uint32 sCPUIDs[SMP_MAX_CPUS];


uint32
ppc64le_cpu_id(int32 cpu)
{
	return sCPUIDs[cpu];
}


status_t
arch_smp_init(kernel_args* args)
{
	for (uint32 i = 0; i < args->num_cpus; i++)
		sCPUIDs[i] = args->arch_args.cpu_ids[i];

	return B_OK;
}


status_t
arch_smp_per_cpu_init(kernel_args* args, int32 cpu)
{
	// the boot CPU has done this already
	if (cpu != 0)
		ppc64le_accept_interrupts();

	return B_OK;
}


void
arch_smp_send_multicast_ici(CPUSet& cpuSet)
{
	int32 cpuCount = smp_get_num_cpus();
	for (int32 i = 0; i < cpuCount; i++) {
		if (cpuSet.GetBit(i))
			ppc64le_send_inter_processor_interrupt(i);
	}
}


void
arch_smp_send_broadcast_ici()
{
	int32 currentCPU = smp_get_current_cpu();
	int32 cpuCount = smp_get_num_cpus();
	for (int32 i = 0; i < cpuCount; i++) {
		if (i != currentCPU)
			ppc64le_send_inter_processor_interrupt(i);
	}
}


void
arch_smp_send_ici(int32 targetCPU)
{
	ppc64le_send_inter_processor_interrupt(targetCPU);
}
