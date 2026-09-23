/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include <arch/platform.h>

#include <arch_rtas.h>
#include <boot/kernel_args.h>


void* gFDT = NULL;


status_t
arch_platform_init(kernel_args* args)
{
	gFDT = args->arch_args.fdt;
	return B_OK;
}


status_t
arch_platform_init_post_vm(kernel_args* args)
{
	// needs the mapping of the physical memory
	ppc64le_rtas_init(args);
	return B_OK;
}


status_t
arch_platform_init_post_thread(kernel_args* args)
{
	return B_OK;
}
