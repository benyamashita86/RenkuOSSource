/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "PSeriesPCIController.h"

#include <string.h>

#include <new>

#include <ByteOrder.h>

#include <arch/int.h>
#include <arch_rtas.h>
#include <AutoDeleter.h>
#include <AutoDeleterDrivers.h>


// the "ranges" property of the bridge: the type of an address space
static const uint32 kRangeTypeMask = 0x03000000;
static const uint32 kRangeTypeIOPort = 0x01000000;
static const uint32 kRangeTypeMemory32 = 0x02000000;
static const uint32 kRangeTypeMemory64 = 0x03000000;
static const uint32 kRangePrefetchable = 0x40000000;

// "ibm,change-msi": what kind of interrupts a function is to have. Asking
// for none of them gives back the ones it has.
static const uint32 kChangeMSI = 3;
static const uint32 kChangeMSIX = 4;
// the result of an RTAS call that has to be repeated
static const int32 kRTASBusy = -2;
// the most MSI or MSI-X vectors a function gets
static const uint32 kMaxMSIVectors = 32;


static inline uint64
read_cells(const uint32* cells, int32 count)
{
	uint64 value = 0;
	for (int32 i = 0; i < count; i++)
		value = (value << 32) | B_BENDIAN_TO_HOST_INT32(cells[i]);

	return value;
}


/*!	The address RTAS expects for a register in the configuration space. The
	upper four bits of the offset, which only PCI Express has, go on top.
*/
static inline uint32
config_address(uint8 bus, uint8 device, uint8 function, uint16 offset)
{
	return ((uint32)(offset & 0xf00) << 20) | ((uint32)bus << 16)
		| ((uint32)device << 11) | ((uint32)function << 8) | (offset & 0xff);
}


//	#pragma mark - driver


PSeriesPCIController::PSeriesPCIController(device_node* node)
	:
	fNode(node),
	fUnitID(0),
	fReadConfigToken(-1),
	fWriteConfigToken(-1),
	fChangeMSIToken(-1),
	fQuerySourceToken(-1)
{
}


float
PSeriesPCIController::SupportsDevice(device_node* parent)
{
	const char* bus;
	if (gDeviceManager->get_attr_string(parent, B_DEVICE_BUS, &bus, false)
			< B_OK) {
		return -1.0f;
	}

	if (strcmp(bus, "fdt") != 0)
		return 0.0f;

	const char* compatible;
	if (gDeviceManager->get_attr_string(parent, "fdt/compatible", &compatible,
			false) < B_OK) {
		return -1.0f;
	}

	if (strcmp(compatible, "IBM,Logical_PHB") != 0)
		return 0.0f;

	return 1.0f;
}


status_t
PSeriesPCIController::RegisterDevice(device_node* parent)
{
	device_attr attrs[] = {
		{ B_DEVICE_PRETTY_NAME, B_STRING_TYPE,
			{ .string = "pSeries PCI Host Bridge" } },
		{ B_DEVICE_FIXED_CHILD, B_STRING_TYPE,
			{ .string = "bus_managers/pci/root/driver_v1" } },
		{}
	};

	return gDeviceManager->register_node(parent,
		PSERIES_PCI_DRIVER_MODULE_NAME, attrs, NULL, NULL);
}


status_t
PSeriesPCIController::InitDriver(device_node* node,
	PSeriesPCIController*& _driver)
{
	ObjectDeleter<PSeriesPCIController> driver(
		new(std::nothrow) PSeriesPCIController(node));
	if (!driver.IsSet())
		return B_NO_MEMORY;

	status_t status = driver->_ReadResourceInfo();
	if (status != B_OK)
		return status;

	_driver = driver.Detach();
	return B_OK;
}


void
PSeriesPCIController::UninitDriver()
{
	delete this;
}


