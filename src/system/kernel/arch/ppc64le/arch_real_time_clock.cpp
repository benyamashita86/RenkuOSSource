/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/real_time_clock.h>

#include <arch_rtas.h>
#include <boot/kernel_args.h>
#include <real_time_clock.h>
#include <real_time_data.h>
#include <smp.h>


static int32 sGetTimeToken = -1;
static int32 sSetTimeToken = -1;


status_t
arch_rtc_init(kernel_args* args, struct real_time_data* data)
{
	// what system_time() of userland computes with, the same as ours: see
	// arch_cpu_preboot_init_percpu()
	data->arch_data.system_time_conversion_factor = ((uint64)1000000 << 32)
		/ args->arch_args.time_base_frequency;

	sGetTimeToken = ppc64le_rtas_token("get-time-of-day");
	sSetTimeToken = ppc64le_rtas_token("set-time-of-day");
	return B_OK;
}


uint64
arch_rtc_get_hw_time(void)
{
	// status, year, month, day, hour, minute, second, nanosecond
	uint32 values[8];
	if (ppc64le_rtas_call(sGetTimeToken, 0, NULL, 8, values) != B_OK
		|| (int32)values[0] != 0) {
		return 0;
	}

	struct tm time = {};
	time.tm_year = values[1] - RTC_EPOCH_BASE_YEAR;
	time.tm_mon = values[2] - 1;
	time.tm_mday = values[3];
	time.tm_hour = values[4];
	time.tm_min = values[5];
	time.tm_sec = values[6];

	return rtc_tm_to_secs(&time);
}


void
arch_rtc_set_hw_time(uint64 seconds)
{
	struct tm time;
	rtc_secs_to_tm(seconds, &time);

	// year, month, day, hour, minute, second, nanosecond
	uint32 arguments[7] = {
		(uint32)time.tm_year + RTC_EPOCH_BASE_YEAR, (uint32)time.tm_mon + 1,
		(uint32)time.tm_mday, (uint32)time.tm_hour, (uint32)time.tm_min,
		(uint32)time.tm_sec, 0
	};
	uint32 status;
	ppc64le_rtas_call(sSetTimeToken, 7, arguments, 1, &status);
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
