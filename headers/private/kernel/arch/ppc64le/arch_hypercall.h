/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_HYPERCALL_H
#define _KERNEL_ARCH_PPC64LE_HYPERCALL_H


#include <SupportDefs.h>

#include <arch_mmu.h>


// how many values a call returns at most, besides its status
#define HYPERCALL_RESULT_COUNT	3


#ifdef __cplusplus
extern "C" {
#endif

uint64 ppc64le_hypercall(uint64 opcode, uint64 arg1, uint64 arg2, uint64 arg3,
	uint64 arg4);
uint64 ppc64le_hypercall_result(uint64 opcode, uint64 arg1, uint64 arg2,
	uint64 arg3, uint64* _result);
uint64 ppc64le_hypercall_results(uint64 opcode, uint64 arg1, uint64 arg2,
	uint64 arg3, uint64* _results);

#ifdef __cplusplus
}
#endif


#endif	/* _KERNEL_ARCH_PPC64LE_HYPERCALL_H */
