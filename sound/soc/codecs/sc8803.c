/*
 * Copyright (C) HTC Corperation 2012
 *
 *
 * License terms:
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as published
 * by the Free Software Foundation.
 */
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/pm.h>
#include <linux/platform_device.h>
#include <sound/core.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include <sound/initval.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <linux/bitops.h>

#include "sc8803.h"

#define SC8803_NBR_OF_DAI	2
#define SC8803_SUPPORTED_RATE_PCM (SNDRV_PCM_RATE_8000 | \
	SNDRV_PCM_RATE_16000)

#define SC8803_SUPPORTED_RATE (SNDRV_PCM_RATE_8000 | \
	SNDRV_PCM_RATE_16000 | SNDRV_PCM_RATE_44100 | SNDRV_PCM_RATE_48000)

#define SC8803_SUPPORTED_FMT (SNDRV_PCM_FMTBIT_S16_LE)

enum sc8803_dai_direction {
	sc8803_DAI_DIRECTION_TX,
	sc8803_DAI_DIRECTION_RX
};

static int sc8803_dai_startup(
	struct snd_pcm_substream *substream,
	struct snd_soc_dai *dai);

static int sc8803_dai_prepare(
	struct snd_pcm_substream *substream,
	struct snd_soc_dai *dai);

static int sc8803_dai_hw_params(
	struct snd_pcm_substream *substream,
	struct snd_pcm_hw_params *hw_params,
	struct snd_soc_dai *dai);

static void sc8803_dai_shutdown(
	struct snd_pcm_substream *substream,
	struct snd_soc_dai *dai);

static int sc8803_set_dai_sysclk(
	struct snd_soc_dai *codec_dai,
	int clk_id,
	unsigned int freq, int dir);

static int sc8803_set_dai_fmt(
	struct snd_soc_dai *codec_dai,
	unsigned int fmt);

static int sc8803_set_tdm_slot(
	struct snd_soc_dai *dai,
	unsigned int tx_mask, unsigned int rx_mask,
	int slots,
	int slot_width);

static struct snd_soc_dai_ops sc8803_dai_driver_dai_ops = {
	.startup = sc8803_dai_startup,
	.prepare = sc8803_dai_prepare,
	.hw_params = sc8803_dai_hw_params,
	.shutdown = sc8803_dai_shutdown,
	.set_sysclk = sc8803_set_dai_sysclk,
	.set_fmt = sc8803_set_dai_fmt,
	.set_tdm_slot = sc8803_set_tdm_slot
};

struct snd_soc_dai_driver sc8803_dai_driver[] = {
	{
	.name = "sc8803-codec-dai.0",
	.id = 0,
	.playback = {
		.stream_name = "sc8803.0 Playback",
		.channels_min = 2,
		.channels_max = 2,
		.rates = SC8803_SUPPORTED_RATE,
		.formats = SC8803_SUPPORTED_FMT,
	},
	.capture = {
		.stream_name = "sc8803.0 Capture",
		.channels_min = 2,
		.channels_max = 2,
		.rates = SC8803_SUPPORTED_RATE,
		.formats = SC8803_SUPPORTED_FMT,
	},
	.ops = &sc8803_dai_driver_dai_ops,
	.symmetric_rates = 1,
	},
	{
	.name = "sc8803-codec-dai.1",
	.id = 1,
	.playback = {
		.stream_name = "sc8803.1 Playback",
		.channels_min = 1,
		.channels_max = 2,
		.rates = SC8803_SUPPORTED_RATE_PCM,
		.formats = SC8803_SUPPORTED_FMT,
	},
	.capture = {
		.stream_name = "sc8803.1 Capture",
		.channels_min = 1,
		.channels_max = 2,
		.rates = SC8803_SUPPORTED_RATE_PCM,
		.formats = SC8803_SUPPORTED_FMT,
	},
	.ops = &sc8803_dai_driver_dai_ops,
	.symmetric_rates = 1,
	}
};
EXPORT_SYMBOL_GPL(sc8803_dai_driver);


