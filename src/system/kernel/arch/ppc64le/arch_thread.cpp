/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/thread.h>

#include <string.h>

#include <arch/int.h>
#include <arch_cpu.h>
#include <boot/stage2.h>
#include <kernel.h>
#include <smp.h>
#include <team.h>
#include <thread.h>
#include <vm/vm_types.h>
#include <vm/VMAddressSpace.h>

#include "PPC64LEVMTranslationMap.h"


// The frame ppc64le_context_switch() pushes. It is followed by the frame of
// its caller, of which only the header matters.
struct context_switch_frame {
	uint64	back_chain;
	uint64	cr;
	uint64	lr;
	uint64	toc;
	uint64	r[18];		// r14 - r31
	double	f[18];		// f14 - f31
};

struct frame_header {
	uint64	back_chain;
	uint64	cr;
	uint64	lr;
	uint64	toc;
};


void
ppc64le_push_iframe(struct iframe_stack* stack, struct iframe* frame)
{
	ASSERT(stack->index < IFRAME_TRACE_DEPTH);
	stack->frames[stack->index++] = frame;
}


void
ppc64le_pop_iframe(struct iframe_stack* stack)
{
	ASSERT(stack->index > 0);
	stack->index--;
}


/*!	Returns the iframe of the exception that brought the current thread from
	userland into the kernel, or \c NULL if it is a kernel thread.
*/
struct iframe*
ppc64le_get_user_iframe(void)
{
	Thread* thread = thread_get_current_thread();

	for (int32 i = thread->arch_info.iframes.index - 1; i >= 0; i--) {
		struct iframe* frame = thread->arch_info.iframes.frames[i];
		if ((frame->srr1 & MSR_PR) != 0)
			return frame;
	}

	return NULL;
}


status_t
arch_thread_init(kernel_args* args)
{
	return B_OK;
}


status_t
arch_team_init_team_struct(Team* team, bool kernel)
{
	return B_OK;
}


status_t
arch_thread_init_thread_struct(Thread* thread)
{
	memset(&thread->arch_info, 0, sizeof(thread->arch_info));
	return B_OK;
}


/*!	Prepares the kernel stack of a new thread to look as if it had been
	switched away from in ppc64le_context_switch(): the registers that one
	restores hold the function and its argument, and it returns to
	ppc64le_kernel_thread_root(), which calls the former.
*/
void
arch_thread_init_kthread_stack(Thread* thread, void* _stack, void* _stackTop,
	void (*function)(void*), const void* data)
{
	addr_t stackTop = ROUNDDOWN((addr_t)_stackTop, 16);

	// the frame the context switch believes to have been called from
	frame_header* caller = (frame_header*)(stackTop - sizeof(frame_header));
	memset(caller, 0, sizeof(frame_header));
	caller->lr = (addr_t)&ppc64le_kernel_thread_root;

	context_switch_frame* frame = (context_switch_frame*)((addr_t)caller
		- sizeof(context_switch_frame));
	memset(frame, 0, sizeof(context_switch_frame));
	frame->back_chain = (addr_t)caller;
	frame->r[0] = (addr_t)function;
	frame->r[1] = (addr_t)data;

	thread->arch_info.sp = frame;
}


status_t
arch_thread_init_tls(Thread* thread)
{
	return B_OK;
}


void
arch_thread_context_switch(Thread* from, Thread* to)
{
	// Exceptions from userland start out at the top of the kernel stack of
	// the thread that is running.
	ppc64le_cpu_exception_context* context
		= ppc64le_get_cpu_exception_context(smp_get_current_cpu());
	context->kernel_stack = to->kernel_stack_top;

	// The PID register selects whose userland address space is visible.
	VMAddressSpace* fromSpace = from->team->address_space;
	VMAddressSpace* toSpace = to->team->address_space;
	if (toSpace != NULL && toSpace != fromSpace
		&& toSpace != VMAddressSpace::Kernel()) {
		uint64 pid = ((PPC64LEVMTranslationMap*)toSpace->TranslationMap())
			->PID();
		asm volatile("mtspr 48, %0; isync" : : "r" (pid));
	}

	// Only threads with a userland have something in the vector registers.
	Team* kernelTeam = team_get_kernel_team();
	if (from->team != kernelTeam)
		ppc64le_save_vector_context(&from->arch_info.vector);
	if (to->team != kernelTeam)
		ppc64le_restore_vector_context(&to->arch_info.vector);

	ppc64le_context_switch(&from->arch_info.sp, to->arch_info.sp);
}


void
arch_thread_dump_info(void* info)
{
	struct arch_thread* at = (struct arch_thread*)info;

	dprintf("\tsp: %p\n", at->sp);
}


status_t
arch_thread_enter_userspace(Thread* thread, addr_t entry, void* arg1,
	void* arg2)
{
	panic("arch_thread_enter_userspace(): not yet implemented");
	return B_ERROR;
}


bool
arch_on_signal_stack(Thread* thread)
{
	return false;
}


status_t
arch_setup_signal_frame(Thread* thread, struct sigaction* sa,
	struct signal_frame_data* signalFrameData)
{
	return B_ERROR;
}


int64
arch_restore_signal_frame(struct signal_frame_data* signalFrameData)
{
	return 0;
}


void
arch_store_fork_frame(struct arch_fork_arg* arg)
{
}


void
arch_restore_fork_frame(struct arch_fork_arg* arg)
{
}
