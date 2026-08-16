/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <boot/stage2.h>
#include <kernel.h>

#include <arch/timer.h>
#include <arch_cpu.h>
#include <timer.h>


static uint64 sTimeBaseFrequency;


void
arch_timer_set_hardware_timer(bigtime_t timeout)
{
	// The decrementer counts down at the pace of the time base, and
	// interrupts when it becomes negative. It is 56 bits wide on POWER9,
	// but only 32 are guaranteed.
	uint64 ticks = (__uint128_t)timeout * sTimeBaseFrequency / 1000000;
	if (ticks > 0x7fffffff)
		ticks = 0x7fffffff;

	asm volatile("mtdec %0" : : "r" (ticks));
}


void
arch_timer_clear_hardware_timer()
{
	asm volatile("mtdec %0" : : "r" (0x7fffffffUL));
}


int
arch_init_timer(kernel_args* args)
{
	sTimeBaseFrequency = args->arch_args.time_base_frequency;
	return 0;
}