status_t
PSeriesPCIController::_ReadResourceInfo()
{
	fReadConfigToken = ppc64le_rtas_token("ibm,read-pci-config");
	fWriteConfigToken = ppc64le_rtas_token("ibm,write-pci-config");
	if (fReadConfigToken < 0 || fWriteConfigToken < 0) {
		dprintf("pseries PCI: RTAS cannot access the configuration space\n");
		return B_NOT_SUPPORTED;
	}

	fChangeMSIToken = ppc64le_rtas_token("ibm,change-msi");
	fQuerySourceToken = ppc64le_rtas_token(
		"ibm,query-interrupt-source-number");
	if (fChangeMSIToken >= 0 && fQuerySourceToken >= 0)
		msi_set_interface(this);

	DeviceNodePutter<&gDeviceManager> fdtNode(
		gDeviceManager->get_parent_node(fNode));
	fdt_device_module_info* fdtModule;
	fdt_device* fdtDevice;
	status_t status = gDeviceManager->get_driver(fdtNode.Get(),
		(driver_module_info**)&fdtModule, (void**)&fdtDevice);
	if (status != B_OK)
		return status;

	// the bus unit ID is the address of the bridge in the device tree
	int length;
	const uint32* property = (const uint32*)fdtModule->get_prop(fdtDevice,
		"reg", &length);
	if (property == NULL || length < 8)
		return B_ERROR;

	fUnitID = read_cells(property, 2);
	dprintf("pseries PCI: bridge with unit ID %#" B_PRIx64 "\n", fUnitID);

	// Each range consists of three cells for the PCI address, the first of
	// which describes the address space, two for the address on our side,
	// and two for the size.
	property = (const uint32*)fdtModule->get_prop(fdtDevice, "ranges",
		&length);
	if (property == NULL) {
		dprintf("pseries PCI: no \"ranges\" property\n");
		return B_ERROR;
	}

	int32 count = length / (7 * sizeof(uint32));
	for (int32 i = 0; i < count; i++, property += 7) {
		uint32 type = B_BENDIAN_TO_HOST_INT32(property[0]);

		pci_resource_range range = {};
		range.pci_address = read_cells(property + 1, 2);
		range.host_address = read_cells(property + 3, 2);
		range.size = read_cells(property + 5, 2);
		if ((type & kRangePrefetchable) != 0)
			range.address_type |= PCI_address_prefetchable;

		switch (type & kRangeTypeMask) {
			case kRangeTypeIOPort:
				range.type = B_IO_PORT;
				break;

			case kRangeTypeMemory32:
				range.type = B_IO_MEMORY;
				range.address_type |= PCI_address_type_32;
				break;

			case kRangeTypeMemory64:
				range.type = B_IO_MEMORY;
				range.address_type |= PCI_address_type_64;
				break;

			default:
				continue;
		}

		dprintf("pseries PCI: range %#010" B_PRIx32 ": %#" B_PRIx64
			" at %#" B_PRIx64 ", size %#" B_PRIx64 "\n", type,
			(uint64)range.pci_address, (uint64)range.host_address,
			(uint64)range.size);
		fResourceRanges.Add(range);
	}

	return B_OK;
}


//	#pragma mark - PCI controller


status_t
PSeriesPCIController::ReadConfig(uint8 bus, uint8 device, uint8 function,
	uint16 offset, uint8 size, uint32& _value)
{
	if (size != 1 && size != 2 && size != 4)
		return B_BAD_VALUE;

	uint32 arguments[4] = {
		config_address(bus, device, function, offset),
		(uint32)(fUnitID >> 32), (uint32)fUnitID, size
	};
	uint32 returnValues[2];
	status_t status = ppc64le_rtas_call(fReadConfigToken, 4, arguments, 2,
		returnValues);
	if (status != B_OK)
		return status;

	if ((int32)returnValues[0] != 0) {
		// there is nothing at that address
		_value = 0xffffffff >> (8 * (4 - size));
		return B_OK;
	}

	_value = returnValues[1];
	return B_OK;
}


status_t
PSeriesPCIController::WriteConfig(uint8 bus, uint8 device, uint8 function,
	uint16 offset, uint8 size, uint32 value)
{
	if (size != 1 && size != 2 && size != 4)
		return B_BAD_VALUE;

	uint32 arguments[5] = {
		config_address(bus, device, function, offset),
		(uint32)(fUnitID >> 32), (uint32)fUnitID, size, value
	};
	uint32 returnValue;
	status_t status = ppc64le_rtas_call(fWriteConfigToken, 5, arguments, 1,
		&returnValue);
	if (status != B_OK)
		return status;

	return (int32)returnValue == 0 ? B_OK : B_IO_ERROR;
}


status_t
PSeriesPCIController::GetMaxBusDevices(int32& _count)
{
	_count = 32;
	return B_OK;
}


status_t
PSeriesPCIController::ReadIrq(uint8 bus, uint8 device, uint8 function,
	uint8 pin, uint8& _irq)
{
	return B_UNSUPPORTED;
}


status_t
PSeriesPCIController::WriteIrq(uint8 bus, uint8 device, uint8 function,
	uint8 pin, uint8 irq)
{
	return B_UNSUPPORTED;
}


status_t
PSeriesPCIController::GetRange(uint32 index, pci_resource_range* _range)
{
	if (index >= (uint32)fResourceRanges.Count())
		return B_BAD_INDEX;

	*_range = fResourceRanges[index];
	return B_OK;
}


