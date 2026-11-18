/*
 * Copyright 2026, Haiku, Inc. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


#include "PPC64LEVMTranslationMap.h"

#include <string.h>

#include <kernel.h>

#include <arch_mmu.h>
#include <arch/vm_translation_map.h>
#include <slab/Slab.h>
#include <thread.h>
#include <util/AutoLock.h>
#include <util/ThreadAutoLock.h>
#include <vm/vm_page.h>
#include <vm/vm_priv.h>
#include <vm/VMAddressSpace.h>
#include <vm/VMCache.h>


//#define TRACE_TRANSLATION_MAP
#ifdef TRACE_TRANSLATION_MAP
#	define TRACE(x...) dprintf(x)
#else
#	define TRACE(x...) ;
#endif


// number of pages the root of a tree takes
static const uint32 kRootPages
	= RADIX_ROOT_ENTRIES * sizeof(uint64) / B_PAGE_SIZE;

// we don't hand out more PIDs than this, however large the process table is
static const uint32 kMaxPIDs = 4096;


static radix_process_table_entry* sProcessTable;
static uint32 sPIDCount;
static spinlock sPIDLock = B_SPINLOCK_INITIALIZER;
static uint8 sPIDInUse[kMaxPIDs / 8];


//	#pragma mark - page table entries


// The entries are stored big endian, and the processor sets the referenced
// and changed bits in them on its own, so they are only ever accessed
// atomically. Bitwise operations work on the swapped value just as well.


static inline uint64
entry_load(uint64* entry)
{
	return __builtin_bswap64(__atomic_load_n(entry, __ATOMIC_SEQ_CST));
}


static inline void
entry_store(uint64* entry, uint64 value)
{
	__atomic_store_n(entry, __builtin_bswap64(value), __ATOMIC_SEQ_CST);
}


static inline uint64
entry_exchange(uint64* entry, uint64 value)
{
	return __builtin_bswap64(__atomic_exchange_n(entry,
		__builtin_bswap64(value), __ATOMIC_SEQ_CST));
}


static inline bool
entry_compare_exchange(uint64* entry, uint64& expected, uint64 value)
{
	uint64 swappedExpected = __builtin_bswap64(expected);
	if (__atomic_compare_exchange_n(entry, &swappedExpected,
			__builtin_bswap64(value), false, __ATOMIC_SEQ_CST,
			__ATOMIC_SEQ_CST)) {
		return true;
	}

	expected = __builtin_bswap64(swappedExpected);
	return false;
}


static inline uint64
entry_clear_bits(uint64* entry, uint64 bits)
{
	return __builtin_bswap64(__atomic_fetch_and(entry,
		~__builtin_bswap64(bits), __ATOMIC_SEQ_CST));
}


static uint64
protection_to_entry_flags(uint32 attributes)
{
	uint64 flags = 0;

	if ((attributes & B_USER_PROTECTION) != 0) {
		if ((attributes & B_READ_AREA) != 0)
			flags |= RADIX_PTE_READ;
		if ((attributes & B_WRITE_AREA) != 0)
			flags |= RADIX_PTE_READ | RADIX_PTE_WRITE;
		if ((attributes & B_EXECUTE_AREA) != 0)
			flags |= RADIX_PTE_EXECUTE;
	} else {
		// Kernel mappings are entered as referenced, and as changed if they
		// can be written to. Setting those bits takes a storage exception,
		// and the exception entry code must not cause one itself when it
		// touches the kernel stack.
		flags |= RADIX_PTE_PRIVILEGED | RADIX_PTE_REFERENCED;
		if ((attributes & B_KERNEL_READ_AREA) != 0)
			flags |= RADIX_PTE_READ;
		if ((attributes & B_KERNEL_WRITE_AREA) != 0)
			flags |= RADIX_PTE_READ | RADIX_PTE_WRITE | RADIX_PTE_CHANGED;
		if ((attributes & B_KERNEL_EXECUTE_AREA) != 0)
			flags |= RADIX_PTE_EXECUTE;
	}

	return flags;
}


static uint32
entry_flags_to_protection(uint64 entry)
{
	uint32 flags = 0;

	if ((entry & RADIX_PTE_VALID) != 0)
		flags |= PAGE_PRESENT;
	if ((entry & RADIX_PTE_REFERENCED) != 0)
		flags |= PAGE_ACCESSED;
	if ((entry & RADIX_PTE_CHANGED) != 0)
		flags |= PAGE_MODIFIED;

	if ((entry & RADIX_PTE_PRIVILEGED) != 0) {
		if ((entry & RADIX_PTE_READ) != 0)
			flags |= B_KERNEL_READ_AREA;
		if ((entry & RADIX_PTE_WRITE) != 0)
			flags |= B_KERNEL_WRITE_AREA;
		if ((entry & RADIX_PTE_EXECUTE) != 0)
			flags |= B_KERNEL_EXECUTE_AREA;
	} else {
		if ((entry & RADIX_PTE_READ) != 0)
			flags |= B_READ_AREA | B_KERNEL_READ_AREA;
		if ((entry & RADIX_PTE_WRITE) != 0)
			flags |= B_WRITE_AREA | B_KERNEL_WRITE_AREA;
		if ((entry & RADIX_PTE_EXECUTE) != 0)
			flags |= B_EXECUTE_AREA;
	}

	return flags;
}


//	#pragma mark - process table


void
ppc64le_process_table_init(phys_addr_t table, size_t size)
{
	sProcessTable = (radix_process_table_entry*)VirtFromPhys(table);
	sPIDCount = size / RADIX_PROCESS_TABLE_ENTRY_SIZE;
	if (sPIDCount > kMaxPIDs)
		sPIDCount = kMaxPIDs;

	// PID 0 is the kernel's
	sPIDInUse[0] |= 1;
}


static int32
allocate_pid()
{
	InterruptsSpinLocker locker(sPIDLock);

	for (uint32 pid = 1; pid < sPIDCount; pid++) {
		if ((sPIDInUse[pid / 8] & (1 << (pid % 8))) == 0) {
			sPIDInUse[pid / 8] |= 1 << (pid % 8);
			return pid;
		}
	}

	return -1;
}


static void
free_pid(uint32 pid)
{
	InterruptsSpinLocker locker(sPIDLock);
	sPIDInUse[pid / 8] &= ~(1 << (pid % 8));
}


//	#pragma mark - PPC64LEVMTranslationMap


PPC64LEVMTranslationMap::PPC64LEVMTranslationMap(bool kernel,
	phys_addr_t root)
	:
	fIsKernel(kernel),
	fRoot(root),
	fPID(0),
	fInvalidPagesCount(0)
{
}


PPC64LEVMTranslationMap::~PPC64LEVMTranslationMap()
{
	ASSERT_ALWAYS(!fIsKernel);

	if (fRoot == 0)
		return;

	// Nobody is using the address space anymore. Take it out of the process
	// table before its tree is freed.
	if (fPID != 0) {
		radix_entry_set(&sProcessTable[fPID].tree, 0);
		radix_invalidate_address_space(fPID);
	}

	vm_page_reservation reservation = {};
	_FreeTable(fRoot, 0, &reservation);
	vm_page_unreserve_pages(&reservation);

	if (fPID != 0)
		free_pid(fPID);
}


/*!	Allocates the root of the tree and the PID of a userland address space.
	The kernel has got both from the boot loader.
*/
status_t
PPC64LEVMTranslationMap::Init()
{
	if (fIsKernel)
		return B_OK;

	int32 pid = allocate_pid();
	if (pid < 0)
		return B_NO_MORE_TEAMS;

	// The root is larger than a page, and has to be aligned to its size.
	physical_address_restrictions restrictions = {};
	restrictions.alignment = kRootPages * B_PAGE_SIZE;
	vm_page* page = vm_page_allocate_page_run(
		PAGE_STATE_WIRED | VM_PAGE_ALLOC_CLEAR, kRootPages, &restrictions,
		VM_PRIORITY_SYSTEM);
	if (page == NULL) {
		free_pid(pid);
		return B_NO_MEMORY;
	}

	for (uint32 i = 0; i < kRootPages; i++)
		DEBUG_PAGE_ACCESS_END(&page[i]);

	fRoot = (phys_addr_t)page->physical_page_number * B_PAGE_SIZE;
	fPID = pid;

	radix_entry_set(&sProcessTable[fPID].tree,
		RADIX_PRTE_TREE_SIZE | fRoot | RADIX_ROOT_INDEX_BITS);

	return B_OK;
}


