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
// The driver plays through the first output stream of the device. The
// playback ring the media add-on writes into is made of PLAYBACK_BUFFERS
// buffers; each is sent to the device as one I/O message on the tx queue, and
// the device returns it once it has consumed the frames. A returned buffer is
// handed to the media add-on by the next buffer exchange, and sent to the
// device again by the exchange after that, once the add-on has filled it.


#include <ByteOrder.h>
#include <KernelExport.h>
#include <device_manager.h>
#include <kernel.h>
#include <lock.h>
#include <team.h>
#include <util/AutoLock.h>
#include <vm/vm.h>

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
#define VIRTIO_SOUND_DEVICE_MODULE_NAME \
	"drivers/audio/hmulti/virtio_sound/device_v1"
#define VIRTIO_SOUND_DEVICE_ID_GENERATOR "virtio_sound/device_id"

//#define TRACE_VIRTIO_SOUND
#ifdef TRACE_VIRTIO_SOUND
#	define TRACE(x...)		dprintf(DRIVER_NAME ": " x)
#else
#	define TRACE(x...)		;
#endif
#define TRACE_ALWAYS(x...)	dprintf(DRIVER_NAME ": " x)

#define CONTROL_TIMEOUT					1000000
#define EXCHANGE_TIMEOUT				500000
#define STOP_TIMEOUT					1000000
#define EVENT_BUFFERS					8

#define PLAYBACK_CHANNELS				2
#define PLAYBACK_BUFFERS				4
#define PLAYBACK_MIN_BUFFER_FRAMES		128
#define PLAYBACK_MAX_BUFFER_FRAMES		4096
#define PLAYBACK_DEFAULT_BUFFER_FRAMES	512
#define PLAYBACK_MAX_SAMPLE_SIZE		4
#define PLAYBACK_RING_SIZE				(PLAYBACK_BUFFERS \
	* PLAYBACK_MAX_BUFFER_FRAMES * PLAYBACK_CHANNELS * PLAYBACK_MAX_SAMPLE_SIZE)


// What the device reads and writes besides the frames, in one page.
struct virtio_sound_dma {
	uint8					request[64];
	uint8					response[3072];
	virtio_snd_event		events[EVENT_BUFFERS];
	struct {
		virtio_snd_pcm_xfer		xfer;
		virtio_snd_pcm_status	status;
	} tx[PLAYBACK_BUFFERS];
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
	uint32					format;
	uint32					rate;

	area_id					bufferArea;
	uint8*					buffer;
	phys_addr_t				bufferPhysical;
	uint32					bufferFrames;

	// Protects the fields below and the start and stop of playback.
	mutex					lock;
	int32					openCount;
	// the playback ring as mapped into the team of the media add-on
	area_id					userBufferArea;
	team_id					userBufferTeam;
	bool					running;
	int32					handedOut;
	uint32					exchanges;
	sem_id					bufferReadySem;

	// Written by the tx queue interrupt.
	spinlock				positionLock;
	int32					queued;
	uint32					completed;
	bigtime_t				completionTimes[PLAYBACK_BUFFERS];
	uint32					errors;
	int32					underruns;
};


static device_manager_info* sDeviceManager;