/*!	Looks up the interrupt source the given function is wired to in the
	interrupt map of the host bridge, and enters the vector that stands for it
	as its interrupt line. \a bridge is the PCI-to-PCI bridge the function sits
	behind, or \c NULL on the root bus.
*/
void
PSeriesPCIController::_RouteInterrupt(fdt_device_module_info* fdtModule,
	struct fdt_interrupt_map* interruptMap, uint8 bus, uint8 device,
	uint8 function, const bridge_path* bridge)
{
	uint32 pin = gPCI->read_pci_config(bus, device, function,
		PCI_interrupt_pin, 1);
	if (pin == 0 || pin > 4)
		return;

	// The map describes the root bus only. A function behind a bridge shares
	// the bridge's pins: its pin is turned into the one of the bridge as the
	// PCI-to-PCI bridge specification lays down, up to the root bus.
	uint8 mapBus = bus;
	uint8 mapDevice = device;
	uint8 mapFunction = function;
	for (; bridge != NULL; bridge = bridge->parent) {
		pin = (pin - 1 + mapDevice) % 4 + 1;
		mapBus = bridge->bus;
		mapDevice = bridge->device;
		mapFunction = bridge->function;
	}

	uint32 address = ((uint32)mapBus << 16) | ((uint32)mapDevice << 11)
		| ((uint32)mapFunction << 8);
	uint32 source = fdtModule->lookup_interrupt_map(interruptMap, address,
		pin);
	if (source == 0xffffffff) {
		dprintf("pseries PCI: no interrupt for %u:%u:%u, pin %" B_PRIu32
			"\n", bus, device, function, pin);
		return;
	}

	int32 vector = ppc64le_allocate_interrupt_vector(source);
	if (vector < 0) {
		dprintf("pseries PCI: out of interrupt vectors\n");
		return;
	}

	dprintf("pseries PCI: %u:%u:%u uses interrupt source %#" B_PRIx32
		", vector %" B_PRId32 "\n", bus, device, function, source, vector);
	gPCI->update_interrupt_line(bus, device, function, vector);
}


/*!	Routes the interrupts of every function on \a bus, and on the buses behind
	the bridges found there. \a bridge is the one \a bus hangs off, or \c NULL
	for the root bus.
*/
void
PSeriesPCIController::_RouteBus(fdt_device_module_info* fdtModule,
	struct fdt_interrupt_map* interruptMap, uint8 bus,
	const bridge_path* bridge)
{
	for (uint8 device = 0; device < 32; device++) {
		uint32 vendorID = gPCI->read_pci_config(bus, device, 0, PCI_vendor_id,
			2);
		if (vendorID == 0xffff)
			continue;

		uint32 headerType = gPCI->read_pci_config(bus, device, 0,
			PCI_header_type, 1);
		uint8 functionCount = (headerType & PCI_multifunction) != 0 ? 8 : 1;
		for (uint8 function = 0; function < functionCount; function++) {
			_RouteInterrupt(fdtModule, interruptMap, bus, device, function,
				bridge);

			headerType = gPCI->read_pci_config(bus, device, function,
				PCI_header_type, 1);
			if ((headerType & PCI_header_type_mask)
					!= PCI_header_type_PCI_to_PCI_bridge) {
				continue;
			}

			// The bus manager has numbered the buses: the one behind a bridge
			// always has a higher number than the bridge's own, which rules
			// out going round in circles.
			uint32 secondaryBus = gPCI->read_pci_config(bus, device, function,
				PCI_secondary_bus, 1);
			if (secondaryBus <= bus)
				continue;

			bridge_path path = { bus, device, function, bridge };
			_RouteBus(fdtModule, interruptMap, secondaryBus, &path);
		}
	}
}


status_t
PSeriesPCIController::Finalize()
{
	DeviceNodePutter<&gDeviceManager> fdtNode(
		gDeviceManager->get_parent_node(fNode));
	fdt_device_module_info* fdtModule;
	fdt_device* fdtDevice;
	status_t status = gDeviceManager->get_driver(fdtNode.Get(),
		(driver_module_info**)&fdtModule, (void**)&fdtDevice);
	if (status != B_OK)
		return status;

	struct fdt_interrupt_map* interruptMap
		= fdtModule->get_interrupt_map(fdtDevice);
	if (interruptMap == NULL)
		return B_OK;

	_RouteBus(fdtModule, interruptMap, 0, NULL);
	return B_OK;
}


//	#pragma mark - message signalled interrupts


