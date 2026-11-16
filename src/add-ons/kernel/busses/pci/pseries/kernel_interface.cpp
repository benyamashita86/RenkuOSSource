/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "PSeriesPCIController.h"


device_manager_info* gDeviceManager;
pci_module_info* gPCI;


static pci_controller_module_info sPCIControllerDriver = {
	.info = {
		.info = {
			.name = PSERIES_PCI_DRIVER_MODULE_NAME,
		},
		.supports_device = PSeriesPCIController::SupportsDevice,
		.register_device = PSeriesPCIController::RegisterDevice,
		.init_driver = [](device_node* node, void** _driverCookie) {
			return PSeriesPCIController::InitDriver(node,
				*(PSeriesPCIController**)_driverCookie);
		},
		.uninit_driver = [](void* driverCookie) {
			return static_cast<PSeriesPCIController*>(driverCookie)
				->UninitDriver();
		},
	},
	.read_pci_config = [](void* cookie, uint8 bus, uint8 device,
			uint8 function, uint16 offset, uint8 size, uint32* _value) {
		return static_cast<PSeriesPCIController*>(cookie)->ReadConfig(bus,
			device, function, offset, size, *_value);
	},
	.write_pci_config = [](void* cookie, uint8 bus, uint8 device,
			uint8 function, uint16 offset, uint8 size, uint32 value) {
		return static_cast<PSeriesPCIController*>(cookie)->WriteConfig(bus,
			device, function, offset, size, value);
	},
	.get_max_bus_devices = [](void* cookie, int32* _count) {
		return static_cast<PSeriesPCIController*>(cookie)->GetMaxBusDevices(
			*_count);
	},
	.read_pci_irq = [](void* cookie, uint8 bus, uint8 device, uint8 function,
			uint8 pin, uint8* _irq) {
		return static_cast<PSeriesPCIController*>(cookie)->ReadIrq(bus,
			device, function, pin, *_irq);
	},
	.write_pci_irq = [](void* cookie, uint8 bus, uint8 device, uint8 function,
			uint8 pin, uint8 irq) {
		return static_cast<PSeriesPCIController*>(cookie)->WriteIrq(bus,
			device, function, pin, irq);
	},
	.get_range = [](void* cookie, uint32 index, pci_resource_range* _range) {
		return static_cast<PSeriesPCIController*>(cookie)->GetRange(index,
			_range);
	},
	.finalize = [](void* cookie) {
		return static_cast<PSeriesPCIController*>(cookie)->Finalize();
	},
	.allocate_msix_vectors = [](void* cookie, uint8 bus, uint8 device,
			uint8 function, uint32 count, uint32* _startVector) {
		return static_cast<PSeriesPCIController*>(cookie)
			->AllocateMSIXVectors(bus, device, function, count,
				*_startVector);
	},
	.free_msix_vectors = [](void* cookie, uint8 bus, uint8 device,
			uint8 function, uint32 count, uint32 startVector) {
		static_cast<PSeriesPCIController*>(cookie)->FreeMSIXVectors(bus,
			device, function, count, startVector);
	},
	.allocate_msi_vectors = [](void* cookie, uint8 bus, uint8 device,
			uint8 function, uint32 count, uint32* _startVector) {
		return static_cast<PSeriesPCIController*>(cookie)
			->AllocateMSIVectors(bus, device, function, count,
				*_startVector);
	},
	.free_msi_vectors = [](void* cookie, uint8 bus, uint8 device,
			uint8 function, uint32 count, uint32 startVector) {
		static_cast<PSeriesPCIController*>(cookie)->FreeMSIVectors(bus,
			device, function, count, startVector);
	}
};


_EXPORT module_dependency module_dependencies[] = {
	{ B_DEVICE_MANAGER_MODULE_NAME, (module_info**)&gDeviceManager },
	{ B_PCI_MODULE_NAME, (module_info**)&gPCI },
	{}
};

_EXPORT module_info* modules[] = {
	(module_info*)&sPCIControllerDriver,
	NULL
};
