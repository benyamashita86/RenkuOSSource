/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _ARCH_SETJMP_H_
#define _ARCH_SETJMP_H_


/*
 * The ELFv2 non-volatile state: r1, r2, lr, cr, r14-r31, f14-f31, v20-v31
 * (two slots each) and vrsave, padded to keep the vector slots 16 byte
 * aligned.
 */
#define _SETJMP_BUF_SZ (4 + 18 + 18 + (2 * 12) + 2)
typedef unsigned long __jmp_buf[_SETJMP_BUF_SZ] __attribute__((aligned(16)));


#endif  /* _ARCH_SETJMP_H_ */
