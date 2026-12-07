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

#ifndef _SOUND_PCM_H_
#define _SOUND_PCM_H_

/*
 * ALSA PCM types, as audio drivers name them; see <sound/soc.h> for
 * how far audio is supported.
 */

#include <linux/types.h>

#define	SNDRV_PCM_STREAM_PLAYBACK	0
#define	SNDRV_PCM_STREAM_CAPTURE	1

#define	SNDRV_PCM_RATE_32000		(1U << 5)
#define	SNDRV_PCM_RATE_44100		(1U << 6)
#define	SNDRV_PCM_RATE_48000		(1U << 7)
#define	SNDRV_PCM_RATE_64000		(1U << 8)
#define	SNDRV_PCM_RATE_88200		(1U << 9)
#define	SNDRV_PCM_RATE_96000		(1U << 10)
#define	SNDRV_PCM_RATE_176400		(1U << 11)
#define	SNDRV_PCM_RATE_192000		(1U << 12)

#define	SNDRV_PCM_FORMAT_S16_LE		2
#define	SNDRV_PCM_FORMAT_S24_LE		6
#define	SNDRV_PCM_FORMAT_S32_LE		10
#define	SNDRV_PCM_FORMAT_IEC958_SUBFRAME_LE	18

#define	SNDRV_PCM_FMTBIT_S16_LE		(1ULL << SNDRV_PCM_FORMAT_S16_LE)
#define	SNDRV_PCM_FMTBIT_S24_LE		(1ULL << SNDRV_PCM_FORMAT_S24_LE)
#define	SNDRV_PCM_FMTBIT_S32_LE		(1ULL << SNDRV_PCM_FORMAT_S32_LE)
#define	SNDRV_PCM_FMTBIT_IEC958_SUBFRAME_LE \
	(1ULL << SNDRV_PCM_FORMAT_IEC958_SUBFRAME_LE)

struct snd_pcm_substream;
struct snd_pcm_hw_params;

#endif	/* _SOUND_PCM_H_ */