static const struct {
	uint8	virtio;
	uint32	multi;
	uint32	size;
} kFormats[] = {
	{ VIRTIO_SND_PCM_FMT_S16, B_FMT_16BIT, 2 },
	{ VIRTIO_SND_PCM_FMT_S32, B_FMT_32BIT, 4 },
	{ VIRTIO_SND_PCM_FMT_FLOAT, B_FMT_FLOAT, 4 },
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

static multi_channel_info sChannels[] = {
	{ 0, B_MULTI_OUTPUT_CHANNEL, B_CHANNEL_LEFT | B_CHANNEL_STEREO_BUS, 0 },
	{ 1, B_MULTI_OUTPUT_CHANNEL, B_CHANNEL_RIGHT | B_CHANNEL_STEREO_BUS, 0 },
	{ 2, B_MULTI_OUTPUT_BUS, B_CHANNEL_LEFT | B_CHANNEL_STEREO_BUS,
		B_CHANNEL_MINI_JACK_STEREO },
	{ 3, B_MULTI_OUTPUT_BUS, B_CHANNEL_RIGHT | B_CHANNEL_STEREO_BUS,
		B_CHANNEL_MINI_JACK_STEREO },
};


static inline phys_addr_t
dma_address(virtio_sound_driver* driver, const void* address)
{
	return driver->dmaPhysical + ((addr_t)address - (addr_t)driver->dma);
}


static uint32
sample_size(virtio_sound_driver* driver)
{
	for (size_t i = 0; i < B_COUNT_OF(kFormats); i++) {
		if (kFormats[i].multi == driver->format)
			return kFormats[i].size;
	}
	return 2;
}


static uint32
playback_buffer_size(virtio_sound_driver* driver)
{
	return driver->bufferFrames * PLAYBACK_CHANNELS * sample_size(driver);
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


static status_t
send_pcm_request(virtio_sound_driver* driver, uint32 code)
{
	virtio_snd_pcm_hdr request;
	request.hdr.code = B_HOST_TO_LENDIAN_INT32(code);
	request.stream_id = B_HOST_TO_LENDIAN_INT32(driver->streamID);

	virtio_snd_hdr response;
	return send_control(driver, &request, sizeof(request), &response,
		sizeof(response));
}


static status_t
set_pcm_params(virtio_sound_driver* driver)
{
	virtio_snd_pcm_set_params request = {};
	request.hdr.hdr.code = B_HOST_TO_LENDIAN_INT32(VIRTIO_SND_R_PCM_SET_PARAMS);
	request.hdr.stream_id = B_HOST_TO_LENDIAN_INT32(driver->streamID);
	request.buffer_bytes = B_HOST_TO_LENDIAN_INT32(
		PLAYBACK_BUFFERS * playback_buffer_size(driver));
	request.period_bytes = B_HOST_TO_LENDIAN_INT32(
		playback_buffer_size(driver));
	request.channels = PLAYBACK_CHANNELS;

	for (size_t i = 0; i < B_COUNT_OF(kFormats); i++) {
		if (kFormats[i].multi == driver->format)
			request.format = kFormats[i].virtio;
	}
	for (size_t i = 0; i < B_COUNT_OF(kRates); i++) {
		if (kRates[i].multi == driver->rate)
			request.rate = kRates[i].virtio;
	}

	virtio_snd_hdr response;
	return send_control(driver, &request, sizeof(request), &response,
		sizeof(response));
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


//	#pragma mark - playback


static void
playback_done(void* driverCookie, void* cookie)
{
	virtio_sound_driver* driver = (virtio_sound_driver*)cookie;
	bigtime_t now = system_time();
	int32 count = 0;

	InterruptsSpinLocker locker(driver->positionLock);
	void* request;
	while (driver->virtio->queue_dequeue(
			driver->queues[VIRTIO_SND_QUEUE_TX], &request, NULL)) {
		virtio_snd_pcm_status* status
			= &driver->dma->tx[(addr_t)request].status;
		if (B_LENDIAN_TO_HOST_INT32(status->status) != VIRTIO_SND_S_OK)
			driver->errors++;

		driver->queued--;
		driver->completionTimes[driver->completed % PLAYBACK_BUFFERS] = now;
		driver->completed++;
		count++;
	}
	locker.Unlock();

	if (count > 0)
		release_sem_etc(driver->bufferReadySem, count, B_DO_NOT_RESCHEDULE);
}


static status_t
queue_playback_buffer(virtio_sound_driver* driver, uint32 index)
{
	uint32 size = playback_buffer_size(driver);
	virtio_sound_dma* dma = driver->dma;
	dma->tx[index].xfer.stream_id = B_HOST_TO_LENDIAN_INT32(driver->streamID);
	dma->tx[index].status.status = 0;

	physical_entry entries[3] = {
		{ dma_address(driver, &dma->tx[index].xfer),
			sizeof(virtio_snd_pcm_xfer) },
		{ driver->bufferPhysical + index * size, size },
		{ dma_address(driver, &dma->tx[index].status),
			sizeof(virtio_snd_pcm_status) }
	};

	InterruptsSpinLocker locker(driver->positionLock);
	driver->queued++;
	locker.Unlock();

	// The cookie is the index of the buffer.
	status_t status = driver->virtio->queue_request_v(
		driver->queues[VIRTIO_SND_QUEUE_TX], entries, 2, 1,
		(void*)(addr_t)index);
	if (status != B_OK) {
		locker.Lock();
		driver->queued--;
	}
	return status;
}


static void
playback_stop(virtio_sound_driver* driver)
{
	if (!driver->running)
		return;

	// Releasing the stream makes the device return all buffers.
	send_pcm_request(driver, VIRTIO_SND_R_PCM_STOP);
	send_pcm_request(driver, VIRTIO_SND_R_PCM_RELEASE);

	bigtime_t timeout = system_time() + STOP_TIMEOUT;
	while (atomic_get(&driver->queued) > 0 && system_time() < timeout)
		snooze(1000);
	if (atomic_get(&driver->queued) > 0) {
		TRACE_ALWAYS("playback: %" B_PRId32 " buffers not returned\n",
			atomic_get(&driver->queued));
	}

	driver->running = false;

	// Wake a buffer_exchange() that is still waiting.
	release_sem_etc(driver->bufferReadySem, 1, 0);

	TRACE_ALWAYS("playback: stopped after %" B_PRIu32 " buffers, %" B_PRIu32
		" failed, %" B_PRId32 " underruns\n", driver->completed,
		driver->errors, atomic_get(&driver->underruns));
}


static status_t
playback_start(virtio_sound_driver* driver)
{
	int32 count;
	if (get_sem_count(driver->bufferReadySem, &count) == B_OK && count > 0)
		acquire_sem_etc(driver->bufferReadySem, count, B_RELATIVE_TIMEOUT, 0);

	driver->handedOut = -1;
	driver->exchanges = 0;
	driver->completed = 0;
	driver->errors = 0;
	atomic_set(&driver->underruns, 0);

	status_t status = set_pcm_params(driver);
	if (status == B_OK)
		status = send_pcm_request(driver, VIRTIO_SND_R_PCM_PREPARE);
	if (status != B_OK)
		return status;

	driver->running = true;

	for (uint32 i = 0; i < PLAYBACK_BUFFERS && status == B_OK; i++)
		status = queue_playback_buffer(driver, i);
	if (status == B_OK)
		status = send_pcm_request(driver, VIRTIO_SND_R_PCM_START);
	if (status != B_OK) {
		TRACE_ALWAYS("playback: start failed: %s\n", strerror(status));
		playback_stop(driver);
		return status;
	}

	TRACE_ALWAYS("playback: started, stream %" B_PRIu32 ", format %#" B_PRIx32
		", rate %#" B_PRIx32 ", %" B_PRIu32 " frames per buffer\n",
		driver->streamID, driver->format, driver->rate, driver->bufferFrames);
	return B_OK;
}


//	#pragma mark - multi_audio


static status_t
get_description(virtio_sound_driver* driver, multi_description* data)
{
	data->interface_version = B_CURRENT_INTERFACE_VERSION;
	data->interface_minimum = B_CURRENT_INTERFACE_VERSION;

	strlcpy(data->friendly_name, "Virtio sound", sizeof(data->friendly_name));
	strlcpy(data->vendor_info, "Virtio", sizeof(data->vendor_info));

	data->output_channel_count = PLAYBACK_CHANNELS;
	data->output_bus_channel_count = PLAYBACK_CHANNELS;
	data->input_channel_count = 0;
	data->input_bus_channel_count = 0;
	data->aux_bus_channel_count = 0;

	if (data->request_channel_count >= (int32)B_COUNT_OF(sChannels))
		memcpy(data->channels, sChannels, sizeof(sChannels));

	// The virtio formats are little endian, so they only match the media
	// kit's on a little endian host.
	data->output_rates = driver->rates;
	data->input_rates = 0;
	data->max_cvsr_rate = 0;
	data->min_cvsr_rate = 0;
	data->output_formats = driver->formats;
	data->input_formats = 0;
	data->lock_sources = B_MULTI_LOCK_INTERNAL;
	data->timecode_sources = 0;
	data->interface_flags = B_MULTI_INTERFACE_PLAYBACK;
	data->start_latency = 30000;
	data->control_panel[0] = '\0';
	return B_OK;
}


static status_t
get_enabled_channels(virtio_sound_driver* driver, multi_channel_enable* data)
{
	data->lock_source = B_MULTI_LOCK_INTERNAL;
	for (int32 i = 0; i < PLAYBACK_CHANNELS; i++)
		B_SET_CHANNEL(data->enable_bits, i, true);
	return B_OK;
}


static status_t
get_global_format(virtio_sound_driver* driver, multi_format_info* data)
{
	data->output_latency = 0;
	data->input_latency = 0;
	data->timecode_kind = 0;
	data->output.format = driver->format;
	data->output.rate = driver->rate;
	data->input.format = 0;
	data->input.rate = 0;
	return B_OK;
}


static status_t
set_global_format(virtio_sound_driver* driver, multi_format_info* data)
{
	MutexLocker locker(driver->lock);

	uint32 format = data->output.format;
	uint32 rate = data->output.rate;
	if ((format & driver->formats) == 0 || (format & (format - 1)) != 0
		|| (rate & driver->rates) == 0 || (rate & (rate - 1)) != 0) {
		// Keep the current format and report it back.
		return get_global_format(driver, data);
	}

	if (format != driver->format || rate != driver->rate) {
		playback_stop(driver);
		driver->format = format;
		driver->rate = rate;
	}
	return get_global_format(driver, data);
}


static status_t
list_mix_controls(virtio_sound_driver* driver, multi_mix_control_info* data)
{
	// virtio 1.2 has no controls; the system mixer sets the volume.
	data->control_count = 0;
	return B_OK;
}


static status_t
list_mix_connections(virtio_sound_driver* driver,
	multi_mix_connection_info* data)
{
	return B_ERROR;
}


static status_t
list_mix_channels(virtio_sound_driver* driver, multi_mix_channel_info* data)
{
	return B_ERROR;
}


static status_t
get_mix(virtio_sound_driver* driver, multi_mix_value_info* data)
{
	return B_OK;
}


static status_t
set_mix(virtio_sound_driver* driver, multi_mix_value_info* data)
{
	return B_OK;
}


static status_t
get_buffers(virtio_sound_driver* driver, multi_buffer_list* data)
{
	MutexLocker locker(driver->lock);
	playback_stop(driver);

	uint32 frames = data->request_playback_buffer_size;
	if (frames == 0)
		frames = PLAYBACK_DEFAULT_BUFFER_FRAMES;
	driver->bufferFrames = max_c(PLAYBACK_MIN_BUFFER_FRAMES,
		min_c(PLAYBACK_MAX_BUFFER_FRAMES, frames));

	memset(driver->buffer, 0, PLAYBACK_RING_SIZE);

	// The media add-on writes into the ring directly. It cannot reach kernel
	// addresses on every architecture, so the ring is mapped into its team,
	// once: an earlier mapping of the same team is replaced.
	team_id team = team_get_current_team_id();
	if (driver->userBufferArea >= 0 && driver->userBufferTeam == team)
		vm_delete_area(team, driver->userBufferArea, true);
	void* userBuffer;
	driver->userBufferArea = vm_clone_area(team, "virtio_sound playback",
		&userBuffer, B_ANY_ADDRESS, B_READ_AREA | B_WRITE_AREA,
		REGION_NO_PRIVATE_MAP, driver->bufferArea, true);
	driver->userBufferTeam = team;
	if (driver->userBufferArea < 0)
		return driver->userBufferArea;

	data->flags = B_MULTI_BUFFER_PLAYBACK;
	data->return_playback_buffers = PLAYBACK_BUFFERS;
	data->return_playback_channels = PLAYBACK_CHANNELS;
	data->return_playback_buffer_size = driver->bufferFrames;
	data->return_record_buffers = 0;
	data->return_record_channels = 0;
	data->return_record_buffer_size = 0;

	if (data->request_playback_buffers < PLAYBACK_BUFFERS
		|| data->request_playback_channels < PLAYBACK_CHANNELS) {
		return B_BAD_VALUE;
	}

	uint32 sampleSize = sample_size(driver);
	uint32 bufferSize = playback_buffer_size(driver);
	for (int32 i = 0; i < PLAYBACK_BUFFERS; i++) {
		buffer_desc descs[PLAYBACK_CHANNELS];
		for (int32 channel = 0; channel < PLAYBACK_CHANNELS; channel++) {
			descs[channel].base = (char*)userBuffer + i * bufferSize
				+ channel * sampleSize;
			descs[channel].stride = PLAYBACK_CHANNELS * sampleSize;
		}
		if (!IS_USER_ADDRESS(data->playback_buffers[i])
			|| user_memcpy(data->playback_buffers[i], descs, sizeof(descs))
				!= B_OK) {
			return B_BAD_ADDRESS;
		}
	}
	return B_OK;
}


static status_t
buffer_exchange(virtio_sound_driver* driver, multi_buffer_info* data)
{
	multi_buffer_info info;
	if (!IS_USER_ADDRESS(data)
		|| user_memcpy(&info, data, sizeof(info)) != B_OK) {
		return B_BAD_ADDRESS;
	}

	{
		MutexLocker locker(driver->lock);
		status_t status = B_OK;
		if (!driver->running)
			status = playback_start(driver);
		else if (driver->handedOut >= 0) {
			// The media add-on has filled the buffer it got last time.
			status = queue_playback_buffer(driver, driver->handedOut);
			driver->handedOut = -1;
		}
		if (status != B_OK)
			return status;
	}

	status_t status = acquire_sem_etc(driver->bufferReadySem, 1,
		B_CAN_INTERRUPT | B_RELATIVE_TIMEOUT, EXCHANGE_TIMEOUT);
	if (status != B_OK) {
		if (status == B_TIMED_OUT)
			TRACE_ALWAYS("playback: no buffer returned by the device\n");
		return status;
	}

	MutexLocker locker(driver->lock);
	uint32 index = driver->exchanges % PLAYBACK_BUFFERS;

	InterruptsSpinLocker positionLocker(driver->positionLock);
	bool returned = driver->running
		&& driver->completed != driver->exchanges;
	info.played_real_time = driver->completionTimes[index];
	positionLocker.Unlock();

	if (returned) {
		driver->exchanges++;
		driver->handedOut = index;

		// The device plays the next buffer while the add-on fills this one.
		info.playback_buffer_cycle = (index + 1) % PLAYBACK_BUFFERS;
		info.played_frames_count = (int64)driver->exchanges
			* driver->bufferFrames;
	} else {
		// stopped in the meantime
		info.playback_buffer_cycle = -1;
	}
	locker.Unlock();

	info.record_buffer_cycle = -1;
	info.recorded_real_time = 0;
	info.recorded_frames_count = 0;

	if (user_memcpy(data, &info, sizeof(info)) != B_OK)
		return B_BAD_ADDRESS;
	return B_OK;
}


static status_t
buffer_force_stop(virtio_sound_driver* driver)
{
	MutexLocker locker(driver->lock);
	playback_stop(driver);
	return B_OK;
}


#define cookie_type virtio_sound_driver
#include "../generic/multi.c"


//	#pragma mark - device module API


static status_t
virtio_sound_init_device(void* driverCookie, void** _deviceCookie)
{
	*_deviceCookie = driverCookie;
	return B_OK;
}


static void
virtio_sound_uninit_device(void* deviceCookie)
{
}


static status_t
virtio_sound_open(void* deviceCookie, const char* path, int openMode,
	void** _cookie)
{
	virtio_sound_driver* driver = (virtio_sound_driver*)deviceCookie;
	MutexLocker locker(driver->lock);
	driver->openCount++;
	*_cookie = driver;
	return B_OK;
}


static status_t
virtio_sound_close(void* cookie)
{
	return B_OK;
}


static status_t
virtio_sound_free(void* cookie)
{
	virtio_sound_driver* driver = (virtio_sound_driver*)cookie;
	MutexLocker locker(driver->lock);
	if (--driver->openCount == 0)
		playback_stop(driver);
	return B_OK;
}


static status_t
virtio_sound_read(void* cookie, off_t position, void* buffer, size_t* _length)
{
	*_length = 0;
	return B_NOT_ALLOWED;
}


static status_t
virtio_sound_write(void* cookie, off_t position, const void* buffer,
	size_t* _length)
{
	*_length = 0;
	return B_NOT_ALLOWED;
}


static status_t
virtio_sound_control(void* cookie, uint32 op, void* buffer, size_t length)
{
	return multi_audio_control_generic((virtio_sound_driver*)cookie, op,
		buffer, length);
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
	if (driver->bufferArea >= 0)
		delete_area(driver->bufferArea);
	if (driver->dmaArea >= 0)
		delete_area(driver->dmaArea);
	if (driver->bufferReadySem >= 0)
		delete_sem(driver->bufferReadySem);
	if (driver->controlSem >= 0)
		delete_sem(driver->controlSem);
	mutex_destroy(&driver->lock);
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

	driver->bufferArea = create_area("virtio_sound playback", &address,
		B_ANY_KERNEL_ADDRESS, PLAYBACK_RING_SIZE, B_CONTIGUOUS,
		B_KERNEL_READ_AREA | B_KERNEL_WRITE_AREA);
	if (driver->bufferArea < 0)
		return driver->bufferArea;
	driver->buffer = (uint8*)address;

	status = get_memory_map(address, PLAYBACK_RING_SIZE, &entry, 1);
	if (status != B_OK)
		return status;
	driver->bufferPhysical = entry.address;
	memset(driver->buffer, 0, PLAYBACK_RING_SIZE);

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
	if (status == B_OK) {
		status = driver->virtio->queue_setup_interrupt(
			driver->queues[VIRTIO_SND_QUEUE_TX], playback_done, driver);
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

	driver->format = (driver->formats & B_FMT_16BIT) != 0
		? B_FMT_16BIT : (driver->formats & -driver->formats);
	driver->rate = (driver->rates & B_SR_48000) != 0
		? B_SR_48000 : (driver->rates & -driver->rates);
	driver->bufferFrames = PLAYBACK_DEFAULT_BUFFER_FRAMES;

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
	driver->dmaArea = driver->bufferArea = driver->userBufferArea = -1;
	mutex_init(&driver->lock, "virtio_sound");
	mutex_init(&driver->controlLock, "virtio_sound control");
	B_INITIALIZE_SPINLOCK(&driver->positionLock);
	driver->controlSem = create_sem(0, "virtio_sound control");
	driver->bufferReadySem = create_sem(0, "virtio_sound buffer ready");

	status_t status = B_OK;
	if (driver->controlSem < 0)
		status = driver->controlSem;
	else if (driver->bufferReadySem < 0)
		status = driver->bufferReadySem;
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
	virtio_sound_driver* driver = (virtio_sound_driver*)driverCookie;

	mutex_lock(&driver->lock);
	playback_stop(driver);
	mutex_unlock(&driver->lock);

	free_driver(driver);
}


static status_t
virtio_sound_register_child_devices(void* driverCookie)
{
	virtio_sound_driver* driver = (virtio_sound_driver*)driverCookie;

	int32 id = sDeviceManager->create_id(VIRTIO_SOUND_DEVICE_ID_GENERATOR);
	if (id < 0)
		return id;

	char name[64];
	snprintf(name, sizeof(name), "audio/hmulti/virtio/%" B_PRId32, id);

	return sDeviceManager->publish_device(driver->node, name,
		VIRTIO_SOUND_DEVICE_MODULE_NAME);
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
	virtio_sound_register_child_devices,
	NULL,	// rescan
	NULL,	// removed
};


struct device_module_info sVirtioSoundDevice = {
	{
		VIRTIO_SOUND_DEVICE_MODULE_NAME,
		0,
		NULL
	},

	virtio_sound_init_device,
	virtio_sound_uninit_device,
	NULL,	// removed

	virtio_sound_open,
	virtio_sound_close,
	virtio_sound_free,
	virtio_sound_read,
	virtio_sound_write,
	NULL,	// io
	virtio_sound_control,

	NULL,	// select
	NULL	// deselect
};


module_dependency module_dependencies[] = {
	{ B_DEVICE_MANAGER_MODULE_NAME, (module_info**)&sDeviceManager },
	{}
};


module_info* modules[] = {
	(module_info*)&sVirtioSoundDriver,
	(module_info*)&sVirtioSoundDevice,
	NULL
};
