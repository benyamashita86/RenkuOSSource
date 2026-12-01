/*
 * Copyright 2024, Diego Roux, diegoroux04 at proton dot me
 * Copyright 2026, The RenkuOS authors.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */


//!	The virtio sound device (virtio 1.2, section 5.14), as QEMU's
// virtio-sound-pci provides it.
//
// The driver plays through the first output stream of the device.


#include <ByteOrder.h>
#include <KernelExport.h>
#include <device_manager.h>
#include <kernel.h>
#include <lock.h>
#include <util/AutoLock.h>

#include <hmulti_audio.h>
#include <virtio.h>

#include <new>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "virtio_sound_defs.h"


#define DRIVER_NAME		"virtio_sound"
#define VIRTIO_SOUND_DRIVER_MODULE_NAME \
	"drivers/audio/hmulti/virtio_sound/driver_v1"

//#define TRACE_VIRTIO_SOUND
#ifdef TRACE_VIRTIO_SOUND
#	define TRACE(x...)		dprintf(DRIVER_NAME ": " x)
#else
#	define TRACE(x...)		;
#endif
#define TRACE_ALWAYS(x...)	dprintf(DRIVER_NAME ": " x)

#define CONTROL_TIMEOUT					1000000
#define EVENT_BUFFERS					8

#define PLAYBACK_CHANNELS				2


// What the device reads and writes besides the frames, in one page.
struct virtio_sound_dma {
	uint8					request[64];
	uint8					response[3072];
	virtio_snd_event		events[EVENT_BUFFERS];
};


struct virtio_sound_driver {
	device_node*			node;
	::virtio_device			virtioDevice;
	virtio_device_interface* virtio;
	virtio_queue			queues[VIRTIO_SND_QUEUE_COUNT];
	bool					queuesReady;
	bool					interruptsReady;
	uint64					features;

	area_id					dmaArea;
	virtio_sound_dma*		dma;
	phys_addr_t				dmaPhysical;

	// Serializes the requests on the control queue.
	mutex					controlLock;
	sem_id					controlSem;
	bool					controlBroken;

	// The output stream and the B_FMT_* and B_SR_* flags it supports.
	uint32					streamID;
	uint32					formats;
	uint32					rates;

	int32					underruns;
};


static device_manager_info* sDeviceManager;

static const struct {
	uint8	virtio;
	uint32	multi;
} kFormats[] = {
	{ VIRTIO_SND_PCM_FMT_S16, B_FMT_16BIT },
	{ VIRTIO_SND_PCM_FMT_S32, B_FMT_32BIT },
	{ VIRTIO_SND_PCM_FMT_FLOAT, B_FMT_FLOAT },
};

static const struct {
	uint8	virtio;
	uint32	multi;
} kRates[] = {
	{ VIRTIO_SND_PCM_RATE_8000, B_SR_8000 },
	{ VIRTIO_SND_PCM_RATE_11025, B_SR_11025 },
	{ VIRTIO_SND_PCM_RATE_16000, B_SR_16000 },
	{ VIRTIO_SND_PCM_RATE_22050, B_SR_22050 },
	{ VIRTIO_SND_PCM_RATE_32000, B_SR_32000 },
	{ VIRTIO_SND_PCM_RATE_44100, B_SR_44100 },
	{ VIRTIO_SND_PCM_RATE_48000, B_SR_48000 },
	{ VIRTIO_SND_PCM_RATE_64000, B_SR_64000 },
	{ VIRTIO_SND_PCM_RATE_88200, B_SR_88200 },
	{ VIRTIO_SND_PCM_RATE_96000, B_SR_96000 },
	{ VIRTIO_SND_PCM_RATE_176400, B_SR_176400 },
	{ VIRTIO_SND_PCM_RATE_192000, B_SR_192000 },
	{ VIRTIO_SND_PCM_RATE_384000, B_SR_384000 },
};


static inline phys_addr_t
dma_address(virtio_sound_driver* driver, const void* address)
{
	return driver->dmaPhysical + ((addr_t)address - (addr_t)driver->dma);
}


//	#pragma mark - control queue


