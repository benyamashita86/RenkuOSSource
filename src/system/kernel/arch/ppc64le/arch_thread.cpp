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
#include <commpage.h>
#include <kernel.h>
#include <ksignal.h>
#include <smp.h>
#include <team.h>
#include <thread.h>
#include <tls.h>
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

// What the entry function of a userland thread finds above its stack pointer:
// the frame header of its caller, and room to store the arguments it has got
// in registers.
static const size_t kUserEntryFrameSize = 112;

// what a function may use below its stack pointer
static const size_t kRedZoneSize = 288;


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
	// The slots are right above the stack. Userland finds them through its
	// thread pointer, r13.
	thread->user_local_storage = thread->user_stack_base
		+ thread->user_stack_size;

	addr_t slots[TLS_FIRST_FREE_SLOT];
	memset(slots, 0, sizeof(slots));
	slots[TLS_BASE_ADDRESS_SLOT] = thread->user_local_storage;
	slots[TLS_THREAD_ID_SLOT] = thread->id;
	slots[TLS_USER_THREAD_SLOT] = (addr_t)thread->user_thread;

	return user_memcpy((void*)thread->user_local_storage, slots,
		sizeof(slots));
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
	// When the entry function returns, the thread is done: it does so to
	// code in the commpage that tells us.
	addr_t commpage = (addr_t)thread->team->commpage_address;
	addr_t threadExit;
	if (user_memcpy(&threadExit,
			&((addr_t*)commpage)[COMMPAGE_ENTRY_PPC64LE_THREAD_EXIT],
			sizeof(threadExit)) != B_OK) {
		return B_BAD_ADDRESS;
	}
	threadExit += commpage;

	addr_t stackTop = ROUNDDOWN(thread->user_stack_base
		+ thread->user_stack_size, 16) - kUserEntryFrameSize;

	disable_interrupts();

	// The thread gets to userland by returning from an exception it has
	// never taken.
	struct iframe frame;
	memset(&frame, 0, sizeof(frame));
	frame.srr0 = entry;
	frame.srr1 = MSR_USER_DEFAULT;
	frame.lr = threadExit;
	frame.r[1] = stackTop;
	frame.r[3] = (addr_t)arg1;
	frame.r[4] = (addr_t)arg2;
	frame.r[12] = entry;
		// a function that is not called from its own module expects its
		// address here
	frame.r[13] = thread->user_local_storage;

	// When this is the end of an exec, the frame of that system call is
	// still on record. It is gone together with everything else on the
	// kernel stack.
	thread->arch_info.iframes.index = 0;

	// start out with clean vector registers
	ppc64le_restore_vector_context(&thread->arch_info.vector);

	thread_at_kernel_exit_no_signals();

	ppc64le_enter_userspace(&frame, thread->kernel_stack_top);

	// never gets here
	return B_ERROR;
}


bool
arch_on_signal_stack(Thread* thread)
{
	struct iframe* frame = ppc64le_get_user_iframe();

	return frame->r[1] >= thread->signal_stack_base
		&& frame->r[1] < thread->signal_stack_base
			+ thread->signal_stack_size;
}


/*!	Has the thread continue in the signal handler when it returns to
	userland: what it was doing is stored on its stack, from where
	arch_restore_signal_frame() gets it back when the handler is done.
*/
status_t
arch_setup_signal_frame(Thread* thread, struct sigaction* action,
	struct signal_frame_data* signalFrameData)
{
	struct iframe* frame = ppc64le_get_user_iframe();
	if (frame == NULL) {
		panic("arch_setup_signal_frame(): No user iframe!");
		return B_BAD_VALUE;
	}

	// what the thread is doing
	struct vregs* registers = &signalFrameData->context.uc_mcontext;
	memcpy(registers->r, frame->r, sizeof(registers->r));
	registers->pc = frame->srr0;
	registers->msr = frame->srr1;
	registers->lr = frame->lr;
	registers->ctr = frame->ctr;
	registers->xer = frame->xer;
	registers->cr = frame->cr;
	memcpy(registers->f, frame->f, sizeof(registers->f));
	registers->fpscr = frame->fpscr;
	memcpy(registers->vsr_low, frame->vsr_low, sizeof(registers->vsr_low));

	struct arch_vector_context vector;
	ppc64le_save_vector_context(&vector);
	memcpy(registers->v, vector.v, sizeof(registers->v));
	registers->vscr = (uint32)vector.vscr[0];
	registers->vrsave = (uint32)vector.vrsave;

	signalFrameData->syscall_restart_return_value
		= thread->arch_info.syscall_argument;

