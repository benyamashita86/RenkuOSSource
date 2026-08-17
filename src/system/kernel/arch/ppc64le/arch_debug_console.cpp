/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/debug_console.h>

#include <boot/kernel_args.h>
#include <kernel.h>
#include <string.h>


// hypervisor calls of a logical partition
static const uint64 kHypercallPutTermChar = 0x58;

extern "C" uint64 ppc64le_hypercall(uint64 opcode, uint64 arg1, uint64 arg2,
	uint64 arg3, uint64 arg4);

// The unit address of the virtual terminal. 0 selects the default one.
// TODO: get it from the device tree.
static uint64 sTerminal = 0;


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
	// TODO: H_GET_TERM_CHAR returns the characters in registers
	return -1;
}


char
arch_debug_serial_getchar(void)
{
	return 0;
}


void
arch_debug_serial_putchar(char c)
{
	// The characters are passed in r6 and r7, the first one in the most
	// significant byte.
	if (c == '\n') {
		ppc64le_hypercall(kHypercallPutTermChar, sTerminal, 2,
			((uint64)'\r' << 56) | ((uint64)'\n' << 48), 0);
		return;
	}

	ppc64le_hypercall(kHypercallPutTermChar, sTerminal, 1,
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
	return B_OK;
}


status_t
arch_debug_console_init_settings(kernel_args* args)
{
	return B_OK;
}
