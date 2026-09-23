/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch_rtas.h>

#include <string.h>

#include <ByteOrder.h>

#include <arch/int.h>
#include <arch/vm_translation_map.h>
#include <boot/kernel_args.h>
#include <kernel.h>
#include <util/AutoLock.h>

extern "C" {
#include <libfdt.h>
}


extern "C" void ppc64le_rtas_enter(phys_addr_t arguments, phys_addr_t base,
	phys_addr_t entry, phys_addr_t returnAddress);

extern void* gFDT;
extern uint8 ppc64le_exception_vectors;
extern uint8 ppc64le_rtas_return;


// what RTAS is handed: all cells are big endian
struct rtas_arguments {
	uint32	token;
	uint32	argument_count;
	uint32	return_count;
	uint32	cells[RTAS_MAX_ARGUMENTS];
};


static phys_addr_t sBase;
static phys_addr_t sEntry;
static int sNode = -1;
static rtas_arguments* sArguments;
static spinlock sLock = B_SPINLOCK_INITIALIZER;


status_t
ppc64le_rtas_init(kernel_args* args)
{
	if (args->arch_args.rtas_size == 0 || gFDT == NULL)
		return B_ENTRY_NOT_FOUND;

	sNode = fdt_path_offset(gFDT, "/rtas");
	if (sNode < 0)
		return B_ENTRY_NOT_FOUND;

	sBase = args->arch_args.rtas_base;
	sEntry = args->arch_args.rtas_entry;
	sArguments = (rtas_arguments*)VirtFromPhys(
		RTAS_ARGUMENTS_PHYSICAL_ADDRESS);

	dprintf("RTAS at %#" B_PRIxPHYSADDR ", entry %#" B_PRIxPHYSADDR "\n",
		sBase, sEntry);
	return B_OK;
}


/*!	Returns the token of the given service, or a negative value if RTAS does
	not provide it.
*/
int32
ppc64le_rtas_token(const char* service)
{
	if (sNode < 0)
		return -1;

	int length;
	const void* property = fdt_getprop(gFDT, sNode, service, &length);
	if (property == NULL || length != (int)sizeof(uint32))
		return -1;

	return B_BENDIAN_TO_HOST_INT32(*(const uint32*)property);
}


/*!	Calls an RTAS service. The first return value is its status, 0 on
	success and negative on failure; the function itself only fails if the
	call could not be made.
*/
status_t
ppc64le_rtas_call(int32 token, uint32 argumentCount, const uint32* arguments,
	uint32 returnCount, uint32* returnValues)
{
	if (sNode < 0 || token < 0)
		return B_NOT_SUPPORTED;
	if (argumentCount + returnCount > RTAS_MAX_ARGUMENTS)
		return B_BAD_VALUE;

	// RTAS is not reentrant, and there is only one argument buffer.
	InterruptsSpinLocker locker(sLock);

	sArguments->token = B_HOST_TO_BENDIAN_INT32(token);
	sArguments->argument_count = B_HOST_TO_BENDIAN_INT32(argumentCount);
	sArguments->return_count = B_HOST_TO_BENDIAN_INT32(returnCount);
	for (uint32 i = 0; i < argumentCount; i++)
		sArguments->cells[i] = B_HOST_TO_BENDIAN_INT32(arguments[i]);
	for (uint32 i = 0; i < returnCount; i++)
		sArguments->cells[argumentCount + i] = 0;

	// It returns to the stub that has been copied to low memory along with
	// the exception vectors.
	phys_addr_t returnAddress = EXCEPTION_VECTORS_PHYSICAL_BASE
		+ (&ppc64le_rtas_return - &ppc64le_exception_vectors);

	ppc64le_rtas_enter(RTAS_ARGUMENTS_PHYSICAL_ADDRESS, sBase, sEntry,
		returnAddress);

	for (uint32 i = 0; i < returnCount; i++) {
		returnValues[i] = B_BENDIAN_TO_HOST_INT32(
			sArguments->cells[argumentCount + i]);
	}

	return B_OK;
}
