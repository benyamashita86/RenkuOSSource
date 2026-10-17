/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <commpage.h>

#include <KernelExport.h>

#include <elf.h>


extern "C" void ppc64le_user_thread_exit();
extern "C" void ppc64le_user_signal_handler();


static void
register_commpage_function(const char* functionName, int32 commpageIndex,
	const char* commpageSymbolName)
{
	// get address and size of function
	elf_symbol_info symbolInfo;
	if (elf_lookup_kernel_symbol(functionName, &symbolInfo) != B_OK) {
		panic("register_commpage_function(): Failed to find function "
			"\"%s\"!", functionName);
	}

	// fill in the commpage table entry
	addr_t position = fill_commpage_entry(commpageIndex,
		(void*)symbolInfo.address, symbolInfo.size);

	// add symbol to the commpage image
	image_id image = get_commpage_image();
	elf_add_memory_image_symbol(image, commpageSymbolName, position,
		symbolInfo.size, B_SYMBOL_TYPE_TEXT);
}


status_t
arch_commpage_init(void)
{
	return B_OK;
}


status_t
arch_commpage_init_post_cpus(void)
{
	register_commpage_function("ppc64le_user_thread_exit",
		COMMPAGE_ENTRY_PPC64LE_THREAD_EXIT, "commpage_thread_exit");
	register_commpage_function("ppc64le_user_signal_handler",
		COMMPAGE_ENTRY_PPC64LE_SIGNAL_HANDLER, "commpage_signal_handler");

	return B_OK;
}
