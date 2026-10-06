/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <atomic>

#include <arch_elf.h>
#include <runtime_loader/runtime_loader.h>

#include "support/TLS.h"
#include "tls.h"


struct tls_index {
	unsigned long	ti_module;
	unsigned long	ti_offset;
};

extern "C" void* __tls_get_addr(struct tls_index* index);

static std::atomic<int> sNextSlot(TLS_FIRST_FREE_SLOT);


/*!	The thread pointer, r13, points to the TLS slots of the thread. */
static inline void**
get_tls()
{
	void** tls;
	__asm__ __volatile__ ("mr %0, 13" : "=r" (tls));
	return tls;
}


int32
tls_allocate(void)
{
	if (sNextSlot < TLS_MAX_KEYS) {
		int32 next = sNextSlot++;
		if (next < TLS_MAX_KEYS)
			return next;
	}

	return B_NO_MEMORY;
}


void*
tls_get(int32 index)
{
	return get_tls()[index];
}


void**
tls_address(int32 index)
{
	return get_tls() + index;
}


void
tls_set(int32 index, void* value)
{
	get_tls()[index] = value;
}


void*
__tls_get_addr(struct tls_index* index)
{
	// the offsets the linker computes are biased
	return __gRuntimeLoader->get_tls_address(index->ti_module,
		index->ti_offset + TLS_DTV_OFFSET);
}