void
PPC64LEVMTranslationMap::_FreeTable(phys_addr_t table, int32 level,
	vm_page_reservation* reservation)
{
	if (level < RADIX_LEVELS - 1) {
		uint64* entries = (uint64*)VirtFromPhys(table);
		uint32 count = level == 0 ? RADIX_ROOT_ENTRIES : RADIX_ENTRIES;
		for (uint32 i = 0; i < count; i++) {
			uint64 entry = entry_load(&entries[i]);
			if ((entry & RADIX_PTE_VALID) != 0
				&& (entry & RADIX_PTE_LEAF) == 0) {
				_FreeTable(entry & RADIX_PTE_ADDRESS_MASK, level + 1,
					reservation);
			}
		}
	}

	uint32 pageCount = level == 0 ? kRootPages : 1;
	for (uint32 i = 0; i < pageCount; i++) {
		vm_page* page = vm_lookup_page(table / B_PAGE_SIZE + i);
		DEBUG_PAGE_ACCESS_START(page);
		vm_page_free_etc(NULL, page, reservation);
	}
}


/*!	Returns the entry for the given address in the lowest level of the tree.
	If \a allocate is \c true, the tables on the way are created as needed.
*/
uint64*
PPC64LEVMTranslationMap::_LookupEntry(addr_t virtualAddress, bool allocate,
	vm_page_reservation* reservation)
{
	if (fRoot == 0)
		return NULL;

	uint64* table = (uint64*)VirtFromPhys(fRoot);

	for (int32 level = 0; level < RADIX_LEVELS - 1; level++) {
		uint64* entry = &table[radix_index(virtualAddress, level)];
		uint64 value = entry_load(entry);

		if ((value & RADIX_PTE_VALID) == 0) {
			if (!allocate)
				return NULL;

			vm_page* page = vm_page_allocate_page(reservation,
				PAGE_STATE_WIRED | VM_PAGE_ALLOC_CLEAR);
			if (page == NULL)
				return NULL;
			DEBUG_PAGE_ACCESS_END(page);

			value = RADIX_PTE_VALID
				| ((phys_addr_t)page->physical_page_number * B_PAGE_SIZE)
				| RADIX_INDEX_BITS;
			entry_store(entry, value);
		} else if ((value & RADIX_PTE_LEAF) != 0) {
			// a large page, as used for the physical memory mapping
			return NULL;
		}

		table = (uint64*)VirtFromPhys(value & RADIX_PTE_ADDRESS_MASK);
	}

	return &table[radix_index(virtualAddress, RADIX_LEVELS - 1)];
}


