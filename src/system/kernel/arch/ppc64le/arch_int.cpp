/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <interrupts.h>

#include <arch/smp.h>
#include <boot/kernel_args.h>
#include <kernel.h>


// The inline versions in arch_int.h shadow these. They are still needed for
// everything that takes their address or was built without the header.
#undef arch_int_enable_interrupts
#undef arch_int_disable_interrupts
#undef arch_int_restore_interrupts
#undef arch_int_are_interrupts_enabled


void
arch_int_enable_interrupts(void)
{
	arch_int_enable_interrupts_inline();
}


int
arch_int_disable_interrupts(void)
{
	return arch_int_disable_interrupts_inline();
}


void
arch_int_restore_interrupts(int oldState)
{
	arch_int_restore_interrupts_inline(oldState);
}


bool
arch_int_are_interrupts_enabled(void)
{
	return arch_int_are_interrupts_enabled_inline();
}


// TODO: The exception vectors, and the interrupt controller (XICS, through
// hypervisor calls).


void
arch_int_enable_io_interrupt(int32 irq)
{
}


void
arch_int_disable_io_interrupt(int32 irq)
{
}


void
arch_int_configure_io_interrupt(int32 irq, uint32 config)
{
}


int32
arch_int_assign_to_cpu(int32 irq, int32 cpu)
{
	// intentionally left blank; no SMP support yet
	return 0;
}


status_t
arch_int_init(kernel_args* args)
{
	return B_OK;
}


status_t
arch_int_init_post_vm(kernel_args* args)
{
	return B_OK;
}


status_t
arch_int_init_io(kernel_args* args)
{
	return B_OK;
}


status_t
arch_int_init_post_device_manager(kernel_args* args)
{
	return B_OK;
}
