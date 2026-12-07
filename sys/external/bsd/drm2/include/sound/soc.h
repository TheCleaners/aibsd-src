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

#ifndef _SOUND_SOC_H_
#define _SOUND_SOC_H_

/*
 * ALSA System-on-Chip audio (ASoC): how display drivers register the
 * audio side of HDMI/DP outputs.  Not supported yet -- HDMI audio is
 * to go through audio(4).  Registration succeeds and does nothing, so
 * a driver's display side works and its audio side is absent; the
 * callbacks the structures name are never called.
 */

#include <linux/device.h>
#include <linux/types.h>

#include <sound/pcm.h>

struct snd_soc_card;
struct snd_soc_component;
struct snd_soc_dai;
struct snd_soc_jack;
struct snd_soc_pcm_runtime;

struct snd_soc_dai_link_component {
	const char		*name;
	struct device_node	*of_node;
	const char		*dai_name;
};

struct snd_soc_dai_link {
	const char		*name;
	const char		*stream_name;
	struct snd_soc_dai_link_component *cpus;
	unsigned int		num_cpus;
	struct snd_soc_dai_link_component *codecs;
	unsigned int		num_codecs;
	struct snd_soc_dai_link_component *platforms;
	unsigned int		num_platforms;
	int			(*init)(struct snd_soc_pcm_runtime *);
	unsigned int		dai_fmt;
	unsigned int		playback_only:1;
	unsigned int		capture_only:1;
};

struct snd_soc_card {
	const char		*name;
	const char		*long_name;
	const char		*driver_name;
	struct device		*dev;
	struct module		*owner;
	struct snd_soc_dai_link	*dai_link;
	int			num_links;
	void			*drvdata;
};

struct snd_soc_jack {
	struct snd_soc_card	*card;
};

struct snd_soc_pcm_stream {
	const char	*stream_name;
	u64		formats;
	unsigned int	rates;
	unsigned int	rate_min;
	unsigned int	rate_max;
	unsigned int	channels_min;
	unsigned int	channels_max;
};

struct snd_soc_dai_ops {
	int	(*startup)(struct snd_pcm_substream *, struct snd_soc_dai *);
	void	(*shutdown)(struct snd_pcm_substream *, struct snd_soc_dai *);
	int	(*hw_params)(struct snd_pcm_substream *,
		    struct snd_pcm_hw_params *, struct snd_soc_dai *);
	int	(*prepare)(struct snd_pcm_substream *, struct snd_soc_dai *);
	int	(*trigger)(struct snd_pcm_substream *, int,
		    struct snd_soc_dai *);
	int	(*probe)(struct snd_soc_dai *);
};

struct snd_soc_dai_driver {
	const char		*name;
	const struct snd_soc_dai_ops *ops;
	struct snd_soc_pcm_stream playback;
	struct snd_soc_pcm_stream capture;
};

struct snd_soc_dai {
	struct device		*dev;
	struct snd_soc_component *component;
	void			*drvdata;
};

struct snd_soc_pcm_runtime {
	struct device		*dev;
	struct snd_soc_card	*card;
	struct snd_soc_dai_link	*dai_link;
};

struct snd_soc_component_driver {
	const char		*name;
	unsigned int		legacy_dai_naming:1;
};

struct snd_soc_component {
	struct device		*dev;
	struct snd_soc_card	*card;
};

static inline int
devm_snd_soc_register_component(struct device *dev,
    const struct snd_soc_component_driver *drv,
    struct snd_soc_dai_driver *dai, int ndai)
{
	return 0;
}

static inline int
snd_soc_register_component(struct device *dev,
    const struct snd_soc_component_driver *drv,
    struct snd_soc_dai_driver *dai, int ndai)
{
	return 0;
}

static inline void
snd_soc_unregister_component(struct device *dev)
{
}

static inline int
devm_snd_soc_register_card(struct device *dev, struct snd_soc_card *card)
{
	return 0;
}

static inline int
snd_soc_register_card(struct snd_soc_card *card)
{
	return 0;
}

static inline void
snd_soc_card_set_drvdata(struct snd_soc_card *card, void *data)
{
	card->drvdata = data;
}

static inline void *
snd_soc_card_get_drvdata(struct snd_soc_card *card)
{
	return card->drvdata;
}

static inline void *
snd_soc_dai_get_drvdata(struct snd_soc_dai *dai)
{
	return dai->drvdata;
}

static inline void
snd_soc_dai_init_dma_data(struct snd_soc_dai *dai, void *playback,
    void *capture)
{
}

static inline int
snd_soc_card_jack_new(struct snd_soc_card *card, const char *id, int type,
    struct snd_soc_jack *jack)
{
	jack->card = card;
	return 0;
}

static inline int
snd_soc_component_set_jack(struct snd_soc_component *component,
    struct snd_soc_jack *jack, void *data)
{
	return 0;
}

#define	snd_soc_rtd_to_codec(rtd, n)	((struct snd_soc_dai *)NULL)

#endif	/* _SOUND_SOC_H_ */
