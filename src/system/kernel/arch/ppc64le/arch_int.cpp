/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <interrupts.h>

#include <string.h>

#include <arch/cpu.h>
#include <arch/smp.h>
#include <arch_mmu.h>
#include <arch_rtas.h>
#include <arch/vm_translation_map.h>
#include <boot/kernel_args.h>
#include <kernel.h>
#include <kscheduler.h>
#include <smp.h>
#include <thread.h>
#include <timer.h>
#include <util/AutoLock.h>
#include <vm/vm.h>
#include <vm/vm_priv.h>
#include <vm/VMAddressSpace.h>

#include "PPC64LEVMTranslationMap.h"


extern "C" uint64 ppc64le_hypercall(uint64 opcode, uint64 arg1, uint64 arg2,
	uint64 arg3, uint64 arg4);
extern "C" uint64 ppc64le_hypercall_result(uint64 opcode, uint64 arg1,
	uint64 arg2, uint64 arg3, uint64* _result);
extern "C" void ppc64le_exception_entry();
extern "C" void ppc64le_exception_handler(struct iframe* iframe);

extern uint8 ppc64le_exception_vectors;
extern uint8 ppc64le_exception_vectors_end;

// H_SET_MODE: where and how the processor enters the exception vectors
static const uint64 kSetModeAddressTranslation = 3;
static const uint64 kSetModeVectorsAtC000 = 3;

// storage exception reasons, in DSISR for data and SRR1 for instructions
static const uint64 kStorageFaultIsStore = 0x02000000;

static ppc64le_cpu_exception_context sCPUExceptionContexts[SMP_MAX_CPUS];

// the sources the vectors stand for; the first ones are not handed out, so
// that 0 never looks like a valid interrupt line
static const int32 kFirstSourceVector = 16;
static uint32 sSources[NUM_IO_VECTORS];
static spinlock sSourcesLock = B_SPINLOCK_INITIALIZER;

// the source number in what the hypervisor reports as pending
static const uint32 kSourceMask = 0x00ffffff;
// TODO: the interrupt server of the boot CPU, see "ibm,ppc-interrupt-server#s"
static const uint32 kInterruptServer = 0;
static const uint32 kSourcePriority = 5;


// The inline versions in arch_int.h shadow these. They are still needed for
// everything that takes their address or was built without the header.
#undef arch_int_enable_interrupts
#undef arch_int_disable_interrupts
#undef arch_int_restore_interrupts
#undef arch_int_are_interrupts_enabled


void
arch_int_enable_interrupts(void)
{
	arch_int_enable_interrupts_inline();
}


int
arch_int_disable_interrupts(void)
{
	return arch_int_disable_interrupts_inline();
}


void
arch_int_restore_interrupts(int oldState)
{
	arch_int_restore_interrupts_inline(oldState);
}


bool
arch_int_are_interrupts_enabled(void)
{
	return arch_int_are_interrupts_enabled_inline();
}


//	#pragma mark - interrupt controller


// The interrupt controller of a logical partition is XICS: the pending
// interrupt is fetched from and acknowledged to the hypervisor, and the
// sources are configured through RTAS.


/*!	Sets the priority below which interrupts are held back. 0xff lets all
	of them through.
*/
static void
xics_set_priority(uint8 priority)
{
	ppc64le_hypercall(H_CPPR, priority, 0, 0, 0);
}


int32
ppc64le_allocate_interrupt_vector(uint32 source)
{
	InterruptsSpinLocker locker(sSourcesLock);

	int32 free = -1;
	for (int32 i = kFirstSourceVector; i < NUM_IO_VECTORS; i++) {
		if (sSources[i] == source)
			return i;
		if (sSources[i] == 0 && free < 0)
			free = i;
	}

	if (free >= 0)
		sSources[free] = source;

	return free;
}


static void
handle_external_interrupt()
{
	// This accepts the most favored pending interrupt, and raises the
	// priority to its own until it is acknowledged.
	uint64 pending = 0;
	if (ppc64le_hypercall_result(H_XIRR, 0, 0, 0, &pending) != H_SUCCESS)
		return;

	uint32 source = pending & kSourceMask;
	if (source == 0)
		return;

	int32 vector = -1;
	for (int32 i = kFirstSourceVector; i < NUM_IO_VECTORS; i++) {
		if (sSources[i] == source) {
			vector = i;
			break;
		}
	}

	if (vector >= 0)
		io_interrupt_handler(vector, B_LEVEL_TRIGGERED);
	else
		dprintf("interrupt from unknown source %#" B_PRIx32 "\n", source);

	ppc64le_hypercall(H_EOI, pending, 0, 0, 0);
}


