/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/debug.h>

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include <arch_cpu.h>
#include <cpu.h>
#include <debug.h>
#include <elf.h>
#include <kernel.h>
#include <smp.h>
#include <thread.h>


// What a stack pointer points to: the frame of the caller, and room for the
// function called to save the condition register and its return address in.
struct stack_frame {
	struct stack_frame*	previous;
	uint64				condition_register;
	addr_t				return_address;
};

// where the exception entry code puts the iframe in the frame it sets up
static const size_t kIFrameOffset = 64;

// a back chain that leads in circles has to end somewhere
static const int32 kMaxFrames = 128;


static inline stack_frame*
get_current_stack_frame()
{
	stack_frame* frame;
	asm volatile("mr %0, 1" : "=r" (frame));
	return frame;
}


/*!	Follows the back chain from the given frame, and gets the address its
	function returns to: that one is kept in the frame of the caller.
*/
static status_t
get_next_frame(addr_t framePointer, addr_t* _next, addr_t* _ip)
{
	stack_frame frame;
	if (debug_memcpy(B_CURRENT_TEAM, &frame, (void*)framePointer,
			sizeof(frame)) != B_OK) {
		return B_BAD_ADDRESS;
	}

	*_next = (addr_t)frame.previous;
	*_ip = 0;
	if (frame.previous == NULL)
		return B_OK;

	stack_frame caller;
	if (debug_memcpy(B_CURRENT_TEAM, &caller, frame.previous, sizeof(caller))
			!= B_OK) {
		return B_BAD_ADDRESS;
	}

	*_ip = caller.return_address;
	return B_OK;
}


static struct iframe*
find_iframe(struct iframe_stack* frameStack, addr_t framePointer)
{
	for (int32 i = 0; i < frameStack->index; i++) {
		if (framePointer == (addr_t)frameStack->frames[i] - kIFrameOffset)
			return frameStack->frames[i];
	}

	return NULL;
}


static void
print_stack_frame(Thread* thread, addr_t ip, addr_t framePointer)
{
	const char* symbol;
	const char* image;
	addr_t baseAddress;
	bool exactMatch;
	status_t status = elf_debug_lookup_symbol_address(ip, &baseAddress,
		&symbol, &image, &exactMatch);
	if (status != B_OK && !IS_KERNEL_ADDRESS(ip) && thread != NULL) {
		// try to locate the image in the images loaded into user space
		status = elf_debug_lookup_user_symbol_address(thread->team, ip,
			&baseAddress, &symbol, &image, &exactMatch);
	}

	if (status != B_OK) {
		kprintf("%016lx  %016lx\n", framePointer, ip);
	} else if (symbol != NULL) {
		kprintf("%016lx  %016lx  <%s>:%s + 0x%04lx%s\n", framePointer, ip,
			image, symbol, ip - baseAddress,
			exactMatch ? "" : " (nearest)");
	} else {
		kprintf("%016lx  %016lx  <%s@%p>:unknown + 0x%04lx\n", framePointer,
			ip, image, (void*)baseAddress, ip - baseAddress);
	}
}


static void
print_iframe(struct iframe* frame)
{
	kprintf("iframe at %p, vector %#lx\n", frame, frame->vector);
	kprintf("  srr0 %016lx  srr1 %016lx   dar %016lx\n", frame->srr0,
		frame->srr1, frame->dar);
	kprintf("    lr %016lx   ctr %016lx dsisr %08lx  cr %08lx\n", frame->lr,
		frame->ctr, frame->dsisr, frame->cr);
	for (int32 i = 0; i < 32; i += 4) {
		kprintf("  r%-2" B_PRId32 " %016lx %016lx %016lx %016lx\n", i,
			frame->r[i], frame->r[i + 1], frame->r[i + 2], frame->r[i + 3]);
	}
}


static int
stack_trace(int argc, char** argv)
{
	Thread* thread = thread_get_current_thread();
	addr_t framePointer;

	if (argc < 2) {
		framePointer
			= debug_get_debug_registers(smp_get_current_cpu())->r1;
	} else {
		thread_id id = strtoul(argv[1], NULL, 0);
		thread = Thread::GetDebug(id);
		if (thread == NULL) {
			kprintf("could not find thread %" B_PRId32 "\n", id);
			return 0;
		}

		// A thread that is not running has been switched away from: its
		// stack pointer has been saved, and leads on like any other.
		if (thread != thread_get_current_thread())
			framePointer = (addr_t)thread->arch_info.sp;
		else {
			framePointer
				= debug_get_debug_registers(smp_get_current_cpu())->r1;
		}
	}

	struct iframe_stack* frameStack = NULL;
	if (thread != NULL) {
		frameStack = &thread->arch_info.iframes;

		kprintf("stack trace for thread %" B_PRId32 " \"%s\"\n", thread->id,
			thread->name);
		kprintf("    kernel stack: %p to %p\n",
			(void*)thread->kernel_stack_base,
			(void*)thread->kernel_stack_top);
		if (thread->user_stack_base != 0) {
			kprintf("      user stack: %p to %p\n",
				(void*)thread->user_stack_base,
				(void*)(thread->user_stack_base + thread->user_stack_size));
		}
	}

	kprintf("frame             caller            <image>:function + offset\n");

	for (int32 count = 0; framePointer != 0 && count < kMaxFrames; count++) {
		struct iframe* frame = frameStack != NULL
			? find_iframe(frameStack, framePointer) : NULL;
		if (frame != NULL) {
			// where an exception has interrupted something
			print_iframe(frame);
			print_stack_frame(thread, frame->srr0, framePointer);
			framePointer = frame->r[1];
			continue;
		}

		addr_t ip;
		addr_t nextFramePointer;
		if (get_next_frame(framePointer, &nextFramePointer, &ip) != B_OK) {
			kprintf("%016lx -- read fault\n", framePointer);
			break;
		}

		if (ip == 0 || nextFramePointer == 0)
			break;

		print_stack_frame(thread, ip, framePointer);
		framePointer = nextFramePointer;
	}

	return 0;
}


