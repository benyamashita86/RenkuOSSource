/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "start.h"

#include <string.h>

#include <OS.h>
#include <platform/openfirmware/openfirmware.h>

#include "machine.h"


extern "C" void start_loader(void* openFirmwareEntry);
extern "C" intptr_t of_client_call(void* args, addr_t entry);

// GCC defined globals
extern uint8 __bss_start;
extern uint8 _end;

static addr_t sOpenFirmwareEntry;


static void
clear_bss(void)
{
	memset(&__bss_start, 0, &_end - &__bss_start);
}


static intptr_t
call_open_firmware(void* args)
{
	return of_client_call(args, sOpenFirmwareEntry);
}


void
determine_machine(void)
{
	gMachine = MACHINE_CHRP;
}


extern "C" void
start_loader(void* openFirmwareEntry)
{
	// _start has put us on our own stack already

	clear_bss();
	call_ctors();
		// call C++ constructors before doing anything else

	sOpenFirmwareEntry = (addr_t)openFirmwareEntry;
	start((void*)&call_open_firmware);
}
