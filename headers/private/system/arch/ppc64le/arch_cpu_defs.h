/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _SYSTEM_ARCH_PPC64LE_DEFS_H
#define _SYSTEM_ARCH_PPC64LE_DEFS_H


// "or 27,27,27" is the yield hint: give the other SMT threads of the core
// a chance while we are spinning.
#define SPINLOCK_PAUSE()	__asm__ __volatile__("or 27,27,27")


#endif	/* _SYSTEM_ARCH_PPC64LE_DEFS_H */
