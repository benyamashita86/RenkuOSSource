/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/debug_console.h>

#include <string.h>

#include <arch/cpu.h>
#include <arch_hypercall.h>
#include <boot/kernel_args.h>
#include <kernel.h>
#include <libfdt.h>


// The unit address of the virtual terminal. 0 selects the default one, which
// serves until the device tree has named the one the firmware booted with.
static uint64 sTerminal = 0;

// what the hypervisor has handed out and nobody has asked for yet
static char sInput[16];
static uint32 sInputCount;
static uint32 sInputIndex;


void
arch_debug_remove_interrupt_handler(uint32 line)
{
}


void
arch_debug_install_interrupt_handlers(void)
{
}


int
arch_debug_blue_screen_try_getchar(void)
{
	return -1;
}


char
arch_debug_blue_screen_getchar(void)
{
	return 0;
}


int
arch_debug_serial_try_getchar(void)
{
	// The hypervisor hands out up to 16 characters at once: their number,
	// and the characters in two registers, the first one in the most
	// significant byte.
	if (sInputIndex >= sInputCount) {
		uint64 results[HYPERCALL_RESULT_COUNT];
		if (ppc64le_hypercall_results(H_GET_TERM_CHAR, sTerminal, 0, 0,
				results) != H_SUCCESS || results[0] == 0) {
			return -1;
		}

		sInputCount = min_c(results[0], sizeof(sInput));
		sInputIndex = 0;
		for (uint32 i = 0; i < sInputCount; i++)
			sInput[i] = (char)(results[1 + i / 8] >> (56 - (i % 8) * 8));
	}

	return (uint8)sInput[sInputIndex++];
}


char
arch_debug_serial_getchar(void)
{
	while (true) {
		int c = arch_debug_serial_try_getchar();
		if (c >= 0)
			return (char)c;

		arch_cpu_pause();
	}
}


void
arch_debug_serial_putchar(char c)
{
	// The characters are passed in r6 and r7, the first one in the most
	// significant byte.
	if (c == '\n') {
		ppc64le_hypercall(H_PUT_TERM_CHAR, sTerminal, 2,
			((uint64)'\r' << 56) | ((uint64)'\n' << 48), 0);
		return;
	}

	ppc64le_hypercall(H_PUT_TERM_CHAR, sTerminal, 1,
		(uint64)(uint8)c << 56, 0);
}


void
arch_debug_serial_puts(const char* string)
{
	while (*string != '\0') {
		arch_debug_serial_putchar(*string);
		string++;
	}
}


void
arch_debug_serial_early_boot_message(const char* string)
{
	arch_debug_serial_puts(string);
}


status_t
arch_debug_console_init(kernel_args* args)
{
	// The firmware records the console it booted with. When that is a virtual
	// terminal, its unit address is what the hypervisor knows it by.
	const void* fdt = args->arch_args.fdt.Pointer();
	if (fdt == NULL)
		return B_OK;

	int chosen = fdt_path_offset(fdt, "/chosen");
	if (chosen < 0)
		return B_OK;

	const char* path = (const char*)fdt_getprop(fdt, chosen,
		"linux,stdout-path", NULL);
	if (path == NULL)
		return B_OK;

	int node = fdt_path_offset(fdt, path);
	if (node < 0 || fdt_node_check_compatible(fdt, node, "hvterm1") != 0)
		return B_OK;

	int length;
	const uint32* reg = (const uint32*)fdt_getprop(fdt, node, "reg", &length);
	if (reg == NULL || length < (int)sizeof(uint32))
		return B_OK;

	sTerminal = fdt32_to_cpu(reg[0]);
	return B_OK;
}


status_t
arch_debug_console_init_settings(kernel_args* args)
{
	return B_OK;
}