static void
control_done(void* driverCookie, void* cookie)
{
	virtio_sound_driver* driver = (virtio_sound_driver*)cookie;

	while (driver->virtio->queue_dequeue(
			driver->queues[VIRTIO_SND_QUEUE_CONTROL], NULL, NULL)) {
		release_sem_etc(driver->controlSem, 1, B_DO_NOT_RESCHEDULE);
	}
}


/*!	Sends a request on the control queue and waits for the answer. The
	response starts with a virtio_snd_hdr holding the status; \a response
	receives all of it.
*/
static status_t
send_control(virtio_sound_driver* driver, const void* request,
	size_t requestSize, void* response, size_t responseSize)
{
	virtio_sound_dma* dma = driver->dma;
	if (requestSize > sizeof(dma->request)
		|| responseSize < sizeof(virtio_snd_hdr)
		|| responseSize > sizeof(dma->response)) {
		return B_BAD_VALUE;
	}

	MutexLocker locker(driver->controlLock);
	if (driver->controlBroken)
		return B_IO_ERROR;

	uint32 code = B_LENDIAN_TO_HOST_INT32(
		((const virtio_snd_hdr*)request)->code);
	memcpy(dma->request, request, requestSize);
	memset(dma->response, 0, responseSize);

	physical_entry entries[2] = {
		{ dma_address(driver, dma->request), requestSize },
		{ dma_address(driver, dma->response), responseSize }
	};
	status_t status = driver->virtio->queue_request_v(
		driver->queues[VIRTIO_SND_QUEUE_CONTROL], entries, 1, 1, NULL);
	if (status != B_OK)
		return status;

	status = acquire_sem_etc(driver->controlSem, 1, B_RELATIVE_TIMEOUT,
		CONTROL_TIMEOUT);
	if (status != B_OK) {
		// The device still owns the request and may write into it later.
		TRACE_ALWAYS("request %#" B_PRIx32 " not answered, giving up on the "
			"device\n", code);
		driver->controlBroken = true;
		return B_IO_ERROR;
	}

	memcpy(response, dma->response, responseSize);

	uint32 result = B_LENDIAN_TO_HOST_INT32(
		((virtio_snd_hdr*)response)->code);
	if (result != VIRTIO_SND_S_OK) {
		TRACE_ALWAYS("request %#" B_PRIx32 " failed: %#" B_PRIx32 "\n", code,
			result);
		return result == VIRTIO_SND_S_NOT_SUPP ? B_NOT_SUPPORTED : B_IO_ERROR;
	}
	return B_OK;
}


/*!	Picks the first output stream that can play stereo in a format and at a
	rate the media kit knows.
*/
static status_t
find_output_stream(virtio_sound_driver* driver, uint32 streamCount)
{
	const uint32 maxCount = (sizeof(driver->dma->response)
		- sizeof(virtio_snd_hdr)) / sizeof(virtio_snd_pcm_info);
	uint8 response[sizeof(driver->dma->response)];

	for (uint32 start = 0; start < streamCount; start += maxCount) {
		uint32 count = min_c(streamCount - start, maxCount);

		virtio_snd_query_info request;
		request.hdr.code = B_HOST_TO_LENDIAN_INT32(VIRTIO_SND_R_PCM_INFO);
		request.start_id = B_HOST_TO_LENDIAN_INT32(start);
		request.count = B_HOST_TO_LENDIAN_INT32(count);
		request.size = B_HOST_TO_LENDIAN_INT32(sizeof(virtio_snd_pcm_info));

		status_t status = send_control(driver, &request, sizeof(request),
			response, sizeof(virtio_snd_hdr)
				+ count * sizeof(virtio_snd_pcm_info));
		if (status != B_OK)
			return status;

		const virtio_snd_pcm_info* infos = (const virtio_snd_pcm_info*)
			(response + sizeof(virtio_snd_hdr));
		for (uint32 i = 0; i < count; i++) {
			const virtio_snd_pcm_info& info = infos[i];
			uint64 formats = B_LENDIAN_TO_HOST_INT64(info.formats);
			uint64 rates = B_LENDIAN_TO_HOST_INT64(info.rates);
			TRACE_ALWAYS("stream %" B_PRIu32 ": %s, %u to %u channels, "
				"formats %#" B_PRIx64 ", rates %#" B_PRIx64 "\n", start + i,
				info.direction == VIRTIO_SND_D_OUTPUT ? "output" : "input",
				info.channels_min, info.channels_max, formats, rates);

			if (info.direction != VIRTIO_SND_D_OUTPUT
				|| info.channels_min > PLAYBACK_CHANNELS
				|| info.channels_max < PLAYBACK_CHANNELS) {
				continue;
			}

			uint32 multiFormats = 0;
			for (size_t j = 0; j < B_COUNT_OF(kFormats); j++) {
				if ((formats & (1ULL << kFormats[j].virtio)) != 0)
					multiFormats |= kFormats[j].multi;
			}
			// The media add-on picks the highest rate; above 48 kHz a
			// virtual device only costs time.
			uint32 multiRates = 0;
			for (size_t j = 0; j < B_COUNT_OF(kRates); j++) {
				if ((rates & (1ULL << kRates[j].virtio)) != 0
					&& kRates[j].multi <= B_SR_48000) {
					multiRates |= kRates[j].multi;
				}
			}
			if (multiFormats == 0 || multiRates == 0)
				continue;

			driver->streamID = start + i;
			driver->formats = multiFormats;
			driver->rates = multiRates;
			return B_OK;
		}
	}

	return B_ENTRY_NOT_FOUND;
}


