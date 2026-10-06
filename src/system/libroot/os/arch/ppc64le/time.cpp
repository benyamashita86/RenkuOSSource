/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <OS.h>

#include <libroot_private.h>
#include <real_time_data.h>


extern "C" void __ppc64le_setup_system_time(uint64 conversionFactor);


void
__arch_init_time(struct real_time_data* data, bool setDefaults)
{
	if (setDefaults) {
		// one tick per microsecond, until somebody knows better
		data->arch_data.system_time_conversion_factor = (uint64)1 << 32;
	}

	__ppc64le_setup_system_time(
		data->arch_data.system_time_conversion_factor);
}


bigtime_t
__arch_get_system_time_offset(struct real_time_data* data)
{
	// the memory is read-only, so this cannot use atomic_get64()
	return data->arch_data.system_time_offset;
}
