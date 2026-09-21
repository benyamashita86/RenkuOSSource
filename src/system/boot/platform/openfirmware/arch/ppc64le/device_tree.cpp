/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "device_tree.h"

#include <string.h>

#include <ByteOrder.h>

#include <boot/kernel_args.h>
#include <boot/platform.h>
#include <boot/stage2.h>
#include <boot/stdio.h>
#include <platform/openfirmware/openfirmware.h>

extern "C" {
#include <libfdt.h>
}

#include "mmu.h"


// The kernel cannot ask the firmware about the hardware anymore, so it gets
// a copy of the device tree in the flattened format, and a copy of RTAS, the
// run time services that live in the address space of their caller.


// room for the tree while it is being built
static const size_t kMaxTreeSize = 4 * 1024 * 1024;
// longer properties than this are left out
static const size_t kMaxPropertySize = 256 * 1024;

static char* sPropertyBuffer;
static intptr_t sRTASNode = OF_FAILED;


/*!	Loads RTAS into memory of our own. This has to happen before the tree is
	flattened, which is how the kernel learns where it has ended up.
*/
status_t
rtas_init(void)
{
	sRTASNode = of_finddevice("/rtas");
	if (sRTASNode == OF_FAILED) {
		dprintf("no RTAS on this machine\n");
		return B_ENTRY_NOT_FOUND;
	}

	uint32 size;
	if (of_getprop(sRTASNode, "rtas-size", &size, sizeof(size))
			!= sizeof(size)) {
		return B_ERROR;
	}
	size = B_BENDIAN_TO_HOST_INT32(size);

	// RTAS is called in real mode, so the kernel must never map this
	// memory to anything else.
	void* base = mmu_allocate_reserved_memory(size);
	if (base == NULL)
		return B_NO_MEMORY;

	intptr_t rtas = of_open("/rtas");
	if (rtas == OF_FAILED)
		return B_ERROR;

	void* entry = NULL;
	if (of_call_method(rtas, "instantiate-rtas", 1, 1, base, &entry)
			== OF_FAILED) {
		dprintf("instantiating RTAS failed\n");
		return B_ERROR;
	}

	gKernelArgs.arch_args.rtas_base = (addr_t)base;
	gKernelArgs.arch_args.rtas_entry = (addr_t)entry;
	gKernelArgs.arch_args.rtas_size = size;

	dprintf("RTAS at %p, entry %p, size %" B_PRIu32 "\n", base, entry, size);
	return B_OK;
}


static const char*
node_name(intptr_t node, char* path, size_t pathSize)
{
	// the name of a node is the last component of its path
	int length = of_package_to_path(node, path, pathSize - 1);
	if (length < 0)
		return NULL;

	path[length] = '\0';

	const char* name = strrchr(path, '/');
	return name != NULL ? name + 1 : path;
}


static status_t
flatten_node(void* fdt, intptr_t node, const char* name)
{
	if (fdt_begin_node(fdt, name) != 0)
		return B_NO_MEMORY;

	bool hasHandle = false;
	char previous[64] = "";
	char property[64];
	while (of_nextprop(node, previous, property) == 1) {
		strlcpy(previous, property, sizeof(previous));

		// the name is what the node is entered under already
		if (strcmp(property, "name") == 0)
			continue;

		int length = of_getproplen(node, property);
		if (length < 0)
			continue;
		if ((size_t)length > kMaxPropertySize) {
			dprintf("leaving out property %s of %s: %d bytes\n", property,
				name, length);
			continue;
		}

		if (length > 0
			&& of_getprop(node, property, sPropertyBuffer, length)
				!= length) {
			continue;
		}

		if (fdt_property(fdt, property, sPropertyBuffer, length) != 0)
			return B_NO_MEMORY;

		if (strcmp(property, "phandle") == 0
			|| strcmp(property, "linux,phandle") == 0) {
			hasHandle = true;
		}
	}

	// Nodes refer to each other by their handles, which exist in the flat
	// tree only as a property.
	if (!hasHandle && fdt_property_u32(fdt, "phandle", (uint32)node) != 0)
		return B_NO_MEMORY;

	if (node == sRTASNode && gKernelArgs.arch_args.rtas_size != 0) {
		// under the names everybody else looks for
		if (fdt_property_u32(fdt, "linux,rtas-base",
				gKernelArgs.arch_args.rtas_base) != 0
			|| fdt_property_u32(fdt, "linux,rtas-entry",
				gKernelArgs.arch_args.rtas_entry) != 0) {
			return B_NO_MEMORY;
		}
	}

	for (intptr_t child = of_child(node); child != 0 && child != OF_FAILED;
			child = of_peer(child)) {
		char path[256];
		const char* childName = node_name(child, path, sizeof(path));
		if (childName == NULL)
			continue;

		status_t status = flatten_node(fdt, child, childName);
		if (status != B_OK)
			return status;
	}

	if (fdt_end_node(fdt) != 0)
		return B_NO_MEMORY;

	return B_OK;
}


/*!	Turns the device tree of the firmware into a flattened one, and leaves
	it to the kernel in its arguments.
*/
status_t
fdt_init(void)
{
	void* buffer = NULL;
	if (platform_allocate_region(&buffer, kMaxTreeSize + kMaxPropertySize,
			B_READ_AREA | B_WRITE_AREA) != B_OK) {
		return B_NO_MEMORY;
	}

	sPropertyBuffer = (char*)buffer + kMaxTreeSize;

	status_t status = B_NO_MEMORY;
	if (fdt_create(buffer, kMaxTreeSize) == 0
		&& fdt_finish_reservemap(buffer) == 0) {
		status = flatten_node(buffer, of_finddevice("/"), "");
	}
	if (status == B_OK && fdt_finish(buffer) != 0)
		status = B_NO_MEMORY;

	if (status == B_OK) {
		size_t size = fdt_totalsize(buffer);
		void* tree = kernel_args_malloc(size, 8);
		if (tree != NULL) {
			memcpy(tree, buffer, size);
			gKernelArgs.arch_args.fdt = tree;
			dprintf("flattened device tree: %" B_PRIuSIZE " bytes at %p\n",
				size, tree);
		} else
			status = B_NO_MEMORY;
	}

	platform_free_region(buffer, kMaxTreeSize + kMaxPropertySize);
	return status;
}
