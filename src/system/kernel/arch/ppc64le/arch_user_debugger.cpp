/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/user_debugger.h>
#include <string.h>

#include <arch/thread.h>
#include <debugger.h>
#include <driver_settings.h>
#include <interrupts.h>
#include <thread.h>
#include <user_debugger.h>


// There are no hardware breakpoints or watchpoints. Breakpoints are planted in
// the code as trap instructions, see below. Watchpoints would need the data
// address watch register, which the hypervisor withholds from its guests on
// the POWER9 because of a fault in the processor, and bare metal is not
// supported yet.


// the instruction "trap"
const uint8 kPPC64LESoftwareBreakpoint[DEBUG_SOFTWARE_BREAKPOINT_SIZE]
	= { 0x08, 0x00, 0xe0, 0x7f };


/*!	Returns the iframe of the exception that has brought the thread from
	userland into the kernel, or \c NULL if there is none.
*/
static struct iframe*
get_user_iframe(Thread* thread)
{
	for (int32 i = thread->arch_info.iframes.index - 1; i >= 0; i--) {
		struct iframe* frame = thread->arch_info.iframes.frames[i];
		if ((frame->srr1 & MSR_PR) != 0)
			return frame;
	}

	return NULL;
}


static void
get_cpu_state(struct iframe* frame, const struct arch_vector_context* vector,
	debug_cpu_state* cpuState)
{
	memcpy(cpuState->r, frame->r, sizeof(cpuState->r));
	cpuState->pc = frame->srr0;
	cpuState->msr = frame->srr1;
	cpuState->lr = frame->lr;
	cpuState->ctr = frame->ctr;
	cpuState->xer = frame->xer;
	cpuState->cr = frame->cr;
	memcpy(cpuState->f, frame->f, sizeof(cpuState->f));
	cpuState->fpscr = frame->fpscr;
	memcpy(cpuState->vsr_low, frame->vsr_low, sizeof(cpuState->vsr_low));
	memcpy(cpuState->v, vector->v, sizeof(cpuState->v));
	cpuState->vscr = (uint32)vector->vscr[0];
	cpuState->vrsave = (uint32)vector->vrsave;
}


void
arch_clear_team_debug_info(struct arch_team_debug_info* info)
{
}


void
arch_destroy_team_debug_info(struct arch_team_debug_info* info)
{
	arch_clear_team_debug_info(info);
}


void
arch_clear_thread_debug_info(struct arch_thread_debug_info* info)
{
}


void
arch_destroy_thread_debug_info(struct arch_thread_debug_info* info)
{
	arch_clear_thread_debug_info(info);
}


/*!	Whether the thread is meant to be interrupted after the next instruction:
	either the debugger wants it to, or it gets past a breakpoint that way.
*/
static bool
is_single_stepping(Thread* thread)
{
	return (thread->debug_info.flags & B_THREAD_DEBUG_SINGLE_STEP) != 0
		|| thread->debug_info.stepped_over_breakpoint != NULL;
}


void
arch_update_thread_single_step()
{
	Thread* thread = thread_get_current_thread();
	struct iframe* frame = get_user_iframe(thread);
	if (frame == NULL)
		return;

	if (is_single_stepping(thread))
		frame->srr1 |= MSR_SE;
	else
		frame->srr1 &= ~MSR_SE;
}


void
arch_set_debug_cpu_state(const debug_cpu_state* cpuState)
{
	struct iframe* frame = get_user_iframe(thread_get_current_thread());
	if (frame == NULL)
		return;

	// everything but the machine state, which is not for userland to choose
	memcpy(frame->r, cpuState->r, sizeof(frame->r));
	frame->srr0 = cpuState->pc;
	frame->lr = cpuState->lr;
	frame->ctr = cpuState->ctr;
	frame->xer = cpuState->xer;
	frame->cr = cpuState->cr;
	memcpy(frame->f, cpuState->f, sizeof(frame->f));
	frame->fpscr = cpuState->fpscr;
	memcpy(frame->vsr_low, cpuState->vsr_low, sizeof(frame->vsr_low));

	// The vector registers are not part of the frame: the thread still has
	// them in the registers themselves.
	struct arch_vector_context vector;
	memcpy(vector.v, cpuState->v, sizeof(vector.v));
	vector.vscr[0] = cpuState->vscr;
	vector.vscr[1] = 0;
	vector.vrsave = cpuState->vrsave;

	cpu_status state = disable_interrupts();
	ppc64le_restore_vector_context(&vector);
	restore_interrupts(state);
}


void
arch_get_debug_cpu_state(debug_cpu_state* cpuState)
{
	struct iframe* frame = get_user_iframe(thread_get_current_thread());
	if (frame == NULL)
		return;

	struct arch_vector_context vector;
	ppc64le_save_vector_context(&vector);

	get_cpu_state(frame, &vector, cpuState);
}


/*!	Gets the state of a thread that is not running: its vector registers
	have been saved when it was switched away from.
*/
status_t
arch_get_thread_debug_cpu_state(Thread* thread, debug_cpu_state* cpuState)
{
	struct iframe* frame = get_user_iframe(thread);
	if (frame == NULL)
		return B_BAD_VALUE;

	get_cpu_state(frame, &thread->arch_info.vector, cpuState);
	return B_OK;
}


status_t
arch_set_breakpoint(void* address)
{
	return B_UNSUPPORTED;
}


status_t
arch_clear_breakpoint(void* address)
{
	return B_UNSUPPORTED;
}


status_t
arch_set_watchpoint(void* address, uint32 type, int32 length)
{
	return B_UNSUPPORTED;
}


status_t
arch_clear_watchpoint(void* address)
{
	return B_UNSUPPORTED;
}


bool
arch_has_breakpoints(struct arch_team_debug_info* info)
{
	return false;
}


/*!	A thread in userland has executed the one instruction it was meant to.
	Interrupts are disabled.
*/
void
ppc64le_handle_trace_exception(struct iframe* frame)
{
	if (!is_single_stepping(thread_get_current_thread())) {
		// nobody is interested anymore
		frame->srr1 &= ~MSR_SE;
		return;
	}

	enable_interrupts();
	user_debug_single_stepped();
	disable_interrupts();
}
