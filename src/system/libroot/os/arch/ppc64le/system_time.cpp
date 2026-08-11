/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <OS.h>

#include <arch_cpu.h>
#include <libroot_private.h>
#include <real_time_data.h>


static uint64 sConversionFactor;


extern "C" void
__ppc64le_setup_system_time(uint64 conversionFactor)
{
	sConversionFactor = conversionFactor;
}


bigtime_t
system_time()
{
	uint64 timeBase;
	asm volatile("mftb %0" : "=r" (timeBase));

	// the factor is a 32.32 fixed point number
	return (bigtime_t)(((__uint128_t)timeBase * sConversionFactor) >> 32);
}