void
arch_int_enable_io_interrupt(int32 irq)
{
	if (irq < kFirstSourceVector || irq >= NUM_IO_VECTORS
		|| sSources[irq] == 0) {
		return;
	}

	// source, interrupt server, priority
	uint32 arguments[3] = { sSources[irq], kInterruptServer, kSourcePriority };
	uint32 status;
	ppc64le_rtas_call(ppc64le_rtas_token("ibm,set-xive"), 3, arguments, 1,
		&status);
	ppc64le_rtas_call(ppc64le_rtas_token("ibm,int-on"), 1, arguments, 1,
		&status);
}


void
arch_int_disable_io_interrupt(int32 irq)
{
	if (irq < kFirstSourceVector || irq >= NUM_IO_VECTORS
		|| sSources[irq] == 0) {
		return;
	}

	uint32 source = sSources[irq];
	uint32 status;
	ppc64le_rtas_call(ppc64le_rtas_token("ibm,int-off"), 1, &source, 1,
		&status);
}


void
arch_int_configure_io_interrupt(int32 irq, uint32 config)
{
}


int32
arch_int_assign_to_cpu(int32 irq, int32 cpu)
{
	// intentionally left blank; no SMP support yet
	return 0;
}


struct ppc64le_cpu_exception_context*
ppc64le_get_cpu_exception_context(int32 cpu)
{
	return &sCPUExceptionContexts[cpu];
}


static void
print_iframe(struct iframe* frame)
{
	dprintf("iframe at %p:\n", frame);
	dprintf("  vector %#" B_PRIx64 "  srr0 %#018" B_PRIx64 "  srr1 %#018"
		B_PRIx64 "\n", frame->vector, frame->srr0, frame->srr1);
	dprintf("  dar %#018" B_PRIx64 "  dsisr %#010" B_PRIx64 "  lr %#018"
		B_PRIx64 "\n", frame->dar, frame->dsisr, frame->lr);
	dprintf("  ctr %#018" B_PRIx64 "  cr %#010" B_PRIx64 "  xer %#010"
		B_PRIx64 "\n", frame->ctr, frame->cr, frame->xer);
	for (int32 i = 0; i < 32; i += 4) {
		dprintf("  r%-2" B_PRId32 " %#018" B_PRIx64 " %#018" B_PRIx64
			" %#018" B_PRIx64 " %#018" B_PRIx64 "\n", i, frame->r[i],
			frame->r[i + 1], frame->r[i + 2], frame->r[i + 3]);
	}
}


static void
handle_storage_exception(struct iframe* frame)
{
	// For an instruction the faulting address is the one of the
	// instruction, and the reason comes in SRR1 instead of DSISR.
	bool isExecute = frame->vector == 0x400 || frame->vector == 0x480;
	addr_t address = isExecute ? frame->srr0 : frame->dar;
	bool isWrite = !isExecute && (frame->dsisr & kStorageFaultIsStore) != 0;
	bool isUser = (frame->srr1 & MSR_PR) != 0;

	// Most of the time it is just the referenced or changed bit missing.
	VMAddressSpace* addressSpace = IS_KERNEL_ADDRESS(address)
		? VMAddressSpace::Kernel() : VMAddressSpace::GetCurrent();
	if (addressSpace != NULL) {
		bool handled = ((PPC64LEVMTranslationMap*)
			addressSpace->TranslationMap())->SetAccessedFlags(address,
				isWrite, isExecute, isUser);
		if (!IS_KERNEL_ADDRESS(address))
			addressSpace->Put();
		if (handled)
			return;
	}

	Thread* thread = thread_get_current_thread();

	if (debug_debugger_running()) {
		// if this CPU or this thread has a fault handler, we're allowed to
		// be here
		cpu_ent* cpu = &gCPU[smp_get_current_cpu()];
		if (cpu->fault_handler != 0) {
			frame->srr0 = cpu->fault_handler;
			frame->r[1] = cpu->fault_handler_stack_pointer;
			return;
		}

		if (thread != NULL && thread->fault_handler != NULL) {
			frame->srr0 = (addr_t)thread->fault_handler;
			return;
		}

		print_iframe(frame);
		panic("page fault in debugger without fault handler! Touching "
			"address %p from ip %p\n", (void*)address, (void*)frame->srr0);
		return;
	}

	if ((frame->srr1 & MSR_EE) == 0) {
		// The interrupts were disabled, so the page fault was not allowed
		// to happen.
		if (thread != NULL && thread->fault_handler != NULL) {
			frame->srr0 = (addr_t)thread->fault_handler;
			return;
		}

		print_iframe(frame);
		panic("page fault, but interrupts were disabled. Touching address "
			"%p from ip %p\n", (void*)address, (void*)frame->srr0);
		return;
	}

	if (thread != NULL && thread->page_faults_allowed < 1) {
		print_iframe(frame);
		panic("page fault not allowed at this place. Touching address "
			"%p from ip %p\n", (void*)address, (void*)frame->srr0);
		return;
	}

	enable_interrupts();

	addr_t newIP = 0;
	vm_page_fault(address, frame->srr0, isWrite, isExecute, isUser, &newIP);
	if (newIP != 0) {
		// the fault handler of the thread wants to continue elsewhere
		frame->srr0 = newIP;
	}

	disable_interrupts();
}


