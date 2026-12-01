/*
 * Copyright 2026, The RenkuOS authors.
 * Distributed under the terms of the MIT License.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef VIRTIO_SOUND_DEFS_H
#define VIRTIO_SOUND_DEFS_H


#include <SupportDefs.h>


// The sound device of the virtio 1.2 specification, section 5.14. All fields
// are little endian.


// virtqueues
#define VIRTIO_SND_QUEUE_CONTROL	0
#define VIRTIO_SND_QUEUE_EVENT		1
#define VIRTIO_SND_QUEUE_TX			2
#define VIRTIO_SND_QUEUE_RX			3
#define VIRTIO_SND_QUEUE_COUNT		4


struct virtio_snd_config {
	uint32		jacks;
	uint32		streams;
	uint32		chmaps;
} _PACKED;


enum {
	// jack requests
	VIRTIO_SND_R_JACK_INFO = 1,
	VIRTIO_SND_R_JACK_REMAP,

	// PCM requests
	VIRTIO_SND_R_PCM_INFO = 0x0100,
	VIRTIO_SND_R_PCM_SET_PARAMS,
	VIRTIO_SND_R_PCM_PREPARE,
	VIRTIO_SND_R_PCM_RELEASE,
	VIRTIO_SND_R_PCM_START,
	VIRTIO_SND_R_PCM_STOP,

	// channel map requests
	VIRTIO_SND_R_CHMAP_INFO = 0x0200,

	// jack events
	VIRTIO_SND_EVT_JACK_CONNECTED = 0x1000,
	VIRTIO_SND_EVT_JACK_DISCONNECTED,

	// PCM stream events
	VIRTIO_SND_EVT_PCM_PERIOD_ELAPSED = 0x1100,
	VIRTIO_SND_EVT_PCM_XRUN,

	// status codes
	VIRTIO_SND_S_OK = 0x8000,
	VIRTIO_SND_S_BAD_MSG,
	VIRTIO_SND_S_NOT_SUPP,
	VIRTIO_SND_S_IO_ERR
};


struct virtio_snd_hdr {
	uint32		code;
} _PACKED;


struct virtio_snd_event {
	virtio_snd_hdr	hdr;
	uint32		data;
} _PACKED;


struct virtio_snd_query_info {
	virtio_snd_hdr	hdr;
	uint32		start_id;
	uint32		count;
	uint32		size;
} _PACKED;


struct virtio_snd_info {
	uint32		hda_fn_nid;
} _PACKED;


// stream directions
enum {
	VIRTIO_SND_D_OUTPUT = 0,
	VIRTIO_SND_D_INPUT
};


// PCM formats, bit numbers in virtio_snd_pcm_info::formats
enum {
	VIRTIO_SND_PCM_FMT_IMA_ADPCM = 0,
	VIRTIO_SND_PCM_FMT_MU_LAW,
	VIRTIO_SND_PCM_FMT_A_LAW,
	VIRTIO_SND_PCM_FMT_S8,
	VIRTIO_SND_PCM_FMT_U8,
	VIRTIO_SND_PCM_FMT_S16,
	VIRTIO_SND_PCM_FMT_U16,
	VIRTIO_SND_PCM_FMT_S18_3,
	VIRTIO_SND_PCM_FMT_U18_3,
	VIRTIO_SND_PCM_FMT_S20_3,
	VIRTIO_SND_PCM_FMT_U20_3,
	VIRTIO_SND_PCM_FMT_S24_3,
	VIRTIO_SND_PCM_FMT_U24_3,
	VIRTIO_SND_PCM_FMT_S20,
	VIRTIO_SND_PCM_FMT_U20,
	VIRTIO_SND_PCM_FMT_S24,
	VIRTIO_SND_PCM_FMT_U24,
	VIRTIO_SND_PCM_FMT_S32,
	VIRTIO_SND_PCM_FMT_U32,
	VIRTIO_SND_PCM_FMT_FLOAT,
	VIRTIO_SND_PCM_FMT_FLOAT64,
	VIRTIO_SND_PCM_FMT_DSD_U8,
	VIRTIO_SND_PCM_FMT_DSD_U16,
	VIRTIO_SND_PCM_FMT_DSD_U32,
	VIRTIO_SND_PCM_FMT_IEC958_SUBFRAME
};


// PCM frame rates, bit numbers in virtio_snd_pcm_info::rates
enum {
	VIRTIO_SND_PCM_RATE_5512 = 0,
	VIRTIO_SND_PCM_RATE_8000,
	VIRTIO_SND_PCM_RATE_11025,
	VIRTIO_SND_PCM_RATE_16000,
	VIRTIO_SND_PCM_RATE_22050,
	VIRTIO_SND_PCM_RATE_32000,
	VIRTIO_SND_PCM_RATE_44100,
	VIRTIO_SND_PCM_RATE_48000,
	VIRTIO_SND_PCM_RATE_64000,
	VIRTIO_SND_PCM_RATE_88200,
	VIRTIO_SND_PCM_RATE_96000,
	VIRTIO_SND_PCM_RATE_176400,
	VIRTIO_SND_PCM_RATE_192000,
	VIRTIO_SND_PCM_RATE_384000
};


struct virtio_snd_pcm_info {
	virtio_snd_info	hdr;
	uint32		features;
	uint64		formats;
	uint64		rates;
	uint8		direction;
	uint8		channels_min;
	uint8		channels_max;
	uint8		padding[5];
} _PACKED;


struct virtio_snd_pcm_hdr {
	virtio_snd_hdr	hdr;
	uint32		stream_id;
} _PACKED;


struct virtio_snd_pcm_set_params {
	virtio_snd_pcm_hdr	hdr;
	uint32		buffer_bytes;
	uint32		period_bytes;
	uint32		features;
	uint8		channels;
	uint8		format;
	uint8		rate;
	uint8		padding;
} _PACKED;


// header of an I/O message, before the frames
struct virtio_snd_pcm_xfer {
	uint32		stream_id;
} _PACKED;


// status of an I/O message, written by the device after the frames
struct virtio_snd_pcm_status {
	uint32		status;
	uint32		latency_bytes;
} _PACKED;


#endif	// VIRTIO_SOUND_DEFS_H
