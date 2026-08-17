/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/debug.h>

#include <arch_cpu.h>
#include <debug.h>
#include <elf.h>
#include <kernel.h>
#include <thread.h>


// TODO: Stack traces. A stack frame starts with the back chain, and the
// caller has saved its link register 16 bytes into its own frame.


void
arch_debug_stack_trace(void)
{
}


bool
arch_debug_contains_call(Thread* thread, const char* symbol,
	addr_t start, addr_t end)
{
	return false;
}


void
arch_debug_save_registers(struct arch_debug_registers* registers)
{
}


int32
arch_debug_get_stack_trace(addr_t* returnAddresses, int32 maxCount,
	int32 skipIframes, int32 skipFrames, uint32 flags)
{
	return 0;
}


void*
arch_debug_get_interrupt_pc(bool* _isSyscall)
{
	return NULL;
}


bool
arch_is_debug_variable_defined(const char* variableName)
{
	return false;
}


status_t
arch_set_debug_variable(const char* variableName, uint64 value)
{
	return B_ENTRY_NOT_FOUND;
}


status_t
arch_get_debug_variable(const char* variableName, uint64* value)
{
	return B_ENTRY_NOT_FOUND;
}


ssize_t
arch_debug_gdb_get_registers(char* buffer, size_t bufferSize)
{
	return B_NOT_SUPPORTED;
}


void
arch_debug_unset_current_thread(void)
{
	arch_thread_set_current_thread(NULL);
}


void
arch_debug_snooze(bigtime_t duration)
{
	// spin, since interrupts are disabled in the kernel debugger
	bigtime_t end = system_time() + duration;
	while (system_time() < end)
		arch_cpu_pause();
}


status_t
arch_debug_init(kernel_args* args)
{
	return B_OK;
}