void
ppc64le_exception_handler(struct iframe* frame)
{
	Thread* thread = thread_get_current_thread();
	if (thread != NULL)
		ppc64le_push_iframe(&thread->arch_info.iframes, frame);

	switch (frame->vector) {
		case 0x300:	// data storage
		case 0x400:	// instruction storage
		case 0x380:	// data segment: the address is not a valid one at all
		case 0x480:	// instruction segment
			handle_storage_exception(frame);
			break;

		case 0x500:	// external interrupt
			handle_external_interrupt();
			break;

		case 0x900:	// decrementer
			// It keeps interrupting for as long as its value is negative.
			asm volatile("mtdec %0" : : "r" (0x7fffffffUL));
			timer_interrupt();
			break;

		default:
			print_iframe(frame);
			panic("unhandled exception %#" B_PRIx64 " at ip %p\n",
				frame->vector, (void*)frame->srr0);
			break;
	}

	if (thread == NULL)
		return;

	cpu_status state = disable_interrupts();
	if (thread->post_interrupt_callback != NULL) {
		void (*callback)(void*) = thread->post_interrupt_callback;
		void* data = thread->post_interrupt_data;

		thread->post_interrupt_callback = NULL;
		thread->post_interrupt_data = NULL;

		restore_interrupts(state);

		callback(data);
	} else if (thread->cpu->invoke_scheduler) {
		SpinLocker schedulerLocker(thread->scheduler_lock);
		scheduler_reschedule(B_THREAD_READY);
		schedulerLocker.Unlock();
		restore_interrupts(state);
	}

	ppc64le_pop_iframe(&thread->arch_info.iframes);
}


status_t
arch_int_init(kernel_args* args)
{
	// This has to happen before the VM is initialized: as soon as it maps
	// pages itself, they rely on the storage exceptions to get their
	// referenced and changed bits.

	// Set up the exception context of the boot CPU, which is all the vectors
	// know about the kernel.
	ppc64le_cpu_exception_context* context = &sCPUExceptionContexts[0];
	uint64 toc;
	asm volatile("mr %0, 2" : "=r" (toc));
	context->handler = (addr_t)&ppc64le_exception_entry;
	context->toc = toc;
	context->kernel_stack = 0;
	asm volatile("mtsprg0 %0" : : "r" (context));

	// The vectors go to low memory, where the processor expects them.
	void* vectors = (void*)(args->arch_args.physical_map.start
		+ EXCEPTION_VECTORS_PHYSICAL_BASE);
	size_t size = &ppc64le_exception_vectors_end - &ppc64le_exception_vectors;
	memcpy(vectors, &ppc64le_exception_vectors, size);
	arch_cpu_sync_icache(vectors, size);

	// Have exceptions taken with address translation on, which enters the
	// vectors through our mapping of the physical memory.
	uint64 status = ppc64le_hypercall(H_SET_MODE, kSetModeVectorsAtC000,
		kSetModeAddressTranslation, 0, 0);
	if (status != H_SUCCESS) {
		panic("the hypervisor refuses to relocate the exception vectors: %"
			B_PRId64, (int64)status);
	}

	return B_OK;
}


status_t
arch_int_init_post_vm(kernel_args* args)
{
	// All vectors stand for interrupt lines, see
	// ppc64le_allocate_interrupt_vector().
	reserve_io_interrupt_vectors(NUM_IO_VECTORS, 0, INTERRUPT_TYPE_IRQ);

	// accept external interrupts of any priority
	xics_set_priority(0xff);
	return B_OK;
}


status_t
arch_int_init_io(kernel_args* args)
{
	return B_OK;
}


status_t
arch_int_init_post_device_manager(kernel_args* args)
{
	return B_OK;
}
