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

#include "imc118.h"

#define IMC118_NBR_OF_DAI	2
#define IMC118_SUPPORTED_RATE_PCM (SNDRV_PCM_RATE_8000 | \
	SNDRV_PCM_RATE_16000)

#define IMC118_SUPPORTED_RATE (SNDRV_PCM_RATE_8000 | \
	SNDRV_PCM_RATE_16000 | SNDRV_PCM_RATE_44100 | SNDRV_PCM_RATE_48000)

#define IMC118_SUPPORTED_FMT (SNDRV_PCM_FMTBIT_S16_LE)

enum imc118_dai_direction {
	IMC118_DAI_DIRECTION_TX,
	IMC118_DAI_DIRECTION_RX
};

static int imc118_dai_startup(
	struct snd_pcm_substream *substream,
	struct snd_soc_dai *dai);

static int imc118_dai_prepare(
	struct snd_pcm_substream *substream,
	struct snd_soc_dai *dai);

static int imc118_dai_hw_params(
	struct snd_pcm_substream *substream,
	struct snd_pcm_hw_params *hw_params,
	struct snd_soc_dai *dai);

static void imc118_dai_shutdown(
	struct snd_pcm_substream *substream,
	struct snd_soc_dai *dai);

static int imc118_set_dai_sysclk(
	struct snd_soc_dai *codec_dai,
	int clk_id,
	unsigned int freq, int dir);

static int imc118_set_dai_fmt(
	struct snd_soc_dai *codec_dai,
	unsigned int fmt);

static int imc118_set_tdm_slot(
	struct snd_soc_dai *dai,
	unsigned int tx_mask, unsigned int rx_mask,
	int slots,
	int slot_width);

static struct snd_soc_dai_ops imc118_dai_driver_dai_ops = {
	.startup = imc118_dai_startup,
	.prepare = imc118_dai_prepare,
	.hw_params = imc118_dai_hw_params,
	.shutdown = imc118_dai_shutdown,
	.set_sysclk = imc118_set_dai_sysclk,
	.set_fmt = imc118_set_dai_fmt,
	.set_tdm_slot = imc118_set_tdm_slot
};

struct snd_soc_dai_driver imc118_dai_driver[] = {
	{
	.name = "imc118-codec-dai.0",
	.id = 0,
	.playback = {
		.stream_name = "imc118.0 Playback",
		.channels_min = 2,
		.channels_max = 2,
		.rates = IMC118_SUPPORTED_RATE,
		.formats = IMC118_SUPPORTED_FMT,
	},
	.capture = {
		.stream_name = "imc118.0 Capture",
		.channels_min = 2,
		.channels_max = 2,
		.rates = IMC118_SUPPORTED_RATE,
		.formats = IMC118_SUPPORTED_FMT,
	},
	.ops = &imc118_dai_driver_dai_ops,
	.symmetric_rates = 1,
	},
	{
	.name = "imc118-codec-dai.1",
	.id = 1,
	.playback = {
		.stream_name = "imc118.1 Playback",
		.channels_min = 1,
		.channels_max = 2,
		.rates = IMC118_SUPPORTED_RATE_PCM,
		.formats = IMC118_SUPPORTED_FMT,
	},
	.capture = {
		.stream_name = "imc118.1 Capture",
		.channels_min = 1,
		.channels_max = 2,
		.rates = IMC118_SUPPORTED_RATE_PCM,
		.formats = IMC118_SUPPORTED_FMT,
	},
	.ops = &imc118_dai_driver_dai_ops,
	.symmetric_rates = 1,
	}
};
EXPORT_SYMBOL_GPL(imc118_dai_driver);


static int imc118_set_dai_sysclk(struct snd_soc_dai *codec_dai,
				int clk_id,
				unsigned int freq, int dir)
{
	return 0;
}

static int imc118_set_dai_fmt(struct snd_soc_dai *codec_dai,
			unsigned int fmt)
{
	return 0;
}

static int imc118_set_tdm_slot(struct snd_soc_dai *codec_dai,
			unsigned int tx_mask,
			unsigned int rx_mask,
			int slots,
			int slot_width)
{
	return 0;
}


static int imc118_dai_startup(struct snd_pcm_substream *substream,
			struct snd_soc_dai *dai)
{
	return 0;
}

static int imc118_dai_prepare(struct snd_pcm_substream *substream,
			struct snd_soc_dai *codec_dai)
{
	return 0;
}

static void imc118_dai_shutdown(struct snd_pcm_substream *substream,
				struct snd_soc_dai *codec_dai)
{
	return;
}

static int imc118_dai_hw_params(struct snd_pcm_substream *substream,
				struct snd_pcm_hw_params *hw_params,
				struct snd_soc_dai *codec_dai)
{
	return 0;
}

static unsigned int imc118_codec_read(struct snd_soc_codec *codec,
				unsigned int reg)
{
	return 0;
}

static int imc118_codec_write(struct snd_soc_codec *codec,
			unsigned int reg,
			unsigned int value)
{
	return 0;
}

static int imc118_codec_probe(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

static int imc118_codec_remove(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

static int imc118_codec_suspend(struct snd_soc_codec *codec, pm_message_t state)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

static int imc118_codec_resume(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s: Enter (codec->name = %s).\n", __func__, codec->name);

	return 0;
}

struct snd_soc_codec_driver imc118_codec_driver = {
	.probe = imc118_codec_probe,
	.remove = imc118_codec_remove,
	.suspend = imc118_codec_suspend,
	.resume = imc118_codec_resume,
	.read = imc118_codec_read,
	.write = imc118_codec_write,
};

static int __devinit imc118_codec_driver_probe(struct platform_device *pdev)
{
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	pr_info("[AUD] %s: Init codec private data..\n", __func__);
	platform_set_drvdata(pdev, NULL);
	pr_info("[AUD] %s: Register codec.\n", __func__);
	ret = snd_soc_register_codec(&pdev->dev, &imc118_codec_driver, &imc118_dai_driver[0], 2);
	if (ret < 0) {
		pr_debug("[AUD] %s: Error: Failed to register codec (ret = %d).\n",
			__func__,
			ret);
		snd_soc_unregister_codec(&pdev->dev);
		return ret;
	}

	return 0;
}

static int __devexit imc118_codec_driver_remove(struct platform_device *pdev)
{
	snd_soc_unregister_codec(&pdev->dev);

	return 0;
}

static int imc118_codec_driver_suspend(struct platform_device *pdev, pm_message_t state)
{
	return 0;
}

static int imc118_codec_driver_resume(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver imc118_codec_platform_driver = {
	.driver = {
		.name = "imc118-codec",
		.owner = THIS_MODULE,
	},
	.probe = imc118_codec_driver_probe,
	.remove = __devexit_p(imc118_codec_driver_remove),
	.suspend = imc118_codec_driver_suspend,
	.resume = imc118_codec_driver_resume,
};


static int __devinit imc118_codec_platform_driver_init(void)
{
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	ret = platform_driver_register(&imc118_codec_platform_driver);
	if (ret != 0)
		pr_err("[AUD] Failed to register imc118 platform driver (%d)!\n", ret);

	return ret;
}

static void __exit imc118_codec_platform_driver_exit(void)
{
	pr_debug("[AUD] %s: Enter.\n", __func__);

	platform_driver_unregister(&imc118_codec_platform_driver);
}


module_init(imc118_codec_platform_driver_init);
module_exit(imc118_codec_platform_driver_exit);

MODULE_LICENSE("GPL v2");