/*!	Returns the entry for the given address in the lowest level of the tree,
	like _LookupEntry() when it does not allocate. \a _next is set to where
	someone going through a range of addresses is to continue: the next
	page, or what follows the range a missing table would have covered.
*/
uint64*
PPC64LEVMTranslationMap::_FindEntry(addr_t virtualAddress, addr_t& _next)
{
	_next = virtualAddress + B_PAGE_SIZE;

	if (fRoot == 0)
		return NULL;

	uint64* table = (uint64*)VirtFromPhys(fRoot);

	for (int32 level = 0; level < RADIX_LEVELS - 1; level++) {
		uint64 value = entry_load(&table[radix_index(virtualAddress, level)]);

		if ((value & RADIX_PTE_VALID) == 0 || (value & RADIX_PTE_LEAF) != 0) {
			// no table: nothing of what it would cover is mapped
			int32 shift = level == 0 ? RADIX_ROOT_SHIFT
				: RADIX_LEVEL2_SHIFT - (level - 1) * RADIX_INDEX_BITS;
			_next = (virtualAddress | (((addr_t)1 << shift) - 1)) + 1;
			return NULL;
		}

		table = (uint64*)VirtFromPhys(value & RADIX_PTE_ADDRESS_MASK);
	}

	return &table[radix_index(virtualAddress, RADIX_LEVELS - 1)];
}


