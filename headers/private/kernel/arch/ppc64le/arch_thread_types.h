/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef KERNEL_ARCH_PPC64LE_THREAD_TYPES_H
#define KERNEL_ARCH_PPC64LE_THREAD_TYPES_H


#include <arch_cpu.h>


#define	IFRAME_TRACE_DEPTH 4

struct iframe_stack {
	struct iframe* frames[IFRAME_TRACE_DEPTH];
	int32	index;
};

// The AltiVec registers of a thread. The kernel does not use them, so they
// only have to be saved when another thread gets to run. The floating point
// registers are in the iframe.
struct arch_vector_context {
	uint64	v[32][2];
	uint64	vscr[2];
	uint64	vrsave;
} __attribute__((aligned(16)));

// architecture specific thread info
struct arch_thread {
	void	*sp;	// stack pointer
	void	*interrupt_stack;

	// used to track interrupts on this thread
	struct iframe_stack	iframes;

	struct arch_vector_context vector;

	// what the first argument of the system call being executed was, in case
	// it has to be restarted
	uint64	syscall_argument;
};

struct arch_team {
	// gcc treats empty structures as zero-length in C, but as if they contain
	// a char in C++. So we have to put a dummy in to be able to use the struct
	// from both in a consistent way.
	char	dummy;
};

struct arch_fork_arg {
	struct iframe iframe;
	struct arch_vector_context vector;
};


#endif	/* KERNEL_ARCH_PPC64LE_THREAD_TYPES_H */
