/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _KERNEL_ARCH_PPC64LE_THREAD_H
#define _KERNEL_ARCH_PPC64LE_THREAD_H


#include <arch/cpu.h>


#ifdef __cplusplus
extern "C" {
#endif


void ppc64le_push_iframe(struct iframe_stack* stack, struct iframe* frame);
void ppc64le_pop_iframe(struct iframe_stack* stack);
struct iframe* ppc64le_get_user_iframe(void);

void ppc64le_context_switch(void** _oldStackPointer, void* newStackPointer);
void ppc64le_kernel_thread_root(void);
void ppc64le_enter_userspace(struct iframe* frame, addr_t kernelStackTop);
void ppc64le_save_vector_context(struct arch_vector_context* context);
void ppc64le_restore_vector_context(struct arch_vector_context* context);


static inline Thread*
arch_thread_get_current_thread(void)
{
	Thread* t;
	asm volatile("mfsprg2 %0" : "=r" (t));
	return t;
}


static inline void
arch_thread_set_current_thread(Thread* t)
{
	asm volatile("mtsprg2 %0" : : "r" (t));
}


#ifdef __cplusplus
}
#endif


#endif /* _KERNEL_ARCH_PPC64LE_THREAD_H */
