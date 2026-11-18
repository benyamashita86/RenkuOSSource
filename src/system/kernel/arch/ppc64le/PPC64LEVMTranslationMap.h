/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef _PPC64LE_VM_TRANSLATION_MAP_H_
#define _PPC64LE_VM_TRANSLATION_MAP_H_


#include <vm/VMTranslationMap.h>


enum {
	PAGE_INVALIDATE_CACHE_SIZE = 64
};


struct PPC64LEVMTranslationMap : public VMTranslationMap {
								PPC64LEVMTranslationMap(bool kernel,
									phys_addr_t root = 0);
	virtual						~PPC64LEVMTranslationMap();

			status_t			Init();

	virtual	bool				Lock();
	virtual	void				Unlock();

	virtual	addr_t				MappedSize() const;
	virtual	size_t				MaxPagesNeededToMap(addr_t start,
									addr_t end) const;

	virtual	status_t			Map(addr_t virtualAddress,
									phys_addr_t physicalAddress,
									uint32 attributes, uint32 memoryType,
									vm_page_reservation* reservation);
	virtual	status_t			Unmap(addr_t start, addr_t end);

	virtual	status_t			UnmapPage(VMArea* area, addr_t address,
									bool updatePageQueue,
									bool deletingAddressSpace, uint32* _flags);
	virtual	void				UnmapPages(VMArea* area, addr_t base,
									size_t size, bool updatePageQueue,
									bool deletingAddressSpace);

	virtual	status_t			Query(addr_t virtualAddress,
									phys_addr_t* _physicalAddress,
									uint32* _flags);
	virtual	status_t			QueryInterrupt(addr_t virtualAddress,
									phys_addr_t* _physicalAddress,
									uint32* _flags);

	virtual	status_t			Protect(addr_t base, addr_t top,
									uint32 attributes, uint32 memoryType);

	virtual	status_t			ClearFlags(addr_t virtualAddress,
									uint32 flags);

	virtual	bool				ClearAccessedAndModified(
									VMArea* area, addr_t address,
									bool unmapIfUnaccessed,
									bool& _modified);

	virtual	void				Flush();

			bool				SetAccessedFlags(addr_t virtualAddress,
									bool isWrite, bool isExecute, bool isUser);

	inline	phys_addr_t			Root() const	{ return fRoot; }
	inline	uint32				PID() const		{ return fPID; }

private:
			uint64*				_LookupEntry(addr_t virtualAddress,
									bool allocate,
									vm_page_reservation* reservation);
			uint64*				_FindEntry(addr_t virtualAddress,
									addr_t& _next);
			void				_FreeTable(phys_addr_t table, int32 level,
									vm_page_reservation* reservation);
	inline	void				_InvalidatePage(addr_t address);

			bool				fIsKernel;
			phys_addr_t			fRoot;
			uint32				fPID;
			int					fInvalidPagesCount;
			addr_t				fInvalidPages[PAGE_INVALIDATE_CACHE_SIZE];
};


void
PPC64LEVMTranslationMap::_InvalidatePage(addr_t address)
{
	if (fInvalidPagesCount < PAGE_INVALIDATE_CACHE_SIZE)
		fInvalidPages[fInvalidPagesCount] = address;
	fInvalidPagesCount++;
}


struct PPC64LEVMPhysicalPageMapper : public VMPhysicalPageMapper {
	virtual	status_t			GetPage(phys_addr_t physicalAddress,
									addr_t* _virtualAddress,
									void** _handle);
	virtual	status_t			PutPage(addr_t virtualAddress,
									void* handle);

	virtual	status_t			GetPageCurrentCPU(
									phys_addr_t physicalAddress,
									addr_t* _virtualAddress,
									void** _handle);
	virtual	status_t			PutPageCurrentCPU(addr_t virtualAddress,
									void* _handle);

	virtual	status_t			GetPageDebug(phys_addr_t physicalAddress,
									addr_t* _virtualAddress,
									void** _handle);
	virtual	status_t			PutPageDebug(addr_t virtualAddress,
									void* handle);

	virtual	status_t			MemsetPhysical(phys_addr_t address, int value,
									phys_size_t length);
	virtual	status_t			MemcpyFromPhysical(void* to, phys_addr_t from,
									size_t length, bool user);
	virtual	status_t			MemcpyToPhysical(phys_addr_t to,
									const void* from, size_t length,
									bool user);
	virtual	void				MemcpyPhysicalPage(phys_addr_t to,
									phys_addr_t from);
};


// the process table, and the allocation of the PIDs that index it
void ppc64le_process_table_init(phys_addr_t table, size_t size);


#endif	// _PPC64LE_VM_TRANSLATION_MAP_H_
