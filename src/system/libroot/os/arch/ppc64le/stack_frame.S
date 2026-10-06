/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <asm_defs.h>


	.abiversion 2

	.text

/* void* get_stack_frame(void) */
FUNCTION(get_stack_frame):
	mr	%r3, %r1
	blr
FUNCTION_END(get_stack_frame)
