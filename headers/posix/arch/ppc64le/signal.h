/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _ARCH_PPC64LE_SIGNAL_H_
#define _ARCH_PPC64LE_SIGNAL_H_


/*
 * Architecture-specific structure passed to signal handlers
 */

#if defined(__powerpc64__) && defined(__LITTLE_ENDIAN__)
struct vregs
{
	ulong		r[32];
	ulong		pc;				/* srr0 */
	ulong		msr;			/* srr1 */
	ulong		lr;
	ulong		ctr;
	ulong		xer;
	ulong		cr;
	double		f[32];
	ulong		fpscr;
	ulong		vsr_low[32];	/* low doublewords of vs0-vs31 */
	__uint128_t	v[32];
	u_int		vscr;
	u_int		vrsave;
};
#endif /* defined(__powerpc64__) && defined(__LITTLE_ENDIAN__) */


#endif /* _ARCH_PPC64LE_SIGNAL_H_ */
