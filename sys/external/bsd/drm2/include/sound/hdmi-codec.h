/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 The aiBSD contributors.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#ifndef _SOUND_HDMI_CODEC_H_
#define _SOUND_HDMI_CODEC_H_

/*
 * The HDMI audio codec: a display driver (through drm_hdmi_audio_helper)
 * registers a platform device named HDMI_CODEC_DRV_NAME whose platform
 * data are the hooks below; an audio driver binding to it plays through
 * the encoder.  No such audio driver exists here yet (see <sound/soc.h>):
 * the device is made and stays unbound.
 */

#include <linux/device_netbsd.h>
#include <linux/hdmi.h>
#include <linux/types.h>

#include <sound/asoundef.h>
#include <sound/pcm.h>

/* The IEC 60958 channel status of a stream.  */
struct snd_aes_iec958 {
	unsigned char	status[24];
	unsigned char	subcode[147];
	unsigned char	pad;
	unsigned char	dig_subframe[4];
};

#define	HDMI_CODEC_DRV_NAME	"hdmi-audio-codec"

struct device;
struct device_node;
struct snd_soc_component;

/* The digital audio interface format.  */
struct hdmi_codec_daifmt {
	enum {
		HDMI_I2S,
		HDMI_RIGHT_J,
		HDMI_LEFT_J,
		HDMI_DSP_A,
		HDMI_DSP_B,
		HDMI_AC97,
		HDMI_SPDIF,
	} fmt;
	unsigned int	bit_clk_inv:1;
	unsigned int	frame_clk_inv:1;
	unsigned int	bit_clk_provider:1;
	unsigned int	frame_clk_provider:1;
	unsigned int	bit_fmt;
};

/* A stream's parameters, as the codec hands them to the encoder.  */
struct hdmi_codec_params {
	struct hdmi_audio_infoframe cea;
	struct snd_aes_iec958	iec;
	int			sample_rate;
	int			sample_width;
	int			channels;
};

typedef void (*hdmi_codec_plugged_cb)(struct device *, bool);

struct hdmi_codec_ops {
	int	(*audio_startup)(struct device *, void *);
	int	(*hw_params)(struct device *, void *, struct hdmi_codec_daifmt *,
		    struct hdmi_codec_params *);
	int	(*prepare)(struct device *, void *, struct hdmi_codec_daifmt *,
		    struct hdmi_codec_params *);
	void	(*audio_shutdown)(struct device *, void *);
	int	(*mute_stream)(struct device *, void *, bool, int);
	int	(*get_eld)(struct device *, void *, uint8_t *, size_t);
	int	(*get_dai_id)(struct snd_soc_component *, struct device_node *,
		    void *);
	int	(*hook_plugged_cb)(struct device *, void *,
		    hdmi_codec_plugged_cb, struct device *);
	unsigned int	no_capture_mute:1;
};

/* The codec device's platform data.  */
struct hdmi_codec_pdata {
	const struct hdmi_codec_ops *ops;
	unsigned int	i2s:1;
	unsigned int	no_i2s_playback:1;
	unsigned int	no_i2s_capture:1;
	unsigned int	spdif:1;
	unsigned int	no_spdif_playback:1;
	unsigned int	no_spdif_capture:1;
	int		max_i2s_channels;
	u64		i2s_formats;
	void		*data;
};

#endif	/* _SOUND_HDMI_CODEC_H_ */
