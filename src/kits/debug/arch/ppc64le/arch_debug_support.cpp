/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <debug_support.h>

#include "arch_debug_support.h"


// What the stack pointer points to: the frame of the caller, and room for
// the caller to save its condition register and its return address in.
struct stack_frame {
	struct stack_frame*	previous;
	uint64				condition_register;
	void*				return_address;
};


status_t
arch_debug_get_instruction_pointer(debug_context* context, thread_id thread,
	void** ip, void** stackFrameAddress)
{
	// get the CPU state
	debug_cpu_state cpuState;
	status_t error = debug_get_cpu_state(context, thread, NULL, &cpuState);
	if (error != B_OK)
		return error;

	*ip = (void*)cpuState.pc;
	*stackFrameAddress = (void*)cpuState.r[1];

	return B_OK;
}


status_t
arch_debug_get_stack_frame(debug_context* context, void* stackFrameAddress,
	debug_stack_frame_info* stackFrameInfo)
{
	stack_frame stackFrame;
	ssize_t bytesRead = debug_read_memory(context, stackFrameAddress,
		&stackFrame, sizeof(stackFrame));
	if (bytesRead < 0)
		return bytesRead;
	if (bytesRead != sizeof(stackFrame))
		return B_ERROR;

	// A function stores its return address in the frame of its caller.
	stack_frame parentFrame;
	bytesRead = debug_read_memory(context, stackFrame.previous, &parentFrame,
		sizeof(parentFrame));
	if (bytesRead < 0)
		return bytesRead;
	if (bytesRead != sizeof(parentFrame))
		return B_ERROR;

	stackFrameInfo->frame = stackFrameAddress;
	stackFrameInfo->parent_frame = stackFrame.previous;
	stackFrameInfo->return_address = parentFrame.return_address;

	return B_OK;
}
