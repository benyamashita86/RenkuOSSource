/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


/*!	The virtual terminal of a logical partition as a serial port. This is
	what "-serial" of QEMU and the console of the HMC are connected to. The
	hypervisor passes the characters in registers, 16 at most.
*/


#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>

#include <Drivers.h>
#include <KernelExport.h>

#include <arch_hypercall.h>
#include <lock.h>
#include <tty_module.h>
#include <util/AutoLock.h>


#define DRIVER_NAME		"pseries_console"
#define DEVICE_NAME		"ports/pseries_console"

// what a hypervisor call takes or returns at once
static const size_t kMaxTransfer = 16;

// how long to wait when there is no input, or the hypervisor has no room for
// more output
static const bigtime_t kPollInterval = 20000;
static const bigtime_t kBusyInterval = 1000;

// The unit address of the terminal. 0 selects the default one.
static const uint64 kTerminal = 0;

int32 api_version = B_CUR_DRIVER_API_VERSION;

static tty_module_info* sTTYModule;

// The device is the master, and what opens it gets the slave.
static struct tty* sMasterTTY;
static struct tty* sSlaveTTY;
static struct tty_cookie* sDeviceCookie;

static mutex sOutputLock = MUTEX_INITIALIZER("pseries console output");
static thread_id sInputThread = -1;
static bool sStopInput;


/*!	Packs up to eight characters into a register, the first one in the most
	significant byte.
*/
static uint64
pack_characters(const char* characters, size_t count)
{
	uint64 packed = 0;
	for (size_t i = 0; i < count; i++)
		packed |= (uint64)(uint8)characters[i] << (56 - i * 8);

	return packed;
}


/*!	Passes everything the terminal layer has for the device on to the
	hypervisor: what has been written, and the echo of what has been typed.
*/
static void
send_output()
{
	MutexLocker locker(sOutputLock);

	while (true) {
		int available = 0;
		sTTYModule->tty_control(sDeviceCookie, FIONREAD, &available,
			sizeof(available));
		if (available <= 0)
			return;

		char buffer[kMaxTransfer];
		size_t count = min_c((size_t)available, sizeof(buffer));
		if (sTTYModule->tty_read(sDeviceCookie, buffer, &count) != B_OK
			|| count == 0) {
			return;
		}

		uint64 low = count > 8 ? pack_characters(buffer + 8, count - 8) : 0;
		while (ppc64le_hypercall(H_PUT_TERM_CHAR, kTerminal, count,
				pack_characters(buffer, min_c(count, (size_t)8)), low)
					!= H_SUCCESS) {
			snooze(kBusyInterval);
		}
	}
}


static status_t
input_thread(void* data)
{
	while (!sStopInput) {
		// the number of characters, and the characters in two registers
		uint64 results[HYPERCALL_RESULT_COUNT];
		if (ppc64le_hypercall_results(H_GET_TERM_CHAR, kTerminal, 0, 0,
				results) != H_SUCCESS || results[0] == 0) {
			// Whoever writes more than the terminal layer has room for
			// waits in there for it to be taken away, and does not get to
			// do that itself.
			send_output();
			snooze(kPollInterval);
			continue;
		}

		char buffer[kMaxTransfer];
		size_t count = min_c(results[0], sizeof(buffer));
		for (size_t i = 0; i < count; i++)
			buffer[i] = (char)(results[1 + i / 8] >> (56 - (i % 8) * 8));

		sTTYModule->tty_write(sDeviceCookie, buffer, &count);
		send_output();
	}

	return B_OK;
}


static bool
console_service(struct tty* tty, uint32 op, void* buffer, size_t length)
{
	// There are no lines to control, and no modes to set.
	return true;
}


//	#pragma mark - device hooks


static status_t
console_open(const char* name, uint32 flags, void** _cookie)
{
	struct tty_cookie* cookie;
	status_t status = sTTYModule->tty_create_cookie(sSlaveTTY, sMasterTTY,
		flags, &cookie);
	if (status != B_OK)
		return status;

	*_cookie = cookie;
	return B_OK;
}


static status_t
console_close(void* cookie)
{
	sTTYModule->tty_close_cookie((struct tty_cookie*)cookie);
	return B_OK;
}


static status_t
console_free(void* cookie)
{
	sTTYModule->tty_destroy_cookie((struct tty_cookie*)cookie);
	return B_OK;
}


static status_t
console_read(void* cookie, off_t position, void* buffer, size_t* _length)
{
	return sTTYModule->tty_read((struct tty_cookie*)cookie, buffer, _length);
}


static status_t
console_write(void* cookie, off_t position, const void* buffer,
	size_t* _length)
{
	status_t status = sTTYModule->tty_write((struct tty_cookie*)cookie,
		buffer, _length);
	send_output();
	return status;
}


static status_t
console_control(void* cookie, uint32 op, void* buffer, size_t length)
{
	status_t status = sTTYModule->tty_control((struct tty_cookie*)cookie, op,
		buffer, length);

	// changing the modes may have produced output
	send_output();
	return status;
}


static status_t
console_select(void* cookie, uint8 event, uint32 ref, selectsync* sync)
{
	return sTTYModule->tty_select((struct tty_cookie*)cookie, event, ref,
		sync);
}


static status_t
console_deselect(void* cookie, uint8 event, selectsync* sync)
{
	return sTTYModule->tty_deselect((struct tty_cookie*)cookie, event, sync);
}


//	#pragma mark - driver hooks


status_t
init_hardware()
{
	return B_OK;
}


status_t
init_driver()
{
	status_t status = get_module(B_TTY_MODULE_NAME,
		(module_info**)&sTTYModule);
	if (status != B_OK)
		return status;

	status = sTTYModule->tty_create(console_service, NULL, &sMasterTTY);
	if (status != B_OK)
		goto err1;

	status = sTTYModule->tty_create(console_service, sMasterTTY, &sSlaveTTY);
	if (status != B_OK)
		goto err2;

	status = sTTYModule->tty_create_cookie(sMasterTTY, sSlaveTTY, O_RDWR,
		&sDeviceCookie);
	if (status != B_OK)
		goto err3;

	sStopInput = false;
	sInputThread = spawn_kernel_thread(input_thread, DRIVER_NAME " input",
		B_NORMAL_PRIORITY, NULL);
	if (sInputThread < 0) {
		status = sInputThread;
		goto err4;
	}

	resume_thread(sInputThread);
	return B_OK;

err4:
	sTTYModule->tty_close_cookie(sDeviceCookie);
	sTTYModule->tty_destroy_cookie(sDeviceCookie);
err3:
	sTTYModule->tty_destroy(sSlaveTTY);
err2:
	sTTYModule->tty_destroy(sMasterTTY);
err1:
	put_module(B_TTY_MODULE_NAME);
	return status;
}


void
uninit_driver()
{
	sStopInput = true;
	wait_for_thread(sInputThread, NULL);

	sTTYModule->tty_close_cookie(sDeviceCookie);
	sTTYModule->tty_destroy_cookie(sDeviceCookie);
	sTTYModule->tty_destroy(sSlaveTTY);
	sTTYModule->tty_destroy(sMasterTTY);

	put_module(B_TTY_MODULE_NAME);
}


const char**
publish_devices()
{
	static const char* sDevices[] = { DEVICE_NAME, NULL };
	return sDevices;
}


device_hooks*
find_device(const char* name)
{
	static device_hooks sHooks = {
		console_open,
		console_close,
		console_free,
		console_control,
		console_read,
		console_write,
		console_select,
		console_deselect
	};

	if (strcmp(name, DEVICE_NAME) != 0)
		return NULL;

	return &sHooks;
}