//	#pragma mark - event queue


static void
queue_event_buffer(virtio_sound_driver* driver, virtio_snd_event* event)
{
	physical_entry entry = { dma_address(driver, event), sizeof(*event) };
	driver->virtio->queue_request(driver->queues[VIRTIO_SND_QUEUE_EVENT],
		NULL, &entry, event);
}


static void
event_received(void* driverCookie, void* cookie)
{
	virtio_sound_driver* driver = (virtio_sound_driver*)cookie;

	void* request;
	while (driver->virtio->queue_dequeue(
			driver->queues[VIRTIO_SND_QUEUE_EVENT], &request, NULL)) {
		virtio_snd_event* event = (virtio_snd_event*)request;
		uint32 code = B_LENDIAN_TO_HOST_INT32(event->hdr.code);
		TRACE("event %#" B_PRIx32 ", data %" B_PRIu32 "\n", code,
			B_LENDIAN_TO_HOST_INT32(event->data));
		if (code == VIRTIO_SND_EVT_PCM_XRUN)
			atomic_add(&driver->underruns, 1);

		queue_event_buffer(driver, event);
	}
}


//	#pragma mark - driver module API


static float
virtio_sound_supports_device(device_node* parent)
{
	const char* bus;
	uint16 deviceType;

	if (sDeviceManager->get_attr_string(parent, B_DEVICE_BUS, &bus, false)
			!= B_OK
		|| strcmp(bus, "virtio") != 0
		|| sDeviceManager->get_attr_uint16(parent, VIRTIO_DEVICE_TYPE_ITEM,
			&deviceType, true) != B_OK
		|| deviceType != VIRTIO_DEVICE_ID_SOUND) {
		return 0.0f;
	}

	return 0.6f;
}


static status_t
virtio_sound_register_device(device_node* node)
{
	device_attr attrs[] = {
		{ B_DEVICE_PRETTY_NAME, B_STRING_TYPE, { .string = "Virtio sound" }},
		{ NULL }
	};

	return sDeviceManager->register_node(node, VIRTIO_SOUND_DRIVER_MODULE_NAME,
		attrs, NULL, NULL);
}


static void
free_driver(virtio_sound_driver* driver)
{
	if (driver->interruptsReady)
		driver->virtio->free_interrupts(driver->virtioDevice);
	if (driver->queuesReady)
		driver->virtio->free_queues(driver->virtioDevice);
	if (driver->dmaArea >= 0)
		delete_area(driver->dmaArea);
	if (driver->controlSem >= 0)
		delete_sem(driver->controlSem);
	mutex_destroy(&driver->controlLock);
	delete driver;
}