bool
PPC64LEVMTranslationMap::Lock()
{
	recursive_lock_lock(&fLock);
	return true;
}


void
PPC64LEVMTranslationMap::Unlock()
{
	if (recursive_lock_get_recursion(&fLock) == 1) {
		// we're about to release it for the last time
		Flush();
	}

	recursive_lock_unlock(&fLock);
}


addr_t
PPC64LEVMTranslationMap::MappedSize() const
{
	return fMapCount;
}


size_t
PPC64LEVMTranslationMap::MaxPagesNeededToMap(addr_t start, addr_t end) const
{
	// one table for each of the three levels below the root
	const uint64 level3Range = (uint64)B_PAGE_SIZE * RADIX_ENTRIES;
	const uint64 level2Range = level3Range * RADIX_ENTRIES;
	const uint64 level1Range = level2Range * RADIX_ENTRIES;

	if (start == 0) {
		// the worst case position for a range of that size
		start = level1Range - B_PAGE_SIZE;
		end += start;
	}

	return (end / level1Range + 1 - start / level1Range)
		+ (end / level2Range + 1 - start / level2Range)
		+ (end / level3Range + 1 - start / level3Range);
}


status_t
PPC64LEVMTranslationMap::Map(addr_t virtualAddress,
	phys_addr_t physicalAddress, uint32 attributes, uint32 memoryType,
	vm_page_reservation* reservation)
{
	TRACE("PPC64LEVMTranslationMap::Map(%#" B_PRIxADDR ", %#" B_PRIxPHYSADDR
		")\n", virtualAddress, physicalAddress);

	ThreadCPUPinner pinner(thread_get_current_thread());

	uint64* entry = _LookupEntry(virtualAddress, true, reservation);
	if (entry == NULL)
		panic("can't allocate page table");

	uint64 oldEntry = entry_exchange(entry, RADIX_PTE_VALID | RADIX_PTE_LEAF
		| physicalAddress | protection_to_entry_flags(attributes));

	// Normally the entry was not valid before, and those are not cached by
	// the TLB. If it was, the old translation has to go.
	if ((oldEntry & RADIX_PTE_VALID) != 0)
		_InvalidatePage(virtualAddress);
	else
		fMapCount++;

	return B_OK;
}


status_t
PPC64LEVMTranslationMap::Unmap(addr_t start, addr_t end)
{
	TRACE("PPC64LEVMTranslationMap::Unmap(%#" B_PRIxADDR ", %#" B_PRIxADDR
		")\n", start, end);

	ThreadCPUPinner pinner(thread_get_current_thread());

	addr_t next;
	for (addr_t page = start; page < end && page >= start; page = next) {
		uint64* entry = _FindEntry(page, next);
		if (entry == NULL)
			continue;

		uint64 oldEntry = entry_exchange(entry, 0);
		if ((oldEntry & RADIX_PTE_VALID) == 0)
			continue;

		fMapCount--;
		if ((oldEntry & RADIX_PTE_REFERENCED) != 0)
			_InvalidatePage(page);
	}

	return B_OK;
}


status_t
PPC64LEVMTranslationMap::UnmapPage(VMArea* area, addr_t address,
	bool updatePageQueue, bool deletingAddressSpace, uint32* _flags)
{
	ASSERT(address % B_PAGE_SIZE == 0);
	ASSERT(_flags == NULL || !updatePageQueue);

	ThreadCPUPinner pinner(thread_get_current_thread());

	uint64* entry = _LookupEntry(address, false, NULL);
	if (entry == NULL || (entry_load(entry) & RADIX_PTE_VALID) == 0)
		return B_ENTRY_NOT_FOUND;

	RecursiveLocker locker(fLock);

	uint64 oldEntry = entry_exchange(entry, 0);
	fMapCount--;

	pinner.Unlock();

	bool accessed = (oldEntry & RADIX_PTE_REFERENCED) != 0;
	bool modified = (oldEntry & RADIX_PTE_CHANGED) != 0;

	if (accessed) {
		if (!deletingAddressSpace)
			_InvalidatePage(address);

		if (_flags == NULL)
			Flush();
	}

	if (_flags == NULL) {
		locker.Detach();
			// PageUnmapped() will unlock for us

		PageUnmapped(area, (oldEntry & RADIX_PTE_ADDRESS_MASK) / B_PAGE_SIZE,
			accessed, modified, updatePageQueue);
	} else {
		uint32 flags = PAGE_PRESENT;
		if (accessed)
			flags |= PAGE_ACCESSED;
		if (modified)
			flags |= PAGE_MODIFIED;
		*_flags = flags;
	}

	return B_OK;
}