static int sc8803_set_dai_sysclk(struct snd_soc_dai *codec_dai,
				int clk_id,
				unsigned int freq, int dir)
{
	return 0;
}

static int sc8803_set_dai_fmt(struct snd_soc_dai *codec_dai,
			unsigned int fmt)
{
	return 0;
}

static int sc8803_set_tdm_slot(struct snd_soc_dai *codec_dai,
			unsigned int tx_mask,
			unsigned int rx_mask,
			int slots,
			int slot_width)
{
	return 0;
}


static int sc8803_dai_startup(struct snd_pcm_substream *substream,
			struct snd_soc_dai *dai)
{
	return 0;
}

static int sc8803_dai_prepare(struct snd_pcm_substream *substream,
			struct snd_soc_dai *codec_dai)
{
	return 0;
}

static void sc8803_dai_shutdown(struct snd_pcm_substream *substream,
				struct snd_soc_dai *codec_dai)
{
	return;
}

static int sc8803_dai_hw_params(struct snd_pcm_substream *substream,
				struct snd_pcm_hw_params *hw_params,
				struct snd_soc_dai *codec_dai)
{
	return 0;
}

static unsigned int sc8803_codec_read(struct snd_soc_codec *codec,
				unsigned int reg)
{
	return 0;
}

static int sc8803_codec_write(struct snd_soc_codec *codec,
			unsigned int reg,
			unsigned int value)
{
	return 0;
}

static int sc8803_codec_probe(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

static int sc8803_codec_remove(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

static int sc8803_codec_suspend(struct snd_soc_codec *codec, pm_message_t state)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

static int sc8803_codec_resume(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

struct snd_soc_codec_driver sc8803_codec_driver = {
	.probe = sc8803_codec_probe,
	.remove = sc8803_codec_remove,
	.suspend = sc8803_codec_suspend,
	.resume = sc8803_codec_resume,
	.read = sc8803_codec_read,
	.write = sc8803_codec_write,
};

static int __devinit sc8803_codec_driver_probe(struct platform_device *pdev)
{
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	pr_info("[AUD] %s: Init codec private data..\n", __func__);
	platform_set_drvdata(pdev, NULL);
	pr_info("[AUD] %s: Register codec.\n", __func__);
	ret = snd_soc_register_codec(&pdev->dev, &sc8803_codec_driver, &sc8803_dai_driver[0], 2);
	if (ret < 0) {
		pr_debug("[AUD] %s: Error: Failed to register codec (ret = %d).\n",
			__func__,
			ret);
		snd_soc_unregister_codec(&pdev->dev);
		return ret;
	}

	return 0;
}

static int __devexit sc8803_codec_driver_remove(struct platform_device *pdev)
{
	snd_soc_unregister_codec(&pdev->dev);

	return 0;
}

static int sc8803_codec_driver_suspend(struct platform_device *pdev, pm_message_t state)
{
	return 0;
}

static int sc8803_codec_driver_resume(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver sc8803_codec_platform_driver = {
	.driver = {
		.name = "sc8803-codec",
		.owner = THIS_MODULE,
	},
	.probe = sc8803_codec_driver_probe,
	.remove = __devexit_p(sc8803_codec_driver_remove),
	.suspend = sc8803_codec_driver_suspend,
	.resume = sc8803_codec_driver_resume,
};


static int __devinit sc8803_codec_platform_driver_init(void)
{
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	ret = platform_driver_register(&sc8803_codec_platform_driver);
	if (ret != 0)
		pr_err("[AUD] Failed to register sc8803 platform driver (%d)!\n", ret);

	return ret;
}

static void __exit sc8803_codec_platform_driver_exit(void)
{
	pr_debug("[AUD] %s: Enter.\n", __func__);

	platform_driver_unregister(&sc8803_codec_platform_driver);
}


module_init(sc8803_codec_platform_driver_init);
module_exit(sc8803_codec_platform_driver_exit);

MODULE_LICENSE("GPL v2");