/*!	Asks the firmware to give the function \a count interrupts of the given
	type, or to take them away again.
*/
status_t
PSeriesPCIController::_ChangeMSI(uint8 bus, uint8 device, uint8 function,
	uint32 type, uint32 count)
{
	// The call is repeated with the sequence number it returned for as
	// long as the firmware is busy.
	uint32 sequence = 1;
	while (true) {
		uint32 arguments[6] = {
			config_address(bus, device, function, 0),
			(uint32)(fUnitID >> 32), (uint32)fUnitID, type, count, sequence
		};
		uint32 returnValues[3];
		status_t status = ppc64le_rtas_call(fChangeMSIToken, 6, arguments, 3,
			returnValues);
		if (status != B_OK)
			return status;

		if ((int32)returnValues[0] == kRTASBusy) {
			sequence = returnValues[2];
			snooze(1000);
			continue;
		}

		if ((int32)returnValues[0] != 0)
			return B_IO_ERROR;

		return returnValues[1] == count ? B_OK : B_NO_MEMORY;
	}
}


/*!	Has the firmware give the function \a count interrupts of the given
	type, and makes vectors for them. The firmware lets the device know
	which interrupts they are: it fills in the MSI-X table, or the address
	and the data of the MSI capability.
*/
status_t
PSeriesPCIController::_AllocateVectors(uint8 bus, uint8 device,
	uint8 function, uint32 type, uint32 count, uint32& _startVector)
{
	if (fChangeMSIToken < 0 || fQuerySourceToken < 0)
		return B_UNSUPPORTED;
	if (count == 0 || count > kMaxMSIVectors)
		return B_BAD_VALUE;

	status_t status = _ChangeMSI(bus, device, function, type, count);
	if (status != B_OK) {
		_ChangeMSI(bus, device, function, type, 0);
		return status;
	}

	// which sources the interrupts have got
	uint32 sources[kMaxMSIVectors];
	for (uint32 i = 0; i < count; i++) {
		uint32 arguments[4] = {
			config_address(bus, device, function, 0),
			(uint32)(fUnitID >> 32), (uint32)fUnitID, i
		};
		uint32 returnValues[3];
		status = ppc64le_rtas_call(fQuerySourceToken, 4, arguments, 3,
			returnValues);
		if (status == B_OK && (int32)returnValues[0] != 0)
			status = B_IO_ERROR;
		if (status != B_OK) {
			_ChangeMSI(bus, device, function, type, 0);
			return status;
		}

		sources[i] = returnValues[1];
	}

	int32 vector = ppc64le_allocate_interrupt_vectors(sources, count);
	if (vector < 0) {
		dprintf("pseries PCI: out of interrupt vectors\n");
		_ChangeMSI(bus, device, function, type, 0);
		return B_NO_MEMORY;
	}

	dprintf("pseries PCI: %u:%u:%u uses %" B_PRIu32 " %s sources from %#"
		B_PRIx32 ", vectors from %" B_PRId32 "\n", bus, device, function,
		count, type == kChangeMSIX ? "MSI-X" : "MSI", sources[0], vector);
	_startVector = vector;
	return B_OK;
}


void
PSeriesPCIController::_FreeVectors(uint8 bus, uint8 device, uint8 function,
	uint32 type, uint32 count, uint32 startVector)
{
	_ChangeMSI(bus, device, function, type, 0);
	ppc64le_free_interrupt_vectors(startVector, count);
}


status_t
PSeriesPCIController::AllocateMSIXVectors(uint8 bus, uint8 device,
	uint8 function, uint32 count, uint32& _startVector)
{
	return _AllocateVectors(bus, device, function, kChangeMSIX, count,
		_startVector);
}


void
PSeriesPCIController::FreeMSIXVectors(uint8 bus, uint8 device, uint8 function,
	uint32 count, uint32 startVector)
{
	_FreeVectors(bus, device, function, kChangeMSIX, count, startVector);
}


status_t
PSeriesPCIController::AllocateMSIVectors(uint8 bus, uint8 device,
	uint8 function, uint32 count, uint32& _startVector)
{
	return _AllocateVectors(bus, device, function, kChangeMSI, count,
		_startVector);
}


void
PSeriesPCIController::FreeMSIVectors(uint8 bus, uint8 device, uint8 function,
	uint32 count, uint32 startVector)
{
	_FreeVectors(bus, device, function, kChangeMSI, count, startVector);
}


status_t
PSeriesPCIController::AllocateVectors(uint32 count, uint32& startVector,
	uint64& address, uint32& data)
{
	// The firmware has to know which device they are for.
	return B_UNSUPPORTED;
}


void
PSeriesPCIController::FreeVectors(uint32 count, uint32 startVector)
{
}
