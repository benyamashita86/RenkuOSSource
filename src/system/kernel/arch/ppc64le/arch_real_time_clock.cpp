/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/real_time_clock.h>

#include <real_time_clock.h>
#include <real_time_data.h>
#include <smp.h>


status_t
arch_rtc_init(kernel_args* args, struct real_time_data* data)
{
	return B_OK;
}


uint64
arch_rtc_get_hw_time(void)
{
	// TODO: use the RTAS "get-time-of-day" call
	return 0;
}


void
arch_rtc_set_hw_time(uint64 seconds)
{
	// TODO: use the RTAS "set-time-of-day" call
}


void
arch_rtc_set_system_time_offset(struct real_time_data* data, bigtime_t offset)
{
	atomic_set64(&data->arch_data.system_time_offset, offset);
}


bigtime_t
arch_rtc_get_system_time_offset(struct real_time_data* data)
{
	return atomic_get64(&data->arch_data.system_time_offset);
}
