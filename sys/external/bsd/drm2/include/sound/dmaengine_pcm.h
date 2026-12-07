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

#ifndef _SOUND_DMAENGINE_PCM_H_
#define _SOUND_DMAENGINE_PCM_H_

/* PCM over a DMA engine channel; see <sound/soc.h>.  */

#include <linux/dmaengine.h>
#include <linux/types.h>

#include <sound/pcm.h>

struct dma_slave_config;

struct snd_dmaengine_dai_dma_data {
	dma_addr_t	addr;
	int		addr_width;
	u32		maxburst;
	unsigned int	flags;
	const char	*chan_name;
};

struct snd_dmaengine_pcm_config {
	const char *chan_names[2];	/* SNDRV_PCM_STREAM_* */
	int	(*prepare_slave_config)(struct snd_pcm_substream *,
		    struct snd_pcm_hw_params *, struct dma_slave_config *);
	const struct snd_pcm_hardware *pcm_hardware;
	size_t	prealloc_buffer_size;
};

static inline int
snd_dmaengine_pcm_prepare_slave_config(struct snd_pcm_substream *substream,
    struct snd_pcm_hw_params *params, struct dma_slave_config *config)
{
	return -EOPNOTSUPP;
}

static inline int
devm_snd_dmaengine_pcm_register(struct device *dev,
    const struct snd_dmaengine_pcm_config *config, unsigned int flags)
{
	return 0;
}

#endif	/* _SOUND_DMAENGINE_PCM_H_ */
