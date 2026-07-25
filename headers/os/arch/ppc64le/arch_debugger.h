/*
 * Copyright 2026 Haiku, Inc. All Rights Reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _ARCH_PPC64LE_DEBUGGER_H
#define _ARCH_PPC64LE_DEBUGGER_H


struct ppc64le_debug_cpu_state {
	uint64	r[32];
	uint64	pc;			// srr0
	uint64	msr;		// srr1
	uint64	lr;
	uint64	ctr;
	uint64	xer;
	uint64	cr;
	double	f[32];
	uint64	fpscr;
	uint64	vsr_low[32];	// low doublewords of vs0-vs31
	uint64	v[32][2];
	uint32	vscr;
	uint32	vrsave;
} __attribute__((aligned(16)));


#endif	// _ARCH_PPC64LE_DEBUGGER_H
