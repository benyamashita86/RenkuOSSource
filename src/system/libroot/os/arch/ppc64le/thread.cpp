/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <OS.h>

#include <tls.h>

#include "syscalls.h"


thread_id
find_thread(const char* name)
{
	if (name == NULL)
		return (thread_id)(addr_t)tls_get(TLS_THREAD_ID_SLOT);

	return _kern_find_thread(name);
}
