/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_RTAS_H
#define _KERNEL_ARCH_PPC64LE_RTAS_H


#include <SupportDefs.h>


// RTAS, the run time abstraction services of the firmware. A service is
// identified by a token, which is a property of the /rtas node of the device
// tree under the name of the service.

#define RTAS_MAX_ARGUMENTS	16
	// arguments and return values together


struct kernel_args;


#ifdef __cplusplus
extern "C" {
#endif

status_t ppc64le_rtas_init(struct kernel_args* args);
int32 ppc64le_rtas_token(const char* service);
status_t ppc64le_rtas_call(int32 token, uint32 argumentCount,
	const uint32* arguments, uint32 returnCount, uint32* returnValues);

#ifdef __cplusplus
}
#endif


#endif	/* _KERNEL_ARCH_PPC64LE_RTAS_H */