void
PPC64LEVMTranslationMap::UnmapPages(VMArea* area, addr_t base, size_t size,
	bool updatePageQueue, bool deletingAddressSpace)
{
	if (size == 0)
		return;

	addr_t end = base + size - 1;

	VMAreaMappings queue;

	RecursiveLocker locker(fLock);
	ThreadCPUPinner pinner(thread_get_current_thread());

	addr_t next;
	for (addr_t start = base; start < end && start >= base; start = next) {
		uint64* entry = _FindEntry(start, next);
		if (entry == NULL)
			continue;

		uint64 oldEntry = entry_exchange(entry, 0);
		if ((oldEntry & RADIX_PTE_VALID) == 0)
			continue;

		fMapCount--;

		bool accessed = (oldEntry & RADIX_PTE_REFERENCED) != 0;
		if (accessed && !deletingAddressSpace)
			_InvalidatePage(start);

		if (area->cache_type != CACHE_TYPE_DEVICE) {
			PageUnmapped(area,
				(oldEntry & RADIX_PTE_ADDRESS_MASK) / B_PAGE_SIZE, accessed,
				(oldEntry & RADIX_PTE_CHANGED) != 0, updatePageQueue, &queue);
		}
	}

	// flush explicitly, since we directly use the lock
	Flush();

	// A page that was written to between the entry being read and the flush
	// loses its changed flag here, as in UnmapPage(). That does no harm: the
	// callers unmap the range for good, when an area is resized or cut, and
	// the pages are about to be freed.

	locker.Unlock();

	// free removed mappings
	bool isKernelSpace = area->address_space == VMAddressSpace::Kernel();
	uint32 freeFlags = CACHE_DONT_WAIT_FOR_MEMORY
		| (isKernelSpace ? CACHE_DONT_LOCK_KERNEL_SPACE : 0);

	while (true) {
		vm_page_mapping* mapping = queue.RemoveHead();
		if (mapping == NULL)
			break;

		vm_free_page_mapping(mapping->page->physical_page_number, mapping,
			freeFlags);
	}
}


status_t
PPC64LEVMTranslationMap::Query(addr_t virtualAddress,
	phys_addr_t* _physicalAddress, uint32* _flags)
{
	*_flags = 0;
	*_physicalAddress = 0;

	ThreadCPUPinner pinner(thread_get_current_thread());

	uint64* entry = _LookupEntry(virtualAddress, false, NULL);
	if (entry == NULL)
		return B_OK;

	uint64 value = entry_load(entry);
	if ((value & RADIX_PTE_VALID) == 0)
		return B_OK;

	*_physicalAddress = value & RADIX_PTE_ADDRESS_MASK;
	*_flags = entry_flags_to_protection(value);
	return B_OK;
}


status_t
PPC64LEVMTranslationMap::QueryInterrupt(addr_t virtualAddress,
	phys_addr_t* _physicalAddress, uint32* _flags)
{
	return Query(virtualAddress, _physicalAddress, _flags);
}


