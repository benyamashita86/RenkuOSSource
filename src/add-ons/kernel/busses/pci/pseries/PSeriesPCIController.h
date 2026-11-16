/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _PSERIES_PCI_CONTROLLER_H_
#define _PSERIES_PCI_CONTROLLER_H_


#include <arch/generic/msi.h>
#include <bus/FDT.h>
#include <bus/PCI.h>

#include <util/Vector.h>


#define PSERIES_PCI_DRIVER_MODULE_NAME "busses/pci/pseries/driver_v1"


// The PCI host bridge of a logical partition. Its configuration space is not
// accessible directly, but only through RTAS, which identifies the bridge by
// its "bus unit ID". The same goes for message signalled interrupts: the
// firmware assigns the interrupt sources, and enters them into the device.
class PSeriesPCIController : public MSIInterface {
public:
	// A PCI-to-PCI bridge on the way from the root bus to a device, and the
	// bridges above it.
	struct bridge_path {
		uint8				bus;
		uint8				device;
		uint8				function;
		const bridge_path*	parent;
	};

								PSeriesPCIController(device_node* node);

	static	float				SupportsDevice(device_node* parent);
	static	status_t			RegisterDevice(device_node* parent);
	static	status_t			InitDriver(device_node* node,
									PSeriesPCIController*& _driver);
			void				UninitDriver();

			status_t			ReadConfig(uint8 bus, uint8 device,
									uint8 function, uint16 offset, uint8 size,
									uint32& _value);
			status_t			WriteConfig(uint8 bus, uint8 device,
									uint8 function, uint16 offset, uint8 size,
									uint32 value);
			status_t			GetMaxBusDevices(int32& _count);
			status_t			ReadIrq(uint8 bus, uint8 device,
									uint8 function, uint8 pin, uint8& _irq);
			status_t			WriteIrq(uint8 bus, uint8 device,
									uint8 function, uint8 pin, uint8 irq);
			status_t			GetRange(uint32 index,
									pci_resource_range* _range);
			status_t			Finalize();

			status_t			AllocateMSIXVectors(uint8 bus, uint8 device,
									uint8 function, uint32 count,
									uint32& _startVector);
			void				FreeMSIXVectors(uint8 bus, uint8 device,
									uint8 function, uint32 count,
									uint32 startVector);
			status_t			AllocateMSIVectors(uint8 bus, uint8 device,
									uint8 function, uint32 count,
									uint32& _startVector);
			void				FreeMSIVectors(uint8 bus, uint8 device,
									uint8 function, uint32 count,
									uint32 startVector);

	// MSIInterface
	virtual	status_t			AllocateVectors(uint32 count,
									uint32& startVector, uint64& address,
									uint32& data);
	virtual	void				FreeVectors(uint32 count, uint32 startVector);

private:
			status_t			_ReadResourceInfo();
			void				_RouteInterrupt(
									fdt_device_module_info* fdtModule,
									struct fdt_interrupt_map* interruptMap,
									uint8 bus, uint8 device, uint8 function,
									const bridge_path* bridge);
			void				_RouteBus(fdt_device_module_info* fdtModule,
									struct fdt_interrupt_map* interruptMap,
									uint8 bus, const bridge_path* bridge);
			status_t			_ChangeMSI(uint8 bus, uint8 device,
									uint8 function, uint32 type, uint32 count);
			status_t			_AllocateVectors(uint8 bus, uint8 device,
									uint8 function, uint32 type, uint32 count,
									uint32& _startVector);
			void				_FreeVectors(uint8 bus, uint8 device,
									uint8 function, uint32 type, uint32 count,
									uint32 startVector);

private:
			device_node*		fNode;
			uint64				fUnitID;
			int32				fReadConfigToken;
			int32				fWriteConfigToken;
			int32				fChangeMSIToken;
			int32				fQuerySourceToken;
			Vector<pci_resource_range> fResourceRanges;
};


extern device_manager_info* gDeviceManager;
extern pci_module_info* gPCI;


#endif	// _PSERIES_PCI_CONTROLLER_H_