	signal_get_user_stack(frame->r[1], &signalFrameData->context.uc_stack);

	// Where all of that goes: the alternate signal stack, if we should and
	// can use it, and otherwise the one the thread is on, below what it may
	// be using without having moved its stack pointer.
	addr_t stackTop = frame->r[1] - kRedZoneSize;
	if (thread->signal_stack_enabled
		&& (action->sa_flags & SA_ONSTACK) != 0
		&& (frame->r[1] < thread->signal_stack_base
			|| frame->r[1] >= thread->signal_stack_base
				+ thread->signal_stack_size)) {
		stackTop = thread->signal_stack_base + thread->signal_stack_size;
	}

	addr_t userData = ROUNDDOWN(stackTop - sizeof(*signalFrameData), 16);
	if (user_memcpy((void*)userData, signalFrameData,
			sizeof(*signalFrameData)) != B_OK) {
		return B_BAD_ADDRESS;
	}

	// the frame the handler believes to have been called from, which leads
	// stack traces back to where the thread was
	uint64 entryFrame[kUserEntryFrameSize / sizeof(uint64)];
	memset(entryFrame, 0, sizeof(entryFrame));
	entryFrame[0] = frame->r[1];
	addr_t stackPointer = userData - sizeof(entryFrame);
	if (user_memcpy((void*)stackPointer, entryFrame, sizeof(entryFrame))
			!= B_OK) {
		return B_BAD_ADDRESS;
	}

	// The handler is called by code in the commpage, which tells us when it
	// has returned.
	addr_t commpage = (addr_t)thread->team->commpage_address;
	addr_t signalHandler;
	if (user_memcpy(&signalHandler,
			&((addr_t*)commpage)[COMMPAGE_ENTRY_PPC64LE_SIGNAL_HANDLER],
			sizeof(signalHandler)) != B_OK) {
		return B_BAD_ADDRESS;
	}

	struct signal_frame_data* data = (struct signal_frame_data*)userData;

	frame->srr0 = signalHandler + commpage;
	frame->r[1] = stackPointer;
	frame->r[12] = (addr_t)signalFrameData->handler;
	frame->r[14] = userData;
	frame->r[3] = signalFrameData->info.si_signo;
	if (signalFrameData->siginfo_handler) {
		frame->r[4] = (addr_t)&data->info;
		frame->r[5] = (addr_t)&data->context;
		frame->r[6] = (addr_t)signalFrameData->user_data;
	} else {
		frame->r[4] = (addr_t)signalFrameData->user_data;
		frame->r[5] = (addr_t)&data->context.uc_mcontext;
	}

	return B_OK;
}


int64
arch_restore_signal_frame(struct signal_frame_data* signalFrameData)
{
	Thread* thread = thread_get_current_thread();
	struct iframe* frame = ppc64le_get_user_iframe();

	thread->arch_info.syscall_argument
		= signalFrameData->syscall_restart_return_value;

	// The handler may have changed any of this, except for the machine
	// state: that is not for userland to choose.
	struct vregs* registers = &signalFrameData->context.uc_mcontext;
	memcpy(frame->r, registers->r, sizeof(frame->r));
	frame->srr0 = registers->pc;
	frame->lr = registers->lr;
	frame->ctr = registers->ctr;
	frame->xer = registers->xer;
	frame->cr = registers->cr;
	memcpy(frame->f, registers->f, sizeof(frame->f));
	frame->fpscr = registers->fpscr;
	memcpy(frame->vsr_low, registers->vsr_low, sizeof(frame->vsr_low));

	struct arch_vector_context vector;
	memcpy(vector.v, registers->v, sizeof(vector.v));
	vector.vscr[0] = registers->vscr;
	vector.vscr[1] = 0;
	vector.vrsave = registers->vrsave;
	ppc64le_restore_vector_context(&vector);

	// this becomes the result of the system call, which goes to r3
	return frame->r[3];
}


void
arch_store_fork_frame(struct arch_fork_arg* arg)
{
	// The child continues where the parent has made the system call, and
	// gets 0 as its result.
	memcpy(&arg->iframe, ppc64le_get_user_iframe(), sizeof(struct iframe));
	arg->iframe.r[3] = 0;

	ppc64le_save_vector_context(&arg->vector);
}


void
arch_restore_fork_frame(struct arch_fork_arg* arg)
{
	Thread* thread = thread_get_current_thread();

	disable_interrupts();

	thread->arch_info.iframes.index = 0;
	ppc64le_restore_vector_context(&arg->vector);

	thread_at_kernel_exit_no_signals();

	ppc64le_enter_userspace(&arg->iframe, thread->kernel_stack_top);
}