//	#pragma mark -


// The stack frame a fault in the kernel debugger is handled on: the header
// every frame starts with, and what ppc64le_debug_fault_handler() needs.
struct debug_fault_frame {
	uint64	header[4];
	void*	jump_buffer;
	uint64	padding;
};

extern "C" void ppc64le_debug_fault_handler();


/*!	Calls the function, and returns through the jump buffer should that
	touch memory it cannot get at.
*/
void
arch_debug_call_with_fault_handler(cpu_ent* cpu, jmp_buf jumpBuffer,
	void (*function)(void*), void* parameter)
{
	debug_fault_frame frame;
	memset(&frame, 0, sizeof(frame));
	frame.jump_buffer = jumpBuffer;

	cpu->fault_handler = (addr_t)&ppc64le_debug_fault_handler;
	cpu->fault_handler_stack_pointer = (addr_t)&frame;

	function(parameter);
}


void
arch_debug_save_registers(struct arch_debug_registers* registers)
{
	// the frame of our caller
	registers->r1 = (addr_t)get_current_stack_frame()->previous;
}


void
arch_debug_stack_trace(void)
{
	stack_trace(0, NULL);
}


bool
arch_debug_walk_stack(Thread* thread, bool (*callback)(void*, addr_t),
	void* context)
{
	addr_t framePointer;
	if (thread == thread_get_current_thread()) {
		framePointer = (addr_t)get_current_stack_frame();
	} else if (thread->state == B_THREAD_RUNNING) {
		// the thread is running on another CPU
		if (thread->cpu == NULL)
			return false;

		arch_debug_registers* registers
			= debug_get_debug_registers(thread->cpu->cpu_num);
		if (registers == NULL)
			return false;

		framePointer = registers->r1;
	} else {
		framePointer = (addr_t)thread->arch_info.sp;
	}

	struct iframe_stack* frameStack = &thread->arch_info.iframes;

	for (int32 i = 0; framePointer != 0 && i < kMaxFrames; i++) {
		addr_t ip;
		addr_t nextFramePointer;

		struct iframe* frame = find_iframe(frameStack, framePointer);
		if (frame != NULL) {
			ip = frame->srr0;
			nextFramePointer = frame->r[1];
		} else if (get_next_frame(framePointer, &nextFramePointer, &ip)
				!= B_OK || ip == 0) {
			break;
		}

		if (callback(context, ip))
			return true;

		framePointer = nextFramePointer;
	}

	return false;
}


int32
arch_get_stack_trace(addr_t* returnAddresses, int32 maxCount,
	int32 skipIframes, int32 skipFrames, uint32 flags)
{
	// Keep skipping normal stack frames until we've skipped the iframes we're
	// supposed to skip.
	if (skipIframes > 0)
		skipFrames = INT_MAX;

	Thread* thread = thread_get_current_thread();
	if (thread == NULL)
		return 0;

	struct iframe_stack* frameStack = &thread->arch_info.iframes;
	addr_t framePointer = (addr_t)get_current_stack_frame();
	int32 count = 0;

	for (int32 i = 0; framePointer != 0 && count < maxCount && i < kMaxFrames;
			i++) {
		addr_t ip;
		addr_t nextFramePointer;

		struct iframe* frame = find_iframe(frameStack, framePointer);
		if (frame != NULL) {
			ip = frame->srr0;
			nextFramePointer = frame->r[1];

			if (skipIframes > 0) {
				skipIframes--;
				if (skipIframes == 0)
					skipFrames = 0;
			}
		} else if (get_next_frame(framePointer, &nextFramePointer, &ip)
				!= B_OK || ip == 0) {
			break;
		}

		bool isKernel = IS_KERNEL_ADDRESS(ip);
		if ((isKernel && (flags & STACK_TRACE_KERNEL) == 0)
			|| (!isKernel && (flags & STACK_TRACE_USER) == 0)) {
			break;
		}

		if (skipFrames > 0)
			skipFrames--;
		else
			returnAddresses[count++] = ip;

		framePointer = nextFramePointer;
	}

	return count;
}


void*
arch_debug_get_interrupt_pc(bool* _isSyscall)
{
	Thread* thread = thread_get_current_thread();
	if (thread == NULL || thread->arch_info.iframes.index == 0)
		return NULL;

	struct iframe* frame = thread->arch_info.iframes.frames[
		thread->arch_info.iframes.index - 1];
	if (_isSyscall != NULL)
		*_isSyscall = frame->vector == 0xc00;

	return (void*)frame->srr0;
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
	add_debugger_command("where", &stack_trace,
		"Stack crawl for current thread (or any other)");
	add_debugger_command("bt", &stack_trace, "Same as \"where\"");
	add_debugger_command("sc", &stack_trace, "Same as \"where\"");

	return B_OK;
}
