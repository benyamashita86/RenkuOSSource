/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/thread.h>

#include <arch_cpu.h>
#include <boot/stage2.h>
#include <kernel.h>
#include <thread.h>
#include <vm/vm_types.h>

#include <string.h>


// TODO: Everything in here is still to be written: the context switch, the
// kernel thread stack frames, entering userland, and signal frames.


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


void
arch_thread_init_kthread_stack(Thread* thread, void* _stack, void* _stackTop,
	void (*function)(void*), const void* data)
{
	panic("arch_thread_init_kthread_stack(): not yet implemented");
}


status_t
arch_thread_init_tls(Thread* thread)
{
	return B_OK;
}


void
arch_thread_context_switch(Thread* from, Thread* to)
{
	panic("arch_thread_context_switch(): not yet implemented");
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