status_t
PPC64LEVMTranslationMap::Protect(addr_t base, addr_t top, uint32 attributes,
	uint32 memoryType)
{
	TRACE("PPC64LEVMTranslationMap::Protect(%#" B_PRIxADDR ", %#" B_PRIxADDR
		")\n", base, top);

	ThreadCPUPinner pinner(thread_get_current_thread());

	const uint64 protectionMask = RADIX_PTE_PRIVILEGED | RADIX_PTE_READ
		| RADIX_PTE_WRITE | RADIX_PTE_EXECUTE;
	uint64 newFlags = protection_to_entry_flags(attributes);

	addr_t next;
	for (addr_t page = base; page < top && page >= base; page = next) {
		uint64* entry = _FindEntry(page, next);
		if (entry == NULL)
			continue;

		uint64 oldEntry = entry_load(entry);
		while (true) {
			if ((oldEntry & RADIX_PTE_VALID) == 0)
				break;

			if (entry_compare_exchange(entry, oldEntry,
					(oldEntry & ~protectionMask) | newFlags)) {
				break;
			}
		}

		if ((oldEntry & RADIX_PTE_VALID) != 0
			&& (oldEntry & RADIX_PTE_REFERENCED) != 0) {
			_InvalidatePage(page);
		}
	}

	return B_OK;
}


status_t
PPC64LEVMTranslationMap::ClearFlags(addr_t virtualAddress, uint32 flags)
{
	ThreadCPUPinner pinner(thread_get_current_thread());

	uint64* entry = _LookupEntry(virtualAddress, false, NULL);
	if (entry == NULL || (entry_load(entry) & RADIX_PTE_VALID) == 0)
		return B_OK;

	// kernel mappings keep their bits, see protection_to_entry_flags()
	if ((entry_load(entry) & RADIX_PTE_PRIVILEGED) != 0)
		return B_OK;

	uint64 bits = 0;
	if ((flags & PAGE_ACCESSED) != 0)
		bits |= RADIX_PTE_REFERENCED;
	if ((flags & PAGE_MODIFIED) != 0)
		bits |= RADIX_PTE_CHANGED;

	if ((entry_clear_bits(entry, bits) & bits) != 0)
		_InvalidatePage(virtualAddress);

	return B_OK;
}


bool
PPC64LEVMTranslationMap::ClearAccessedAndModified(VMArea* area,
	addr_t address, bool unmapIfUnaccessed, bool& _modified)
{
	RecursiveLocker locker(fLock);
	ThreadCPUPinner pinner(thread_get_current_thread());

	uint64* entry = _LookupEntry(address, false, NULL);
	if (entry == NULL)
		return false;

	const uint64 bits = RADIX_PTE_REFERENCED | RADIX_PTE_CHANGED;

	uint64 oldEntry = entry_load(entry);
	if ((oldEntry & RADIX_PTE_VALID) != 0
		&& (oldEntry & RADIX_PTE_PRIVILEGED) != 0) {
		// Kernel mappings keep their bits, see protection_to_entry_flags().
		// They always count as accessed.
		_modified = (oldEntry & RADIX_PTE_CHANGED) != 0;
		return true;
	}

	if (unmapIfUnaccessed) {
		while (true) {
			if ((oldEntry & RADIX_PTE_VALID) == 0)
				return false;

			if ((oldEntry & RADIX_PTE_REFERENCED) != 0) {
				oldEntry = entry_clear_bits(entry, bits);
				break;
			}

			if (entry_compare_exchange(entry, oldEntry, 0))
				break;
		}
	} else {
		oldEntry = entry_clear_bits(entry, bits);
		if ((oldEntry & RADIX_PTE_VALID) == 0)
			return false;
	}

	pinner.Unlock();

	_modified = (oldEntry & RADIX_PTE_CHANGED) != 0;

	if ((oldEntry & RADIX_PTE_REFERENCED) != 0) {
		_InvalidatePage(address);
		Flush();
		return true;
	}

	if (!unmapIfUnaccessed)
		return false;

	fMapCount--;

	locker.Detach();
		// UnaccessedPageUnmapped() will unlock for us

	UnaccessedPageUnmapped(area,
		(oldEntry & RADIX_PTE_ADDRESS_MASK) / B_PAGE_SIZE);
	return false;
}