static status_t
setup_device(virtio_sound_driver* driver)
{
	device_node* parent = sDeviceManager->get_parent_node(driver->node);
	sDeviceManager->get_driver(parent, (driver_module_info**)&driver->virtio,
		(void**)&driver->virtioDevice);
	sDeviceManager->put_node(parent);

	status_t status = driver->virtio->negotiate_features(driver->virtioDevice,
		0, &driver->features, NULL);
	if (status != B_OK)
		return status;

	virtio_snd_config config;
	status = driver->virtio->read_device_config(driver->virtioDevice, 0,
		&config, sizeof(config));
	if (status != B_OK)
		return status;
	uint32 streams = B_LENDIAN_TO_HOST_INT32(config.streams);
	TRACE_ALWAYS("%" B_PRIu32 " jacks, %" B_PRIu32 " streams, %" B_PRIu32
		" channel maps\n", B_LENDIAN_TO_HOST_INT32(config.jacks), streams,
		B_LENDIAN_TO_HOST_INT32(config.chmaps));

	void* address;
	driver->dmaArea = create_area("virtio_sound requests", &address,
		B_ANY_KERNEL_ADDRESS, ROUNDUP(sizeof(virtio_sound_dma), B_PAGE_SIZE),
		B_CONTIGUOUS, B_KERNEL_READ_AREA | B_KERNEL_WRITE_AREA);
	if (driver->dmaArea < 0)
		return driver->dmaArea;
	driver->dma = (virtio_sound_dma*)address;
	memset(driver->dma, 0, sizeof(virtio_sound_dma));

	physical_entry entry;
	status = get_memory_map(address, B_PAGE_SIZE, &entry, 1);
	if (status != B_OK)
		return status;
	driver->dmaPhysical = entry.address;

	status = driver->virtio->alloc_queues(driver->virtioDevice,
		VIRTIO_SND_QUEUE_COUNT, driver->queues, NULL);
	if (status != B_OK) {
		TRACE_ALWAYS("queue allocation failed: %s\n", strerror(status));
		return status;
	}
	driver->queuesReady = true;

	status = driver->virtio->setup_interrupt(driver->virtioDevice, NULL,
		driver);
	if (status != B_OK) {
		TRACE_ALWAYS("interrupt setup failed: %s\n", strerror(status));
		return status;
	}
	driver->interruptsReady = true;

	status = driver->virtio->queue_setup_interrupt(
		driver->queues[VIRTIO_SND_QUEUE_CONTROL], control_done, driver);
	if (status == B_OK) {
		status = driver->virtio->queue_setup_interrupt(
			driver->queues[VIRTIO_SND_QUEUE_EVENT], event_received, driver);
	}
	if (status != B_OK)
		return status;

	for (int32 i = 0; i < EVENT_BUFFERS; i++)
		queue_event_buffer(driver, &driver->dma->events[i]);

	status = find_output_stream(driver, streams);
	if (status != B_OK) {
		TRACE_ALWAYS("no usable output stream\n");
		return status;
	}

	TRACE_ALWAYS("playing through stream %" B_PRIu32 "\n", driver->streamID);
	return B_OK;
}


static status_t
virtio_sound_init_driver(device_node* node, void** _driverCookie)
{
	virtio_sound_driver* driver = new(std::nothrow) virtio_sound_driver;
	if (driver == NULL)
		return B_NO_MEMORY;

	memset(driver, 0, sizeof(*driver));
	driver->node = node;
	driver->dmaArea = -1;
	mutex_init(&driver->controlLock, "virtio_sound control");
	driver->controlSem = create_sem(0, "virtio_sound control");

	status_t status = B_OK;
	if (driver->controlSem < 0)
		status = driver->controlSem;
	else
		status = setup_device(driver);

	if (status != B_OK) {
		TRACE_ALWAYS("init failed: %s\n", strerror(status));
		free_driver(driver);
		return status;
	}

	*_driverCookie = driver;
	return B_OK;
}


static void
virtio_sound_uninit_driver(void* driverCookie)
{
	free_driver((virtio_sound_driver*)driverCookie);
}


driver_module_info sVirtioSoundDriver = {
	{
		VIRTIO_SOUND_DRIVER_MODULE_NAME,
		0,
		NULL
	},

	virtio_sound_supports_device,
	virtio_sound_register_device,
	virtio_sound_init_driver,
	virtio_sound_uninit_driver,
	NULL,	// register_child_devices
	NULL,	// rescan
	NULL,	// removed
};


module_dependency module_dependencies[] = {
	{ B_DEVICE_MANAGER_MODULE_NAME, (module_info**)&sDeviceManager },
	{}
};


module_info* modules[] = {
	(module_info*)&sVirtioSoundDriver,
	NULL
};
