/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_USER_DEBUGGER_H
#define _KERNEL_ARCH_PPC64LE_USER_DEBUGGER_H


#include <SupportDefs.h>


// The processor has nothing to offer for breakpoints that would stop a
// thread before it executes an instruction, so they are all trap
// instructions.
#define DEBUG_SOFTWARE_BREAKPOINT		kPPC64LESoftwareBreakpoint
#define DEBUG_SOFTWARE_BREAKPOINT_SIZE	4


struct iframe;

struct arch_team_debug_info {
	uint32 dummy;
};

struct arch_thread_debug_info {
	uint32 dummy;
};


extern const uint8 kPPC64LESoftwareBreakpoint[DEBUG_SOFTWARE_BREAKPOINT_SIZE];


#ifdef __cplusplus
extern "C" {
#endif

void ppc64le_handle_trace_exception(struct iframe* frame);

#ifdef __cplusplus
}
#endif


#endif	// _KERNEL_ARCH_PPC64LE_USER_DEBUGGER_H