/*!	The processor does not set the referenced and changed bits on its own
	here, but raises a storage exception when an access needs one of them. If
	the page is mapped and the access is allowed, this sets them and returns
	\c true; the faulting instruction can simply be restarted then.
	Called by the exception handler, with interrupts disabled.
*/
bool
PPC64LEVMTranslationMap::SetAccessedFlags(addr_t virtualAddress, bool isWrite,
	bool isExecute, bool isUser)
{
	uint64* entry = _LookupEntry(virtualAddress, false, NULL);
	if (entry == NULL)
		return false;

	uint64 bits = RADIX_PTE_REFERENCED;
	if (isWrite)
		bits |= RADIX_PTE_CHANGED;

	uint64 oldEntry = entry_load(entry);
	while (true) {
		if ((oldEntry & RADIX_PTE_VALID) == 0)
			return false;
		if (isUser && (oldEntry & RADIX_PTE_PRIVILEGED) != 0)
			return false;
		if (isWrite && (oldEntry & RADIX_PTE_WRITE) == 0)
			return false;
		if (isExecute && (oldEntry & RADIX_PTE_EXECUTE) == 0)
			return false;
		if (!isWrite && !isExecute && (oldEntry & RADIX_PTE_READ) == 0)
			return false;

		if ((oldEntry & bits) == bits) {
			// Nothing to add, so the exception has another reason. Unless
			// another CPU has just been faster.
			return false;
		}

		if (entry_compare_exchange(entry, oldEntry, oldEntry | bits))
			break;
	}

	radix_invalidate_page(virtualAddress, fPID);
	return true;
}


void
PPC64LEVMTranslationMap::Flush()
{
	if (fInvalidPagesCount <= 0)
		return;

	// tlbie takes effect on all CPUs, there is no need to tell the others.
	if (fInvalidPagesCount > PAGE_INVALIDATE_CACHE_SIZE) {
		radix_invalidate_address_space(fPID);
	} else {
		for (int32 i = 0; i < fInvalidPagesCount; i++)
			radix_invalidate_page(fInvalidPages[i], fPID);
	}

	fInvalidPagesCount = 0;
}


//	#pragma mark - PPC64LEVMPhysicalPageMapper


// All physical memory is permanently mapped, so there is nothing to do but
// to compute the address.


status_t
PPC64LEVMPhysicalPageMapper::GetPage(phys_addr_t physicalAddress,
	addr_t* _virtualAddress, void** _handle)
{
	*_virtualAddress = (addr_t)VirtFromPhys(physicalAddress);
	*_handle = (void*)1;
	return B_OK;
}


status_t
PPC64LEVMPhysicalPageMapper::PutPage(addr_t virtualAddress, void* handle)
{
	return B_OK;
}


status_t
PPC64LEVMPhysicalPageMapper::GetPageCurrentCPU(phys_addr_t physicalAddress,
	addr_t* _virtualAddress, void** _handle)
{
	return GetPage(physicalAddress, _virtualAddress, _handle);
}


status_t
PPC64LEVMPhysicalPageMapper::PutPageCurrentCPU(addr_t virtualAddress,
	void* handle)
{
	return B_OK;
}


status_t
PPC64LEVMPhysicalPageMapper::GetPageDebug(phys_addr_t physicalAddress,
	addr_t* _virtualAddress, void** _handle)
{
	return GetPage(physicalAddress, _virtualAddress, _handle);
}


status_t
PPC64LEVMPhysicalPageMapper::PutPageDebug(addr_t virtualAddress, void* handle)
{
	return B_OK;
}


status_t
PPC64LEVMPhysicalPageMapper::MemsetPhysical(phys_addr_t address, int value,
	phys_size_t length)
{
	memset(VirtFromPhys(address), value, length);
	return B_OK;
}


status_t
PPC64LEVMPhysicalPageMapper::MemcpyFromPhysical(void* to, phys_addr_t from,
	size_t length, bool user)
{
	if (user)
		return user_memcpy(to, VirtFromPhys(from), length);

	memcpy(to, VirtFromPhys(from), length);
	return B_OK;
}


status_t
PPC64LEVMPhysicalPageMapper::MemcpyToPhysical(phys_addr_t to, const void* from,
	size_t length, bool user)
{
	if (user)
		return user_memcpy(VirtFromPhys(to), from, length);

	memcpy(VirtFromPhys(to), from, length);
	return B_OK;
}


void
PPC64LEVMPhysicalPageMapper::MemcpyPhysicalPage(phys_addr_t to,
	phys_addr_t from)
{
	memcpy(VirtFromPhys(to), VirtFromPhys(from), B_PAGE_SIZE);
}
