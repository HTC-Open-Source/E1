/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * Author: Mikko J. Lehto <mikko.lehto@symbio.com>,
 *         Mikko Sarmanne <mikko.sarmanne@symbio.com>,
 *         Jarmo K. Kuronen <jarmo.kuronen@symbio.com>,
 *         Ola Lilja <ola.o.lilja@stericsson.com>,
 *         Kristoffer Karlsson <kristoffer.karlsson@stericsson.com>
 *         for ST-Ericsson.
 *
 * License terms:
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 2 as published
 * by the Free Software Foundation.
 */

#include <linux/bitops.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/moduleparam.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/pm.h>
#include <linux/platform_device.h>
#include <linux/mutex.h>
#include <sound/core.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include <sound/initval.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/tlv.h>
#include <linux/mfd/ab8500.h>
#include <linux/mfd/abx500.h>
#include <linux/mfd/abx500/ux500_sysctrl.h>
#include <linux/mfd/dbx500-prcmu.h>
#include "ab8500_audio.h"
#ifdef CONFIG_SPI_AIC3254
#include <linux/spi/spi_aic3254.h>
#endif
#ifdef CONFIG_GPIO_TPAAMP
#include <linux/gpio.h>
#if defined(CONFIG_GPIO_TPA2081D1)
#define TPA_GPIO_SPK 207
#elif defined(CONFIG_GPIO_TPA2051D3)
#define TPA_GPIO_SPK 32
#endif
#ifdef CONFIG_GPIO_TPA2011B1
#define TPA_GPIO_EARPIECE 146
#endif
#ifdef CONFIG_GPIO_RT5501
#include <mach/rt5501.h>
#define TPA_GPIO_HEADSET 145
#define AB8505_GPIO_AUD_HP_EN				145
#define AB8505_GPIO_AUD_REC_EN				146
#define AB850X_GPIO_AUD_SPK_EN				207

#endif
#endif

#define REG_CTRLUSBUICCPUD                             0x54
#define REG_CTRLUSBUICCPUD_VAMIC12LPMODEENA_MASK       0x08

#define GPIO27_DIR_OUTPUT			0x04
#define GPIO29_DIR_OUTPUT			0x10
#define GPIO31_DIR_OUTPUT			0x40

#define AB8500_GPIO_DIR4_REG			0x13

#define AB850X_CUT1P0                                  0x10
#define AB850X_CUT1P2                                  0x12
#define AB850X_CUT2P0                                  0x20
#define AB850X_CUT3P0                                  0x30
#define AB850X_CUT3P1                                  0x31

#define AB850X_NR_OF_ANC_COEFF_BANKS		2


#define AB850X_ANC_SM_DELAY                            2000

static const u8 ADCM_ANACONF5_MASK = BIT(REG_ANACONF5_ENCPHS);
static const u8 ADCM_MUTECONF_MASK = BIT(REG_MUTECONF_MUTHSL) |
		BIT(REG_MUTECONF_MUTHSR);
static const u8 ADCM_ANACONF4_MASK = BIT(REG_ANACONF4_ENHSL) |
		BIT(REG_ANACONF4_ENHSR);
static unsigned int adcm_anaconf5, adcm_muteconf, adcm_anaconf4;
static int adcm = AB850X_AUDIO_ADCM_NORMAL;

struct soc_smra_control {
	unsigned int *reg;
	const unsigned int rcount, count, invert;
	long min, max;
	const char **texts;
	long *values;
};

static long sid_fir_cache[REG_SID_FIR_COEFFS];

static long anc_fir_cache[REG_ANC_FIR_COEFFS];
static long anc_iir_cache[REG_ANC_IIR_COEFFS];

struct ab850x_codec_drvdata {
	enum ab850x_audio_chipid chipid;
#ifdef CONFIG_GPIO_RT5501 
	unsigned int ext_hset_enable;
#endif 
};

static int ab850x_codec_read_reg(struct snd_soc_codec *codec,
		unsigned int bank, unsigned int reg)
{
	u8 value;
	int status = abx500_get_register_interruptible(
			codec->dev, bank, reg, &value);

	if (status < 0) {
		pr_err("[AUD] %s: Register (%02x:%02x) read failed (%d).\n",
			__func__, (u8)bank, (u8)reg, status);
	} else {
		pr_debug("[AUD] Read 0x%02x from register %02x:%02x\n",
			(u8)value, (u8)bank, (u8)reg);
		status = value;
	}

	return status;
}

static int ab850x_codec_write_reg(struct snd_soc_codec *codec,
		unsigned int bank, unsigned int reg, unsigned int value)
{
	int status = abx500_set_register_interruptible(
		codec->dev, bank, reg, value);

	if (status < 0) {
		pr_err("[AUD] %s: Register (%02x:%02x) write failed (%d).\n",
			__func__, (u8)bank, (u8)reg, status);
	} else {
		pr_debug("[AUD] Wrote 0x%02x into register %02x:%02x\n",
			(u8)value, (u8)bank, (u8)reg);
	}

	return status;
}

static unsigned int ab850x_codec_read_reg_audio(struct snd_soc_codec *codec,
		unsigned int reg)
{
	u8 *cache = codec->reg_cache;

	if (reg >= codec->reg_size) {
		pr_err("%s: Register (%02x:%02x) read failed.\n", __func__,
				AB8500_AUDIO, (u8)reg);
		return -EIO;
	}

	if (codec->volatile_register(codec, reg))
		return ab850x_codec_read_reg(codec, AB8500_AUDIO, reg);

	return cache[reg];
}

static int ab850x_codec_write_reg_audio(struct snd_soc_codec *codec,
		unsigned int reg, unsigned int value)
{
	int status;
	u8 *cache = codec->reg_cache;

	if (reg >= codec->reg_size) {
		pr_err("%s: Register (%02x:%02x) write failed.\n", __func__,
				AB8500_AUDIO, (u8)reg);
		return -EIO;
	}

	status = ab850x_codec_write_reg(codec, AB8500_AUDIO, reg, value);
	if (status >= 0)
		cache[reg] = value;

	return status;
}

int snd_soc_info_s(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_info *uinfo)
{
	struct soc_smra_control *smra =
		(struct soc_smra_control *)kcontrol->private_value;
	uinfo->type = SNDRV_CTL_ELEM_TYPE_INTEGER;
	uinfo->count = smra->count;
	uinfo->value.integer.min = smra->min;
	uinfo->value.integer.max = smra->max;

	return 0;
}

int snd_soc_get_smr(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	struct soc_smra_control *smra =
		(struct soc_smra_control *)kcontrol->private_value;
	unsigned int *reg = smra->reg;
	unsigned int rcount = smra->rcount;
	long min = smra->min;
	long max = smra->max;
	unsigned int invert = smra->invert;
	unsigned long mask = abs(min) | abs(max);
	long value = 0;
	int i, rvalue;

	for (i = 0; i < rcount; i++) {
		rvalue = snd_soc_read(codec, reg[i]) & REG_MASK_ALL;
		value |= rvalue << (8 * (rcount - i - 1));
	}
	value &= mask;
	if (min < 0 && value > max)
		value |= ~mask;
	if (invert)
		value = ~value;
	ucontrol->value.integer.value[0] = value;

	return 0;
}

int snd_soc_put_smr(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	struct soc_smra_control *smra =
		(struct soc_smra_control *)kcontrol->private_value;
	unsigned int *reg = smra->reg;
	unsigned int rcount = smra->rcount;
	long min = smra->min;
	long max = smra->max;
	unsigned int invert = smra->invert;
	unsigned long mask = abs(min) | abs(max);
	long value = ucontrol->value.integer.value[0];
	int i, rvalue, err;

	if (invert)
		value = ~value;
	if (value > max)
		value = max;
	else if (value < min)
		value = min;
	value &= mask;
	for (i = 0; i < rcount; i++) {
		rvalue = (value >> (8 * (rcount - i - 1))) & REG_MASK_ALL;
		err = snd_soc_write(codec, reg[i], rvalue);
		if (err < 0)
			return 0;
	}

	return 1;
}

static int snd_soc_get_sa(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct soc_smra_control *smra =
		(struct soc_smra_control *)kcontrol->private_value;
	long *values = smra->values;
	unsigned int count = smra->count;
	unsigned int idx;

	for (idx = 0; idx < count; idx++)
		ucontrol->value.integer.value[idx] = values[idx];

	return 0;
}

static int snd_soc_put_sa(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct soc_smra_control *smra =
			(struct soc_smra_control *) kcontrol->private_value;
	long *values = smra->values;
	unsigned int count = smra->count;
	long min = smra->min;
	long max = smra->max;
	unsigned int idx;
	long value;

	for (idx = 0; idx < count; idx++) {
		value = ucontrol->value.integer.value[idx];
		if (value > max)
			value = max;
		else if (value < min)
			value = min;
		values[idx] = value;
	}

	return 0;
}

int snd_soc_get_enum_strobe(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	unsigned int reg = e->reg;
	unsigned int bit = e->shift_l;
	unsigned int invert = e->shift_r != 0;
	unsigned int value = snd_soc_read(codec, reg) & BIT(bit);

	if (bit != 0 && value != 0)
		value = value >> bit;
	ucontrol->value.enumerated.item[0] = value ^ invert;

	return 0;
}

int snd_soc_put_enum_strobe(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	struct soc_enum *e = (struct soc_enum *)kcontrol->private_value;
	unsigned int reg = e->reg;
	unsigned int bit = e->shift_l;
	unsigned int invert = e->shift_r != 0;
	unsigned int strobe = ucontrol->value.enumerated.item[0] != 0;
	unsigned int val = (strobe ^ invert) ? BIT(bit) : REG_MASK_NONE;

	if (snd_soc_update_bits(codec, reg, BIT(bit), val) == 0)
		return 0;
	return snd_soc_update_bits(codec, reg, BIT(bit), ~val);
}

static const char * const enum_ena_dis[] = {"Enabled", "Disabled"};
static const char * const enum_dis_ena[] = {"Disabled", "Enabled"};
static const char * const enum_rdy_apl[] = {"Ready", "Apply"};

static int sid_apply_control_put(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec;
	unsigned int param, sidconf;
	int ret = 0;

	pr_debug("[AUD] %s: Enter\n", __func__);

	if (ucontrol->value.integer.value[0] != 1) {
		pr_err("[AUD] %s: ERROR: This control supports 'Apply' only!\n",
			__func__);
		return -EIO;
	}

	codec = snd_kcontrol_chip(kcontrol);

	mutex_lock(&codec->mutex);

	sidconf = snd_soc_read(codec, REG_SIDFIRCONF);
	if (((sidconf & BIT(REG_SIDFIRCONF_FIRSIDBUSY)) != 0)) {
		if ((sidconf & BIT(REG_SIDFIRCONF_ENFIRSIDS)) == 0) {
			 
			pr_warning("[AUD] %s: Sidetone busy while off. Resetting...\n", 
				__func__);
			snd_soc_update_bits(codec, REG_SIDFIRADR,
				BIT(REG_SIDFIRADR_FIRSIDSET),
				BIT(REG_SIDFIRADR_FIRSIDSET));
			snd_soc_update_bits(codec, REG_SIDFIRADR,
				BIT(REG_SIDFIRADR_FIRSIDSET), 0);
		}
		ret = -EBUSY;
		goto out;
	}

	snd_soc_write(codec, REG_SIDFIRADR, REG_MASK_NONE);

	for (param = 0; param < REG_SID_FIR_COEFFS; param++) {
		snd_soc_write(codec, REG_SIDFIRCOEF1,
			sid_fir_cache[param] >> 8 & REG_MASK_ALL);
		snd_soc_write(codec, REG_SIDFIRCOEF2,
			sid_fir_cache[param] & REG_MASK_ALL);
	}

	snd_soc_update_bits(codec, REG_SIDFIRADR, BIT(REG_SIDFIRADR_FIRSIDSET),
		BIT(REG_SIDFIRADR_FIRSIDSET));
	snd_soc_update_bits(codec, REG_SIDFIRADR, BIT(REG_SIDFIRADR_FIRSIDSET),
		REG_MASK_NONE);

	ret = 1;
out:
	mutex_unlock(&codec->mutex);

	pr_debug("[AUD] %s: Exit\n", __func__);

	return ret;
}

static int digital_mute_control_get(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	unsigned int value;

	value = snd_soc_read(codec, REG_DAPATHENA);

	ucontrol->value.enumerated.item[0] =
			(value & (BIT(REG_DAPATHENA_ENDA1) |
				BIT(REG_DAPATHENA_ENDA2) |
				BIT(REG_DAPATHENA_ENDA3) |
				BIT(REG_DAPATHENA_ENDA4))) > 0;

	return 0;
}

static int digital_mute_control_put(struct snd_kcontrol *kcontrol,
		struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	unsigned int mask = BIT(REG_DAPATHENA_ENDA1) |
		BIT(REG_DAPATHENA_ENDA2) | BIT(REG_DAPATHENA_ENDA3) |
		BIT(REG_DAPATHENA_ENDA4);
	unsigned int val;
	int ret;

	if (ucontrol->value.enumerated.item[0] != 0)
		val = mask;
	else
		val = 0;

	ret = snd_soc_update_bits(codec, REG_DAPATHENA, mask, val);

	if (ret < 0) {
		pr_err("[AUD] %s: ERROR: Failed to change digital mute (%d)!\n",
		__func__, ucontrol->value.enumerated.item[0]);
		return 0;
	}

	pr_debug("[AUD] %s: Digital mute set to %d\n",
		__func__, ucontrol->value.enumerated.item[0]);

	return 1;
}

static int if0_fifo_enable_control_get(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	unsigned int value;

	value = snd_soc_read(codec, REG_DIGIFCONF3);
	ucontrol->value.integer.value[0] =
		value & BIT(REG_DIGIFCONF3_IF0BFIFOEN);

	return 0;
}

static int if0_fifo_enable_control_put(struct snd_kcontrol *kcontrol,
	struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);
	unsigned int mask, val;

	int ret;

	mask = BIT(REG_DIGIFCONF3_IF0BFIFOEN);

	if (ucontrol->value.integer.value[0] != 0) {
		val = mask;
		pr_debug("[AUD] %s: IF0 FIFO disable: override APE OPP\n", __func__);
		ret = prcmu_qos_lpa_override(true);
	} else {
		val = 0;

		pr_debug("[AUD] %s: IF0 FIFO disable: restore APE OPP\n", __func__);
		ret = prcmu_qos_lpa_override(false);
	}
	if (ret < 0) {
		pr_err("[AUD] %s: ERROR: Failed to modify APE OPP (%ld)!\n",
			__func__, ucontrol->value.integer.value[0]);
		return 0;
	}

	ret = snd_soc_update_bits(codec, REG_DIGIFCONF3, mask, val);

	if (ret < 0) {
		pr_err("[AUD] %s: ERROR: Failed to change burst-mode (%ld)!\n",
			__func__, ucontrol->value.integer.value[0]);
		return 0;
	}

	return 1;
}

static int chipid_control_get(struct snd_kcontrol *kcontrol,
			   struct snd_ctl_elem_value *ucontrol)
{
	struct snd_soc_codec *codec = snd_kcontrol_chip(kcontrol);

	ucontrol->value.enumerated.item[0] = ab850x_audio_get_chipid(codec);

	return 0;
}

static const char * const enum_chipid[] = {
	"Unknown",
	"AB8500",
	"AB8505_V1", "AB8505_V2", "AB8505_V3"
};
static SOC_ENUM_SINGLE_EXT_DECL(soc_enum_chipid, enum_chipid);

static struct snd_kcontrol_new chipid_control = \
	SOC_ENUM_EXT("ChipId", soc_enum_chipid, chipid_control_get, NULL);


enum control_inversion {
	NORMAL = 0,
	INVERT = 1
};


static const struct soc_enum enum_headset_left = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_headset_left_mux =
				SOC_DAPM_ENUM_VIRT("Headset Left",
				enum_headset_left);

static const struct soc_enum enum_headset_right = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_headset_right_mux =
				SOC_DAPM_ENUM_VIRT("Headset Right",
				enum_headset_right);

static const struct soc_enum enum_usbheadset_left = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_usbheadset_left_mux =
		SOC_DAPM_ENUM_VIRT("USB Headset Left", enum_usbheadset_left);

static const struct soc_enum enum_usbheadset_right = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_usbheadset_right_mux =
		SOC_DAPM_ENUM_VIRT("USB Headset Right", enum_usbheadset_right);

static const struct soc_enum enum_ck_left = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_ck_left_mux =
		SOC_DAPM_ENUM_VIRT("Carkit Left", enum_ck_left);

static const struct soc_enum enum_ck_right = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_ck_right_mux =
		SOC_DAPM_ENUM_VIRT("Carkit Right", enum_ck_right);

static const struct soc_enum enum_da7toda1 = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_da7toda1_mux =
		SOC_DAPM_ENUM_VIRT("DA7 to DA1", enum_da7toda1);

static const struct soc_enum enum_da7toda3 = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_da7toda3_mux =
		SOC_DAPM_ENUM_VIRT("DA7 to DA3", enum_da7toda3);

static const struct soc_enum enum_da8toda2 = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_da8toda2_mux =
		SOC_DAPM_ENUM_VIRT("DA8 to DA2", enum_da8toda2);

static const struct soc_enum enum_da8toda4 = SOC_ENUM_SINGLE(0, 0, 2,
		enum_dis_ena);
static const struct snd_kcontrol_new dapm_da8toda4_mux =
		SOC_DAPM_ENUM_VIRT("DA8 to DA4", enum_da8toda4);


static const struct soc_enum enum_ear = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_ear_mux =
				SOC_DAPM_ENUM_VIRT("Earpiece", enum_ear);

static const char * const enum_ear_lineout_source[] = {"Headset Left", "IHF Left"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ear_lineout_source, REG_DMICFILTCONF,
			REG_DMICFILTCONF_DA3TOEAR, enum_ear_lineout_source);
static const struct snd_kcontrol_new dapm_ear_lineout_source[] = {
	SOC_DAPM_ENUM("Earpiece or LineOut Mono Source",
			dapm_enum_ear_lineout_source),
};


#ifdef CONFIG_GPIO_RT5501 
static const char * const enum_lineout_source_left[] = {"Earpiece",
				"Headset Left"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_lineout_source_left, REG_ANACONF5,
		REG_ANACONF5_HSLDACTOLOL, enum_lineout_source_left);
static const struct snd_kcontrol_new dapm_lineout_source_left[] = {
	SOC_DAPM_ENUM("LineOut Source Left", dapm_enum_lineout_source_left),
};

static const char * const enum_lineout_source_right[] = {"Earpiece",
				"Headset Right"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_lineout_source_right, REG_ANACONF5,
	REG_ANACONF5_HSRDACTOLOR, enum_lineout_source_right);
static const struct snd_kcontrol_new dapm_lineout_source_right[] = {
	SOC_DAPM_ENUM("LineOut Source Right", dapm_enum_lineout_source_right),
};
#else
static const char * const enum_lineout_source[] = {"Mono Path", "Stereo Path"};
static SOC_ENUM_DOUBLE_DECL(dapm_enum_lineout_source, REG_ANACONF5,
			REG_ANACONF5_HSLDACTOLOL, REG_ANACONF5_HSRDACTOLOR,
			enum_lineout_source);
static const struct snd_kcontrol_new dapm_lineout_source[] = {
	SOC_DAPM_ENUM("LineOut Source", dapm_enum_lineout_source),
};
#endif

static const struct soc_enum enum_lineout_left = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_lineout_left_mux =
				SOC_DAPM_ENUM_VIRT("LineOut Left", enum_lineout_left);

static const struct soc_enum enum_lineout_right = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_lineout_right_mux =
				SOC_DAPM_ENUM_VIRT("LineOut Right", enum_lineout_right);

static const char * const enum_ihf_or_lineout_select_sel[] = {"IHF", "LineOut"};
static const struct soc_enum enum_ihf_or_lineout_select = SOC_ENUM_SINGLE(0, 0,
				2, enum_ihf_or_lineout_select_sel);
static const struct snd_kcontrol_new dapm_ihf_or_lineout_select_mux =
				SOC_DAPM_ENUM_VIRT("IHF or LineOut Select",
					enum_ihf_or_lineout_select);


static const struct soc_enum enum_ihf_left = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_ihf_left_mux =
				SOC_DAPM_ENUM_VIRT("IHF Left", enum_ihf_left);

static const struct soc_enum enum_ihf_right = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_ihf_right_mux =
				SOC_DAPM_ENUM_VIRT("IHF Right", enum_ihf_right);

static const char * const enum_ihfx_sel[] = {"Audio Path", "ANC"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ihfl_sel, REG_DIGMULTCONF2,
			REG_DIGMULTCONF2_HFLSEL, enum_ihfx_sel);
static const struct snd_kcontrol_new dapm_ihfl_select[] = {
	SOC_DAPM_ENUM("IHF Left Source", dapm_enum_ihfl_sel),
};

static SOC_ENUM_SINGLE_DECL(dapm_enum_ihfr_sel, REG_DIGMULTCONF2,
			REG_DIGMULTCONF2_HFRSEL, enum_ihfx_sel);
static const struct snd_kcontrol_new dapm_ihfr_select[] = {
	SOC_DAPM_ENUM("IHF Right Source", dapm_enum_ihfr_sel),
};

static const struct soc_enum enum_ad1_to_ihf_left = SOC_ENUM_SINGLE(0, 0, 2,
			enum_dis_ena);
static const struct snd_kcontrol_new dapm_ad1_to_ihf_left_mux =
	SOC_DAPM_ENUM_VIRT("AD1 to IHF Left", enum_ad1_to_ihf_left);

static const struct soc_enum enum_ad2_to_ihf_right = SOC_ENUM_SINGLE(0, 0, 2,
			enum_dis_ena);
static const struct snd_kcontrol_new dapm_ad2_to_ihf_right_mux =
	SOC_DAPM_ENUM_VIRT("AD2 to IHF Right", enum_ad2_to_ihf_right);

static const char * const enum_da_hfr_sel[] = {"DA4", "DA1"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_da_hfr_sel, REG_PDMCTRL,
		REG_PDMCTRL_D1TOHFR, enum_da_hfr_sel);
static const struct snd_kcontrol_new dapm_da_hfr_select[] = {
	SOC_DAPM_ENUM("IHF Right Select", dapm_enum_da_hfr_sel),
};

static const char * const enum_da_hfl_sel_v1[] = {"DA3", "DA5"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_da_hfl_sel_v1, REG_PDMCTRL,
		REG_PDMCTRL_D5TOHFL, enum_da_hfl_sel_v1);
static const struct snd_kcontrol_new dapm_da_hfl_select_v1[] = {
	SOC_DAPM_ENUM("IHF Left Select", dapm_enum_da_hfl_sel_v1),
};

static const char * const enum_da_hfl_sel_v2[] = {"DA3", "DA6"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_da_hfl_sel_v2, REG_PDMCTRL,
		REG_PDMCTRL_D6TOHFL, enum_da_hfl_sel_v2);
static const struct snd_kcontrol_new dapm_da_hfl_select_v2[] = {
	SOC_DAPM_ENUM("IHF Left Select", dapm_enum_da_hfl_sel_v2),
};

static const char * const enum_hfr2_sel[] = {"IHF Right", "EPWM 1"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_hfr2_sel, REG_EPWM1CONF,
		REG_EPWM1CONF_TOHFR, enum_hfr2_sel);
static const struct snd_kcontrol_new dapm_hfr2_select[] = {
	SOC_DAPM_ENUM("IHF Right Select 2", dapm_enum_hfr2_sel),
};

static const char * const enum_hfl2_sel[] = {"IHF Left", "EPWM 2"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_hfl2_sel, REG_EPWM2CONF,
		REG_EPWM2CONF_TOHFL, enum_hfl2_sel);
static const struct snd_kcontrol_new dapm_hfl2_select[] = {
	SOC_DAPM_ENUM("IHF Left Select 2", dapm_enum_hfl2_sel),
};


static const struct soc_enum enum_mic1 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_mic1_mux =
				SOC_DAPM_ENUM_VIRT("Mic 1", enum_mic1);

static const char * const enum_mic1ab_sel[] = {"Mic 1A", "Mic 1B"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_mic1ab_sel, REG_ANACONF3,
			REG_ANACONF3_MIC1SEL, enum_mic1ab_sel);
static const struct snd_kcontrol_new dapm_mic1ab_select[] = {
	SOC_DAPM_ENUM("Mic 1A or 1B Select", dapm_enum_mic1ab_sel),
};

static const char * const enum_ad3_sel[] = {"Mic 1", "DMic 3"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ad3_sel, REG_DIGMULTCONF1,
			REG_DIGMULTCONF1_AD3SEL, enum_ad3_sel);
static const struct snd_kcontrol_new dapm_ad3_select[] = {
	SOC_DAPM_ENUM("AD 3 Select", dapm_enum_ad3_sel),
};

static const char * const enum_ad6_sel[] = {"Mic 1", "DMic 6"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ad6_sel, REG_DIGMULTCONF1,
			REG_DIGMULTCONF1_AD6SEL, enum_ad6_sel);
static const struct snd_kcontrol_new dapm_ad6_select[] = {
	SOC_DAPM_ENUM("AD 6 Select", dapm_enum_ad6_sel),
};


static const struct soc_enum enum_mic2 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_mic2_mux =
				SOC_DAPM_ENUM_VIRT("Mic 2", enum_mic2);

static const char * const enum_ad5_sel[] = {"Mic 2", "DMic 5"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ad5_sel, REG_DIGMULTCONF1,
			REG_DIGMULTCONF1_AD5SEL, enum_ad5_sel);
static const struct snd_kcontrol_new dapm_ad5_select[] = {
	SOC_DAPM_ENUM("AD 5 Select", dapm_enum_ad5_sel),
};


static const struct soc_enum enum_linl = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_linl_mux =
				SOC_DAPM_ENUM_VIRT("LineIn Left", enum_linl);

static const struct snd_kcontrol_new dapm_linl_mute[] = {
	SOC_DAPM_SINGLE("Capture Switch", REG_ANACONF2, REG_ANACONF2_MUTLINL,
		1, 1),
};

static const char * const enum_ad1_sel[] = {"LineIn Left", "DMic 1"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ad1_sel, REG_DIGMULTCONF1,
			REG_DIGMULTCONF1_AD1SEL, enum_ad1_sel);
static const struct snd_kcontrol_new dapm_ad1_select[] = {
	SOC_DAPM_ENUM("AD 1 Select", dapm_enum_ad1_sel),
};

static const struct soc_enum enum_linr = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_linr_mux =
				SOC_DAPM_ENUM_VIRT("LineIn Right", enum_linr);

static const struct snd_kcontrol_new dapm_linr_mute[] = {
	SOC_DAPM_SINGLE("Capture Switch", REG_ANACONF2, REG_ANACONF2_MUTLINR, 1,
		1),
};

static const char * const enum_mic2lr_sel[] = {"Mic 2", "LineIn Right"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_mic2lr_sel, REG_ANACONF3,
			REG_ANACONF3_LINRSEL, enum_mic2lr_sel);
static const struct snd_kcontrol_new dapm_mic2lr_select[] = {
	SOC_DAPM_ENUM("Mic 2 or LINR Select", dapm_enum_mic2lr_sel),
};

static const char * const enum_ad2_sel[] = {"LineIn Right", "DMic 2"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_ad2_sel, REG_DIGMULTCONF1,
			REG_DIGMULTCONF1_AD2SEL, enum_ad2_sel);
static const struct snd_kcontrol_new dapm_ad2_select[] = {
	SOC_DAPM_ENUM("AD 2 Select", dapm_enum_ad2_sel),
};

static const struct soc_enum enum_linl_to_hs_left = SOC_ENUM_SINGLE(0, 0, 2,
			enum_dis_ena);
static const struct snd_kcontrol_new dapm_linl_to_hs_left_mux =
	SOC_DAPM_ENUM_VIRT("LineIn Left to Headset Left", enum_linl_to_hs_left);

static const struct soc_enum enum_linr_to_hs_right = SOC_ENUM_SINGLE(0, 0, 2,
			enum_dis_ena);
static const struct snd_kcontrol_new dapm_linr_to_hs_right_mux =
	SOC_DAPM_ENUM_VIRT("LineIn Right to Headset Right", enum_linr_to_hs_right);



static const struct soc_enum enum_dmic1 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_dmic1_mux =
				SOC_DAPM_ENUM_VIRT("DMic 1", enum_dmic1);

static const struct soc_enum enum_dmic2 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_dmic2_mux =
				SOC_DAPM_ENUM_VIRT("DMic 2", enum_dmic2);

static const struct soc_enum enum_dmic3 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_dmic3_mux =
				SOC_DAPM_ENUM_VIRT("DMic 3", enum_dmic3);

static const struct soc_enum enum_dmic4 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_dmic4_mux =
				SOC_DAPM_ENUM_VIRT("DMic 4", enum_dmic4);

static const struct soc_enum enum_dmic5 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_dmic5_mux =
				SOC_DAPM_ENUM_VIRT("DMic 5", enum_dmic5);

static const struct soc_enum enum_dmic6 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_dmic6_mux =
				SOC_DAPM_ENUM_VIRT("DMic 6", enum_dmic6);

static const char * const enum_usbmic_sel[] = {"None",
		"USBSWCAP", "USB DP", "USB ID"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_usbmic_sel, REG_EARGAINMICSEL,
		REG_EARGAINMICSEL_USBMICSEL_SHIFT, enum_usbmic_sel);
static const struct snd_kcontrol_new dapm_usbmic_select[] = {
	SOC_DAPM_ENUM("USB Mic Source", dapm_enum_usbmic_sel),
};


static const char * const enum_anc_in_sel[] = {"Mic 1 / DMic 6", "Mic 2 / DMic 5"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_anc_in_sel, REG_DMICFILTCONF,
			REG_DMICFILTCONF_ANCINSEL, enum_anc_in_sel);
static const struct snd_kcontrol_new dapm_anc_in_select[] = {
	SOC_DAPM_ENUM("ANC Source", dapm_enum_anc_in_sel),
};

static SOC_ENUM_SINGLE_DECL(dapm_enum_anc_enable, REG_ANCCONF1,
			REG_ANCCONF1_ENANC, enum_dis_ena);
static const struct snd_kcontrol_new dapm_anc_enable[] = {
	SOC_DAPM_ENUM("ANC", dapm_enum_anc_enable),
};

static const struct snd_kcontrol_new dapm_anc_ear_mute[] = {
	SOC_DAPM_SINGLE("Playback Switch", REG_DIGMULTCONF1,
			REG_DIGMULTCONF1_ANCSEL, 1, NORMAL),
};


static const char * const enum_stfir1_in_sel[] = {
	"LineIn Left", "LineIn Right", "Mic 1", "Headset Left"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_stfir1_in_sel, REG_DIGMULTCONF2,
			REG_DIGMULTCONF2_FIRSID1SEL, enum_stfir1_in_sel);
static const struct snd_kcontrol_new dapm_stfir1_in_select[] = {
	SOC_DAPM_ENUM("Sidetone Left Source", dapm_enum_stfir1_in_sel),
};

static const struct soc_enum enum_stfir1_ena = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_stfir1_ena =
				SOC_DAPM_ENUM_VIRT("Sidetone Left", enum_stfir1_ena);


static const char * const enum_stfir2_in_sel[] = {
	"LineIn Right", "Mic 1", "DMic 4", "Headset Right"};
static SOC_ENUM_SINGLE_DECL(dapm_enum_stfir2_in_sel, REG_DIGMULTCONF2,
			REG_DIGMULTCONF2_FIRSID2SEL, enum_stfir2_in_sel);
static const struct snd_kcontrol_new dapm_stfir2_in_select[] = {
	SOC_DAPM_ENUM("Sidetone Right Source", dapm_enum_stfir2_in_sel),
};

static const struct soc_enum enum_stfir2_ena = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_stfir2_ena =
			SOC_DAPM_ENUM_VIRT("Sidetone Right", enum_stfir2_ena);


static const struct soc_enum enum_vibra1 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_vibra1_mux =
				SOC_DAPM_ENUM_VIRT("Vibra 1", enum_vibra1);

static const struct soc_enum enum_vibra2 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_vibra2_mux =
				SOC_DAPM_ENUM_VIRT("Vibra 2", enum_vibra2);

static const char * const enum_pwm2vibx[] = {"Audio Path", "PWM Generator"};

static SOC_ENUM_SINGLE_DECL(dapm_enum_pwm2vib1, REG_PWMGENCONF1,
			REG_PWMGENCONF1_PWMTOVIB1, enum_pwm2vibx);

static const struct snd_kcontrol_new dapm_pwm2vib1[] = {
	SOC_DAPM_ENUM("Vibra 1 Controller", dapm_enum_pwm2vib1),
};

static SOC_ENUM_SINGLE_DECL(dapm_enum_pwm2vib2, REG_PWMGENCONF1,
			REG_PWMGENCONF1_PWMTOVIB2, enum_pwm2vibx);

static const struct snd_kcontrol_new dapm_pwm2vib2[] = {
	SOC_DAPM_ENUM("Vibra 2 Controller", dapm_enum_pwm2vib2),
};

static const struct soc_enum enum_epwm1 = SOC_ENUM_SINGLE(0, 0, 2,
						enum_dis_ena);
static const struct snd_kcontrol_new dapm_epwm1_mux =
				SOC_DAPM_ENUM_VIRT("EPWM 1", enum_epwm1);
static const struct soc_enum enum_epwm2 = SOC_ENUM_SINGLE(0, 0, 2,
						enum_dis_ena);
static const struct snd_kcontrol_new dapm_epwm2_mux =
				SOC_DAPM_ENUM_VIRT("EPWM 2", enum_epwm2);

static const struct soc_enum enum_pdm1 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_pdm1_mux =
				SOC_DAPM_ENUM_VIRT("PDM 1", enum_pdm1);
static const struct soc_enum enum_pdm2 = SOC_ENUM_SINGLE(0, 0, 2, enum_dis_ena);
static const struct snd_kcontrol_new dapm_pdm2_mux =
				SOC_DAPM_ENUM_VIRT("PDM 2", enum_pdm2);
#ifdef CONFIG_GPIO_RT5501 
static const struct soc_enum enum_exthsetleft = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_exthsetleft_mux =
				SOC_DAPM_ENUM_VIRT("Ext Headset Left",
						enum_exthsetleft);

static const struct soc_enum enum_exthsetright = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_exthsetright_mux =
				SOC_DAPM_ENUM_VIRT("Ext Headset Right",
					enum_exthsetright);

static const struct soc_enum enum_extear = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_extear_mux =
				SOC_DAPM_ENUM_VIRT("Ext Earpiece", enum_extear);

static const struct soc_enum enum_extihf = SOC_ENUM_SINGLE(0, 0, 2,
				enum_dis_ena);
static const struct snd_kcontrol_new dapm_extihf_mux =
				SOC_DAPM_ENUM_VIRT("Ext IHF", enum_extihf);

#endif 
#ifdef CONFIG_GPIO_RT5501 
static int exthset_control_event(struct snd_soc_dapm_widget *w,
		struct snd_kcontrol *kcontrol, int event)
{
	struct ab850x_codec_drvdata *drvdata;
	int ret;

	drvdata = snd_soc_codec_get_drvdata(w->codec);

	if (SND_SOC_DAPM_EVENT_ON(event)) {
		drvdata->ext_hset_enable++;
		if (drvdata->ext_hset_enable > 1)
			return 0;
		printk("[AUD]: Headset  amp ---> on !\n");
        pr_debug("[AUD] %s(), event: %d, on\n", __func__, event);
       	if(query_rt5501())
            set_rt5501_amp(1);
		ret = gpio_direction_output(AB8505_GPIO_AUD_HP_EN, 1);
	} else {
		drvdata->ext_hset_enable--;
		if (drvdata->ext_hset_enable > 0)
			return 0;
		ret = gpio_direction_output(AB8505_GPIO_AUD_HP_EN, 0);
     	printk("[AUD]: Headset  amp ---> off !\n");
        pr_debug("[AUD] %s(), event: %d, off\n", __func__, event);
        if(query_rt5501())
            set_rt5501_amp(0);
	}
	if (ret < 0) {
		pr_err("%s: Failed to %s external headset!\n", __func__,
			enum_dis_ena[(SND_SOC_DAPM_EVENT_ON(event) != 0)]);
		return ret;
	}

	return 0;
}

static int extear_control_event(struct snd_soc_dapm_widget *w,
		struct snd_kcontrol *kcontrol, int event)
{
	int ret;

	if (SND_SOC_DAPM_EVENT_ON(event)) {
		ret = gpio_direction_output(AB8505_GPIO_AUD_REC_EN, 1);
	} else {
		ret = gpio_direction_output(AB8505_GPIO_AUD_REC_EN, 0);
	}
	if (ret < 0) {
		pr_err("%s: Failed to %s external earpiece!\n", __func__,
			enum_dis_ena[(SND_SOC_DAPM_EVENT_ON(event) != 0)]);
		return ret;
	}

	return 0;
}

static int extihf_control_event(struct snd_soc_dapm_widget *w,
		struct snd_kcontrol *kcontrol, int event)
{
	int ret;

	if (SND_SOC_DAPM_EVENT_ON(event)) {
		ret = gpio_direction_output(AB850X_GPIO_AUD_SPK_EN, 1);
	} else {
		ret = gpio_direction_output(AB850X_GPIO_AUD_SPK_EN, 0);
	}
	if (ret < 0) {
		pr_err("%s: Failed to %s external speaker!\n", __func__,
			enum_dis_ena[(SND_SOC_DAPM_EVENT_ON(event) != 0)]);
		return ret;
	}

	return 0;
}
#endif 

static int stfir_enable;
static int stfir_enable_event(struct snd_soc_dapm_widget *w,
		struct snd_kcontrol *kcontrol, int event)
{
	struct snd_soc_codec *codec = w->codec;
	switch (event) {
	case SND_SOC_DAPM_PRE_PMU:
		if (!stfir_enable)
			snd_soc_update_bits(codec, REG_SIDFIRCONF,
				BIT(REG_SIDFIRCONF_ENFIRSIDS),
				BIT(REG_SIDFIRCONF_ENFIRSIDS));
		stfir_enable++;
		break;
	case SND_SOC_DAPM_PRE_PMD:
		stfir_enable--;
		if (!stfir_enable)
			snd_soc_update_bits(codec, REG_SIDFIRCONF,
				BIT(REG_SIDFIRCONF_ENFIRSIDS), 0);
		break;
	}
	return 0;
}

static int linein_enable_event(struct snd_soc_dapm_widget *w,
		struct snd_kcontrol *kcontrol, int event)
{
	switch (event) {
	case SND_SOC_DAPM_POST_PMU:
	case SND_SOC_DAPM_POST_PMD:
		msleep(LINEIN_RAMP_DELAY);
		break;
	}
	return 0;
}

static const struct snd_soc_dapm_widget ab850x_dapm_widgets[] = {

	

	SND_SOC_DAPM_INPUT("ADC Input"),
	SND_SOC_DAPM_ADC("ADC", "ab850x_0c", SND_SOC_NOPM, 0, 0),

	SND_SOC_DAPM_DAC("DAC", "ab850x_0p", SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_OUTPUT("DAC Output"),

	SND_SOC_DAPM_AIF_IN("DA_IN1", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN2", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN3", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN4", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN5", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN6", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN7", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_IN("DA_IN8", "ab850x_0p", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("AD_OUT1", "ab850x_0c", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("AD_OUT2", "ab850x_0c", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("AD_OUT3", "ab850x_0c", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("AD_OUT4", "ab850x_0c", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("AD_OUT57", "ab850x_0c", 0, SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_AIF_OUT("AD_OUT68", "ab850x_0c", 0, SND_SOC_NOPM, 0, 0),

	

	SND_SOC_DAPM_SUPPLY("Charge Pump", REG_ANACONF5, REG_ANACONF5_ENCPHS,
			NORMAL, NULL, 0),

	SND_SOC_DAPM_DAC("DA1 Enable", "ab850x_0p",
			REG_DAPATHENA, REG_DAPATHENA_ENDA1, 0),
	SND_SOC_DAPM_DAC("DA2 Enable", "ab850x_0p",
			REG_DAPATHENA, REG_DAPATHENA_ENDA2, 0),

	SND_SOC_DAPM_MUX("Headset Left",
			SND_SOC_NOPM, 0, 0, &dapm_headset_left_mux),
	SND_SOC_DAPM_MUX("Headset Right",
			SND_SOC_NOPM, 0, 0, &dapm_headset_right_mux),

	SND_SOC_DAPM_SUPPLY("CPLowFreqLimEn", REG_DAPATHCONF, REG_DAPATHCONF_CPLOWFREQLIMEN,
			NORMAL, NULL, 0),    

	SND_SOC_DAPM_PGA("HSL Digital Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_PGA("HSR Digital Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_DAC("HSL DAC", "ab850x_0p",
			REG_DAPATHCONF, REG_DAPATHCONF_ENDACHSL, 0),
	SND_SOC_DAPM_DAC("HSR DAC", "ab850x_0p",
			REG_DAPATHCONF, REG_DAPATHCONF_ENDACHSR, 0),
	SND_SOC_DAPM_MIXER("HSL DAC Mute", REG_MUTECONF, REG_MUTECONF_MUTDACHSL,
			INVERT, NULL, 0),
	SND_SOC_DAPM_MIXER("HSR DAC Mute", REG_MUTECONF, REG_MUTECONF_MUTDACHSR,
			INVERT, NULL, 0),
	SND_SOC_DAPM_DAC("HSL DAC Driver", "ab850x_0p",
			REG_ANACONF3, REG_ANACONF3_ENDRVHSL, 0),
	SND_SOC_DAPM_DAC("HSR DAC Driver", "ab850x_0p",
			REG_ANACONF3, REG_ANACONF3_ENDRVHSR, 0),

	SND_SOC_DAPM_MIXER("HSL Mute", REG_MUTECONF, REG_MUTECONF_MUTHSL,
			INVERT, NULL, 0),
	SND_SOC_DAPM_MIXER("HSR Mute", REG_MUTECONF, REG_MUTECONF_MUTHSR,
			INVERT, NULL, 0),
	SND_SOC_DAPM_MIXER("HSL Enable", REG_ANACONF4, REG_ANACONF4_ENHSL,
			NORMAL, NULL, 0),
	SND_SOC_DAPM_MIXER("HSR Enable", REG_ANACONF4, REG_ANACONF4_ENHSR,
			NORMAL, NULL, 0),
	SND_SOC_DAPM_PGA("HSL Gain", SND_SOC_NOPM, 0,
			0, NULL, 0),
	SND_SOC_DAPM_PGA("HSR Gain", SND_SOC_NOPM, 0,
			0, NULL, 0),

	SND_SOC_DAPM_OUTPUT("HSL"),
	SND_SOC_DAPM_OUTPUT("HSR"),

	
#ifdef CONFIG_GPIO_RT5501 
	SND_SOC_DAPM_MUX("LineOut Source Left Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_lineout_source_left),
	SND_SOC_DAPM_MUX("LineOut Source Right Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_lineout_source_right),
#else
	SND_SOC_DAPM_MUX("LineOut Source Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_lineout_source),
#endif
	SND_SOC_DAPM_MIXER("LOL Enable", REG_ANACONF5,
			REG_ANACONF5_ENLOL, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("LOR Enable", REG_ANACONF5,
			REG_ANACONF5_ENLOR, 0, NULL, 0),

	SND_SOC_DAPM_MUX("LineOut Left",
			SND_SOC_NOPM, 0, 0, &dapm_lineout_left_mux),

	SND_SOC_DAPM_MUX("LineOut Right",
			SND_SOC_NOPM, 0, 0, &dapm_lineout_right_mux),

	

	SND_SOC_DAPM_MUX("Earpiece or LineOut Mono Source",
			SND_SOC_NOPM, 0, 0, dapm_ear_lineout_source),

	SND_SOC_DAPM_MIXER("EAR DAC", REG_DAPATHCONF,
			REG_DAPATHCONF_ENDACEAR, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("EAR DAC Mute", REG_MUTECONF, REG_MUTECONF_MUTDACEAR,
			INVERT, NULL, 0),

	SND_SOC_DAPM_MUX("Earpiece", SND_SOC_NOPM, 0, 0, &dapm_ear_mux),

	SND_SOC_DAPM_MIXER("EAR Mute", REG_MUTECONF,
			REG_MUTECONF_MUTEAR, 1, NULL, 0),

	SND_SOC_DAPM_MIXER("EAR Enable", REG_ANACONF4,
			REG_ANACONF4_ENEAR, 0, NULL, 0),
#ifdef CONFIG_GPIO_RT5501 
	SND_SOC_DAPM_PGA("EAR", SND_SOC_NOPM, 0, 0, NULL, 0),

	

	SND_SOC_DAPM_MUX("Ext IHF", SND_SOC_NOPM, 0, 0, &dapm_extihf_mux),

	SND_SOC_DAPM_MIXER_E("Ext IHF Control", SND_SOC_NOPM, 0, 0, NULL, 0,
		extihf_control_event,
		SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

	SND_SOC_DAPM_OUTPUT("EXT_IHF"),

#else
	SND_SOC_DAPM_OUTPUT("EAR"),
#endif
	

	SND_SOC_DAPM_MIXER("DA3 Channel Gain", REG_DAPATHENA,
			REG_DAPATHENA_ENDA3, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DA4 Channel Gain", REG_DAPATHENA,
			REG_DAPATHENA_ENDA4, 0, NULL, 0),

	SND_SOC_DAPM_MUX("IHF Left Source Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_ihfl_select),
	SND_SOC_DAPM_MUX("IHF Right Source Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_ihfr_select),

	SND_SOC_DAPM_MUX("IHF Left", SND_SOC_NOPM, 0, 0, &dapm_ihf_left_mux),
	SND_SOC_DAPM_MUX("IHF Right", SND_SOC_NOPM, 0, 0, &dapm_ihf_right_mux),

	SND_SOC_DAPM_MUX("IHF or LineOut Select", SND_SOC_NOPM,
			0, 0, &dapm_ihf_or_lineout_select_mux),

	SND_SOC_DAPM_MIXER("IHFL DAC", REG_DAPATHCONF,
			REG_DAPATHCONF_ENDACHFL, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("IHFR DAC", REG_DAPATHCONF,
			REG_DAPATHCONF_ENDACHFR, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("DA4 or ANC path to HfR", REG_DIGMULTCONF2,
			REG_DIGMULTCONF2_DATOHFREN, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DA3 or ANC path to HfL", REG_DIGMULTCONF2,
			REG_DIGMULTCONF2_DATOHFLEN, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("IHFL Enable", REG_ANACONF4,
			REG_ANACONF4_ENHFL, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("IHFR Enable", REG_ANACONF4,
			REG_ANACONF4_ENHFR, 0, NULL, 0),

#ifndef CONFIG_GPIO_RT5501 
	SND_SOC_DAPM_OUTPUT("IHFL"),
	SND_SOC_DAPM_OUTPUT("IHFR"),
#endif

	

	SND_SOC_DAPM_MUX("Vibra 1", SND_SOC_NOPM, 0, 0, &dapm_vibra1_mux),
	SND_SOC_DAPM_MIXER("DA5 Channel Gain", REG_DAPATHENA,
			REG_DAPATHENA_ENDA5, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("VIB1 DAC", REG_DAPATHCONF,
			REG_DAPATHCONF_ENDACVIB1, 0, NULL, 0),

	SND_SOC_DAPM_INPUT("PWMGEN1"),

	SND_SOC_DAPM_MUX("Vibra 1 Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_pwm2vib1),

	SND_SOC_DAPM_MIXER("VIB1 Enable", REG_ANACONF4,
			REG_ANACONF4_ENVIB1, 0, NULL, 0),

	SND_SOC_DAPM_OUTPUT("VIB1"),

	

	SND_SOC_DAPM_INPUT("LINL"),
	SND_SOC_DAPM_INPUT("LINR"),
	SND_SOC_DAPM_INPUT("MIC2 Input"),


        SND_SOC_DAPM_MUX("LineIn Left", SND_SOC_NOPM, 0, 0, &dapm_linl_mux),
	SND_SOC_DAPM_MIXER("LINL Mute", REG_ANACONF2,
			REG_ANACONF2_MUTLINL, INVERT, NULL, 0),

        SND_SOC_DAPM_MUX("LineIn Right", SND_SOC_NOPM, 0, 0, &dapm_linr_mux),
	SND_SOC_DAPM_MIXER("LINR Mute", REG_ANACONF2, REG_ANACONF2_MUTLINR,
			INVERT, NULL, 0),

        SND_SOC_DAPM_MUX("Mic 2", SND_SOC_NOPM, 0, 0, &dapm_mic2_mux),
	SND_SOC_DAPM_MIXER("MIC2 Mute", REG_ANACONF2,
			REG_ANACONF2_MUTMIC2, INVERT, NULL, 0),

	SND_SOC_DAPM_MIXER_E("LINL Enable", REG_ANACONF2,
			REG_ANACONF2_ENLINL, 0, NULL, 0,
			linein_enable_event, SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),
	SND_SOC_DAPM_MIXER_E("LINR Enable", REG_ANACONF2,
			REG_ANACONF2_ENLINR, 0, NULL, 0,
			linein_enable_event, SND_SOC_DAPM_POST_PMU | SND_SOC_DAPM_POST_PMD),

	SND_SOC_DAPM_MIXER("MIC2 Enable", REG_ANACONF2,
			REG_ANACONF2_ENMIC2, 0, NULL, 0),

	SND_SOC_DAPM_MUX("Mic 2 or LINR Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_mic2lr_select),

	SND_SOC_DAPM_MIXER("LINL ADC", REG_ANACONF3,
			REG_ANACONF3_ENADCLINL, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("LINR ADC", REG_ANACONF3,
			REG_ANACONF3_ENADCLINR, 0, NULL, 0),

	SND_SOC_DAPM_MUX("AD 1 Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_ad1_select),
	SND_SOC_DAPM_MUX("AD 2 Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_ad2_select),

	SND_SOC_DAPM_MIXER("AD1 Channel Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("AD2 Channel Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("AD12 Enable", REG_ADPATHENA,
			REG_ADPATHENA_ENAD12, 0, NULL, 0),

	

	SND_SOC_DAPM_INPUT("MIC1A Input"),
	SND_SOC_DAPM_INPUT("MIC1B Input"),

	SND_SOC_DAPM_MUX("Mic 1A or 1B Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_mic1ab_select),

        SND_SOC_DAPM_MUX("Mic 1", SND_SOC_NOPM, 0, 0, &dapm_mic1_mux),

	SND_SOC_DAPM_MIXER("MIC1 Mute", REG_ANACONF2,
			REG_ANACONF2_MUTMIC1, INVERT, NULL, 0),

	SND_SOC_DAPM_MIXER("MIC1 Enable", REG_ANACONF2,
			REG_ANACONF2_ENMIC1, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("MIC1 ADC", REG_ANACONF3,
			REG_ANACONF3_ENADCMIC, 0, NULL, 0),

	SND_SOC_DAPM_MUX("AD 3 Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_ad3_select),

	SND_SOC_DAPM_MIXER("AD3 Channel Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("AD3 Enable", REG_ADPATHENA,
			REG_ADPATHENA_ENAD34, 0, NULL, 0),

	

	SND_SOC_DAPM_MUX("AD 5 Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_ad5_select),
	SND_SOC_DAPM_MUX("AD 6 Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_ad6_select),

	SND_SOC_DAPM_MIXER("AD5 Channel Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("AD6 Channel Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("AD57 Enable", REG_ADPATHENA,
			REG_ADPATHENA_ENAD5768, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("AD68 Enable", REG_ADPATHENA,
			REG_ADPATHENA_ENAD5768, 0, NULL, 0),

	

	SND_SOC_DAPM_INPUT("DMIC Input"),

        SND_SOC_DAPM_MUX("DMic 1", SND_SOC_NOPM, 0, 0, &dapm_dmic1_mux),
        SND_SOC_DAPM_MUX("DMic 2", SND_SOC_NOPM, 0, 0, &dapm_dmic2_mux),
        SND_SOC_DAPM_MUX("DMic 3", SND_SOC_NOPM, 0, 0, &dapm_dmic3_mux),
        SND_SOC_DAPM_MUX("DMic 4", SND_SOC_NOPM, 0, 0, &dapm_dmic4_mux),
        SND_SOC_DAPM_MUX("DMic 5", SND_SOC_NOPM, 0, 0, &dapm_dmic5_mux),
        SND_SOC_DAPM_MUX("DMic 6", SND_SOC_NOPM, 0, 0, &dapm_dmic6_mux),

	SND_SOC_DAPM_MIXER("DMIC1 Mute", REG_DIGMICCONF,
			REG_DIGMICCONF_ENDMIC1, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DMIC2 Mute", REG_DIGMICCONF,
			REG_DIGMICCONF_ENDMIC2, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DMIC3 Mute", REG_DIGMICCONF,
			REG_DIGMICCONF_ENDMIC3, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DMIC4 Mute", REG_DIGMICCONF,
			REG_DIGMICCONF_ENDMIC4, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DMIC5 Mute", REG_DIGMICCONF,
			REG_DIGMICCONF_ENDMIC5, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DMIC6 Mute", REG_DIGMICCONF,
			REG_DIGMICCONF_ENDMIC6, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("AD4 Channel Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("AD4 Enable", REG_ADPATHENA,
			REG_ADPATHENA_ENAD34, 0, NULL, 0),

	

	SND_SOC_DAPM_MIXER("LINL to HSL Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("LINR to HSR Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_MUX("LineIn Left to Headset Left", SND_SOC_NOPM, 0, 0, &dapm_linl_to_hs_left_mux),
	SND_SOC_DAPM_MUX("LineIn Right to Headset Right", SND_SOC_NOPM, 0, 0, &dapm_linr_to_hs_right_mux),

	

	SND_SOC_DAPM_MUX("AD1 to IHF Left", SND_SOC_NOPM, 0, 0, &dapm_ad1_to_ihf_left_mux),
	SND_SOC_DAPM_MUX("AD2 to IHF Right", SND_SOC_NOPM, 0, 0, &dapm_ad2_to_ihf_right_mux),

	

	SND_SOC_DAPM_MUX("ANC Source Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_anc_in_select),

	SND_SOC_DAPM_MUX("ANC Playback Switch",
			SND_SOC_NOPM, 0, 0, dapm_anc_enable),

	SND_SOC_DAPM_SWITCH("ANC to Earpiece",
			SND_SOC_NOPM, 0, 0, dapm_anc_ear_mute),

	

	SND_SOC_DAPM_MUX("Sidetone Left Source Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_stfir1_in_select),
	SND_SOC_DAPM_MUX("Sidetone Right Source Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_stfir2_in_select),

	SND_SOC_DAPM_MUX("Sidetone Left",
			SND_SOC_NOPM, 0, 0, &dapm_stfir1_ena),
	SND_SOC_DAPM_MUX("Sidetone Right",
			SND_SOC_NOPM, 0, 0, &dapm_stfir2_ena),

	SND_SOC_DAPM_MIXER_E("STFIR1 Control", SND_SOC_NOPM, 0, 0, NULL, 0,
		stfir_enable_event, SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_MIXER_E("STFIR2 Control", SND_SOC_NOPM, 0, 0, NULL, 0,
		stfir_enable_event, SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

	SND_SOC_DAPM_MIXER("STFIR1 Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("STFIR2 Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
};

static const struct snd_soc_dapm_widget ab8500_dapm_widgets[] = {

	

	SND_SOC_DAPM_MUX("Vibra 2", SND_SOC_NOPM, 0, 0, &dapm_vibra2_mux),
	SND_SOC_DAPM_MIXER("DA6 Channel Gain", REG_DAPATHENA,
			REG_DAPATHENA_ENDA6, 0, NULL, 0),

	SND_SOC_DAPM_INPUT("PWMGEN2"),

	SND_SOC_DAPM_MUX("Vibra 2 Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_pwm2vib2),

	SND_SOC_DAPM_MIXER("VIB2 DAC", REG_DAPATHCONF,
			REG_DAPATHCONF_ENDACVIB2, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("VIB2 Enable", REG_ANACONF4,
			REG_ANACONF4_ENVIB2, 0, NULL, 0),

	SND_SOC_DAPM_OUTPUT("VIB2"),

#ifdef CONFIG_GPIO_RT5501 
	

	SND_SOC_DAPM_OUTPUT("IHFL"),
	SND_SOC_DAPM_OUTPUT("IHFR"),
#endif 
};

static const struct snd_soc_dapm_widget ab8505_vx_dapm_widgets[] = {

	

	SND_SOC_DAPM_MUX("USB Headset Left",
			SND_SOC_NOPM, 0, 0, &dapm_usbheadset_left_mux),
	SND_SOC_DAPM_MUX("USB Headset Right",
			SND_SOC_NOPM, 0, 0, &dapm_usbheadset_right_mux),

	SND_SOC_DAPM_MIXER("USBHSL Mute", REG_USBDRVCTRL,
		REG_USBDRVCTRL_MUTEUHSL, 1, NULL, 0),
	SND_SOC_DAPM_MIXER("USBHSR Mute", REG_USBDRVCTRL,
		REG_USBDRVCTRL_MUTEUHSR, 1, NULL, 0),

	SND_SOC_DAPM_MIXER("USBHSL Enable", REG_USBDRVCTRL,
			REG_USBDRVCTRL_ENUHSL, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("USBHSR Enable", REG_USBDRVCTRL,
			REG_USBDRVCTRL_ENUHSR, 0, NULL, 0),

	SND_SOC_DAPM_MUX("Carkit Left", SND_SOC_NOPM, 0, 0,
			&dapm_ck_left_mux),
	SND_SOC_DAPM_MUX("Carkit Right", SND_SOC_NOPM, 0, 0,
			&dapm_ck_right_mux),

	SND_SOC_DAPM_MIXER("Carkit Left to DM", REG_USBDRVCTRL,
			REG_USBDRVCTRL_ENCKLOLDM, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("Carkit Right to DP", REG_USBDRVCTRL,
			REG_USBDRVCTRL_ENCKLORDP, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("CKL Enable", REG_USBDRVCTRL,
			REG_USBDRVCTRL_ENCKLOL, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("CKR Enable", REG_USBDRVCTRL,
			REG_USBDRVCTRL_ENCKLOR, 0, NULL, 0),

	SND_SOC_DAPM_PGA("USBHSL Gain", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_PGA("USBHSR Gain", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_OUTPUT("USBHSL"),
	SND_SOC_DAPM_OUTPUT("USBHSR"),

	SND_SOC_DAPM_OUTPUT("CKL"),
	SND_SOC_DAPM_OUTPUT("CKR"),

	

	SND_SOC_DAPM_MUX("IHF Right Select Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_da_hfr_select),

	

	SND_SOC_DAPM_MUX("USB Mic Select Capture Route",
			SND_SOC_NOPM, 0, 0, dapm_usbmic_select),

	

	SND_SOC_DAPM_MUX("PDM 1", SND_SOC_NOPM, 0, 0, &dapm_pdm1_mux),
	SND_SOC_DAPM_MUX("PDM 2", SND_SOC_NOPM, 0, 0, &dapm_pdm2_mux),

	SND_SOC_DAPM_MIXER("PDM1 Enable", REG_PDMCTRL, REG_PDMCTRL_ENPDM1,
			0, NULL, 0),
	SND_SOC_DAPM_MIXER("PDM2 Enable", REG_PDMCTRL, REG_PDMCTRL_ENPDM2,
			0, NULL, 0),

	SND_SOC_DAPM_OUTPUT("PDM"),

	

	SND_SOC_DAPM_MUX("EPWM 1", SND_SOC_NOPM, 0, 0, &dapm_epwm1_mux),
	SND_SOC_DAPM_MUX("EPWM 2", SND_SOC_NOPM, 0, 0, &dapm_epwm2_mux),

	SND_SOC_DAPM_MIXER("DA4 Channel Gain", REG_DAPATHENA,
			REG_DAPATHENA_ENDA4, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("DA6 Channel Gain", REG_DAPATHENA,
			REG_DAPATHENA_ENDA6, 0, NULL, 0),

	SND_SOC_DAPM_MIXER("EPWM1 Enable", REG_EPWM1CONF, REG_EPWM1CONF_EN,
			0, NULL, 0),
	SND_SOC_DAPM_MIXER("EPWM2 Enable", REG_EPWM2CONF, REG_EPWM2CONF_EN,
			0, NULL, 0),

	SND_SOC_DAPM_OUTPUT("EPWM1"),
	SND_SOC_DAPM_OUTPUT("EPWM2"),
#ifdef CONFIG_GPIO_RT5501 
	

	SND_SOC_DAPM_PGA("IHFL", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_PGA("IHFR", SND_SOC_NOPM, 0, 0, NULL, 0),

	SND_SOC_DAPM_MUX("Ext Headset Left", SND_SOC_NOPM, 0, 0,
		&dapm_exthsetleft_mux),
	SND_SOC_DAPM_MUX("Ext Headset Right", SND_SOC_NOPM, 0, 0,
		&dapm_exthsetright_mux),

	SND_SOC_DAPM_MIXER_E("Ext Headset Control Left", SND_SOC_NOPM, 0, 0,
		NULL, 0, exthset_control_event,
		SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),
	SND_SOC_DAPM_MIXER_E("Ext Headset Control Right", SND_SOC_NOPM, 0, 0,
		NULL, 0, exthset_control_event,
		SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

	SND_SOC_DAPM_OUTPUT("EXT_HSL"),
	SND_SOC_DAPM_OUTPUT("EXT_HSR"),

	

	SND_SOC_DAPM_MUX("Ext Earpiece", SND_SOC_NOPM, 0, 0, &dapm_extear_mux),

	SND_SOC_DAPM_MIXER_E("Ext Earpiece Control", SND_SOC_NOPM, 0, 0, NULL,
		0, extear_control_event,
		SND_SOC_DAPM_PRE_PMU | SND_SOC_DAPM_PRE_PMD),

	SND_SOC_DAPM_OUTPUT("EXT_EAR"),
#endif 
};

static const struct snd_soc_dapm_widget ab8505_v1_dapm_widgets[] = {

	

	SND_SOC_DAPM_MUX("IHF Left Select Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_da_hfl_select_v1),
};

static const struct snd_soc_dapm_widget ab8505_v2_dapm_widgets[] = {

	

	SND_SOC_DAPM_MUX("IHF Left Select Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_da_hfl_select_v2),

	

	SND_SOC_DAPM_MUX("DA7 to DA1", SND_SOC_NOPM, 0, 0, &dapm_da7toda1_mux),
	SND_SOC_DAPM_MIXER("DA7DA1 Enable", REG_MIXCTRL, REG_MIXCTRL_DA7ADDDA1,
			0, NULL, 0),

	SND_SOC_DAPM_MUX("DA7 to DA3", SND_SOC_NOPM, 0, 0, &dapm_da7toda3_mux),
	SND_SOC_DAPM_MIXER("DA7DA3 Enable", REG_MIXCTRL, REG_MIXCTRL_DA7ADDDA3,
			0, NULL, 0),

	SND_SOC_DAPM_MUX("DA8 to DA2", SND_SOC_NOPM, 0, 0, &dapm_da8toda2_mux),
	SND_SOC_DAPM_MIXER("DA8DA2 Enable", REG_MIXCTRL, REG_MIXCTRL_DA8ADDDA2,
			0, NULL, 0),

	SND_SOC_DAPM_MUX("DA8 to DA4", SND_SOC_NOPM, 0, 0, &dapm_da8toda4_mux),
	SND_SOC_DAPM_MIXER("DA8DA4 Enable", REG_MIXCTRL, REG_MIXCTRL_DA8ADDDA4,
			0, NULL, 0),

	

	SND_SOC_DAPM_MUX("IHF Left Select 2 Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_hfl2_select),
	SND_SOC_DAPM_MUX("IHF Right Select 2 Playback Route",
			SND_SOC_NOPM, 0, 0, dapm_hfr2_select),
};


static const struct snd_soc_dapm_route ab850x_dapm_routes[] = {
	
	{"ADC", NULL, "ADC Input"},
	{"DAC Output", NULL, "DAC"},

	
	{"HSL Mute", NULL, "Charge Pump"},
	{"HSR Mute", NULL, "Charge Pump"},

	

	{"DA1 Enable", NULL, "DA_IN1"},
	{"DA2 Enable", NULL, "DA_IN2"},

	{"HSL Digital Gain", NULL, "DA1 Enable"},
	{"HSR Digital Gain", NULL, "DA2 Enable"},

	{"HSL DAC", NULL, "HSL Digital Gain"},
	{"HSR DAC", NULL, "HSR Digital Gain"},

	{"HSL DAC Mute", NULL, "HSL DAC"},
	{"HSR DAC Mute", NULL, "HSR DAC"},

	{"HSL DAC Driver", NULL, "HSL DAC Mute"},
	{"HSR DAC Driver", NULL, "HSR DAC Mute"},

	{"HSL Mute", NULL, "HSL DAC Driver"},
	{"HSR Mute", NULL, "HSR DAC Driver"},

	{"Headset Left", "Enabled", "HSL Mute"},
	{"Headset Right", "Enabled", "HSR Mute"},
	
	{"Headset Left", NULL, "CPLowFreqLimEn"},
	{"Headset Right", NULL, "CPLowFreqLimEn"},
	

	{"HSL Enable", NULL, "Headset Left"},
	{"HSR Enable", NULL, "Headset Right"},

	{"HSL Gain", NULL, "HSL Enable"},
	{"HSR Gain", NULL, "HSR Enable"},

	{"HSL", NULL, "HSL Gain"},
	{"HSR", NULL, "HSR Gain"},

	

	{"DA3 Channel Gain", NULL, "DA_IN3"},
	{"DA4 Channel Gain", NULL, "DA_IN4"},

	{"IHF Left Source Playback Route", "Audio Path", "DA3 Channel Gain"},
	{"IHF Right Source Playback Route", "Audio Path", "DA4 Channel Gain"},

	{"DA3 or ANC path to HfL", NULL, "IHF Left Source Playback Route"},
	{"DA4 or ANC path to HfR", NULL, "IHF Right Source Playback Route"},

	

	{"IHF Left", "Enabled", "DA3 or ANC path to HfL"},
	{"IHF Right", "Enabled", "DA4 or ANC path to HfR"},

	{"IHF or LineOut Select", "IHF", "IHFL Enable"},
	{"IHF or LineOut Select", "IHF", "IHFR Enable"},

	

	{"Earpiece or LineOut Mono Source", "Headset Left", "HSL Digital Gain"},
	{"Earpiece or LineOut Mono Source", "IHF Left", "DA3 or ANC path to HfL"},

	{"EAR DAC", NULL, "Earpiece or LineOut Mono Source"},

	{"EAR DAC Mute", NULL, "EAR DAC"},

	{"Earpiece", "Enabled", "EAR DAC Mute"},


	{"EAR Mute", NULL, "Earpiece"},

	{"EAR Enable", NULL, "EAR Mute"},

	{"EAR", NULL, "EAR Enable"},

#ifdef CONFIG_GPIO_RT5501 
	

	{"Ext IHF", "Enabled", "EAR"},

	{"Ext IHF Control", NULL, "Ext IHF"},

	{"EXT_IHF", NULL, "Ext IHF Control"},

	

	{"LineOut Source Left Playback Route", "Headset Left",
		"HSL DAC Driver"},
	{"LineOut Source Right Playback Route", "Headset Right",
		"HSR DAC Driver"},

	

	{"LineOut Source Left Playback Route", "Earpiece", "EAR DAC"},
	{"LineOut Source Right Playback Route", "Earpiece", "EAR DAC"},

	

	{"LineOut Left", "Enabled", "LineOut Source Left Playback Route"},
	{"LineOut Right", "Enabled", "LineOut Source Right Playback Route"},
#else
	

	{"LineOut Source Playback Route", "Stereo Path", "HSL DAC Driver"},
	{"LineOut Source Playback Route", "Stereo Path", "HSR DAC Driver"},

	

	{"LineOut Source Playback Route", "Mono Path", "EAR DAC"},

	

	{"LineOut Left", "Enabled", "LineOut Source Playback Route"},
	{"LineOut Right", "Enabled", "LineOut Source Playback Route"},
#endif
	{"LOL Enable", NULL, "LineOut Left"},
	{"LOR Enable", NULL, "LineOut Right"},

	{"IHF or LineOut Select", "LineOut", "LOL Enable"},
	{"IHF or LineOut Select", "LineOut", "LOR Enable"},

	

	{"IHFL", NULL, "IHF or LineOut Select"},
	{"IHFR", NULL, "IHF or LineOut Select"},

	

	{"DA5 Channel Gain", NULL, "DA_IN5"},

	{"VIB1 DAC", NULL, "DA5 Channel Gain"},

	{"Vibra 1 Playback Route", "Audio Path", "VIB1 DAC"},
	{"Vibra 1 Playback Route", "PWM Generator", "PWMGEN1"},

	{"Vibra 1", "Enabled", "Vibra 1 Playback Route"},

	{"VIB1 Enable", NULL, "Vibra 1"},

	{"VIB1", NULL, "VIB1 Enable"},

	

	{"LineIn Left", "Enabled", "LINL"},
	{"LineIn Right", "Enabled", "LINR"},

	{"LINL Mute", NULL, "LineIn Left"},
	{"LINR Mute", NULL, "LineIn Right"},

	{"Mic 2", "Enabled", "MIC2 Input"},

	{"MIC2 Mute", NULL, "Mic 2"},

	{"LINL Enable", NULL, "LINL Mute"},
	{"LINR Enable", NULL, "LINR Mute"},
	{"MIC2 Enable", NULL, "MIC2 Mute"},

	{"Mic 2 or LINR Select Capture Route", "LineIn Right", "LINR Enable"},
	{"Mic 2 or LINR Select Capture Route", "Mic 2", "MIC2 Enable"},

	{"LINL ADC", NULL, "LINL Enable"},
	{"LINR ADC", NULL, "Mic 2 or LINR Select Capture Route"},

	{"AD 1 Select Capture Route", "LineIn Left", "LINL ADC"},
	{"AD 2 Select Capture Route", "LineIn Right", "LINR ADC"},

	{"AD1 Channel Gain", NULL, "AD 1 Select Capture Route"},
	{"AD2 Channel Gain", NULL, "AD 2 Select Capture Route"},

	{"AD12 Enable", NULL, "AD1 Channel Gain"},
	{"AD12 Enable", NULL, "AD2 Channel Gain"},

	{"AD_OUT1", NULL, "AD12 Enable"},
	{"AD_OUT2", NULL, "AD12 Enable"},

	

	{"Mic 1A or 1B Select Capture Route", "Mic 1A", "MIC1A Input"},
	{"Mic 1A or 1B Select Capture Route", "Mic 1B", "MIC1B Input"},

	{"Mic 1", "Enabled", "Mic 1A or 1B Select Capture Route"},

	{"MIC1 Mute", NULL, "Mic 1"},

	{"MIC1 Enable", NULL, "MIC1 Mute"},

	{"MIC1 ADC", NULL, "MIC1 Enable"},

	{"AD 3 Select Capture Route", "Mic 1", "MIC1 ADC"},

	{"AD3 Channel Gain", NULL, "AD 3 Select Capture Route"},

	{"AD3 Enable", NULL, "AD3 Channel Gain"},

	{"AD_OUT3", NULL, "AD3 Enable"},

	

	{"AD 5 Select Capture Route", "Mic 2", "LINR ADC"},
	{"AD 6 Select Capture Route", "Mic 1", "MIC1 ADC"},

	{"AD5 Channel Gain", NULL, "AD 5 Select Capture Route"},
	{"AD6 Channel Gain", NULL, "AD 6 Select Capture Route"},

	{"AD57 Enable", NULL, "AD5 Channel Gain"},
	{"AD68 Enable", NULL, "AD6 Channel Gain"},

	{"AD_OUT57", NULL, "AD57 Enable"},
	{"AD_OUT68", NULL, "AD68 Enable"},

	

	{"DMic 1", "Enabled", "DMIC Input"},
	{"DMic 2", "Enabled", "DMIC Input"},
	{"DMic 3", "Enabled", "DMIC Input"},
	{"DMic 4", "Enabled", "DMIC Input"},
	{"DMic 5", "Enabled", "DMIC Input"},
	{"DMic 6", "Enabled", "DMIC Input"},

	{"DMIC1 Mute", NULL, "DMic 1"},
	{"DMIC2 Mute", NULL, "DMic 2"},
	{"DMIC3 Mute", NULL, "DMic 3"},
	{"DMIC4 Mute", NULL, "DMic 4"},
	{"DMIC5 Mute", NULL, "DMic 5"},
	{"DMIC6 Mute", NULL, "DMic 6"},

	{"AD 1 Select Capture Route", "DMic 1", "DMIC1 Mute"},
	{"AD 2 Select Capture Route", "DMic 2", "DMIC2 Mute"},
	{"AD 3 Select Capture Route", "DMic 3", "DMIC3 Mute"},
	{"AD 5 Select Capture Route", "DMic 5", "DMIC5 Mute"},
	{"AD 6 Select Capture Route", "DMic 6", "DMIC6 Mute"},

	{"AD4 Channel Gain", NULL, "DMIC4 Mute"},

	{"AD4 Enable", NULL, "AD4 Channel Gain"},

	{"AD_OUT4", NULL, "AD4 Enable"},

	

	{"LINL to HSL Gain", NULL, "LINL Enable"},
	{"LINR to HSR Gain", NULL, "LINR Enable"},

	{"LineIn Left to Headset Left", "Enabled", "LINL to HSL Gain"},
	{"LineIn Right to Headset Right", "Enabled", "LINR to HSR Gain"},

	{"HSL DAC Driver", NULL, "LineIn Left to Headset Left"},
	{"HSR DAC Driver", NULL, "LineIn Right to Headset Right"},

	

	{"ANC Source Playback Route", "Mic 2 / DMic 5", "AD5 Channel Gain"},
	{"ANC Source Playback Route", "Mic 1 / DMic 6", "AD6 Channel Gain"},

	{"ANC Playback Switch", "Enabled", "ANC Source Playback Route"},

	{"IHF Left Source Playback Route", "ANC", "ANC Playback Switch"},
	{"IHF Right Source Playback Route", "ANC", "ANC Playback Switch"},
	{"ANC to Earpiece", "Playback Switch", "ANC Playback Switch"},

	{"HSL Digital Gain", NULL, "ANC to Earpiece"},

	

	{"Sidetone Left Source Playback Route", "LineIn Left", "AD12 Enable"},
	{"Sidetone Left Source Playback Route", "LineIn Right", "AD12 Enable"},
	{"Sidetone Left Source Playback Route", "Mic 1", "AD3 Enable"},
	{"Sidetone Left Source Playback Route", "Headset Left", "DA_IN1"},
	{"Sidetone Right Source Playback Route", "LineIn Right", "AD12 Enable"},
	{"Sidetone Right Source Playback Route", "Mic 1", "AD3 Enable"},
	{"Sidetone Right Source Playback Route", "DMic 4", "AD4 Enable"},
	{"Sidetone Right Source Playback Route", "Headset Right", "DA_IN2"},

	{"Sidetone Left", "Enabled", "Sidetone Left Source Playback Route"},
	{"Sidetone Right", "Enabled", "Sidetone Right Source Playback Route"},

	{"STFIR1 Control", NULL, "Sidetone Left"},
	{"STFIR2 Control", NULL, "Sidetone Right"},

	{"STFIR1 Gain", NULL, "STFIR1 Control"},
	{"STFIR2 Gain", NULL, "STFIR2 Control"},

	{"DA1 Enable", NULL, "STFIR1 Gain"},
	{"DA2 Enable", NULL, "STFIR2 Gain"},
};

#ifndef CONFIG_GPIO_RT5501 
#ifdef CONFIG_GPIO_TPAAMP
static int speaker_ext_amp_event(struct snd_soc_dapm_widget *w,
	struct snd_kcontrol *k, int event)
{
	if (SND_SOC_DAPM_EVENT_ON(event)) {
		printk("[AUD]: SPK -----------> on !");
		pr_debug("[AUD] %s(), event: %d, on\n", __func__, event);
		gpio_set_value(TPA_GPIO_SPK, 1);
		#ifndef CONFIG_GPIO_RT5501 
	
		#endif
	} else {
		printk("[AUD]: SPK -----------> off !");
		pr_debug("[AUD] %s(), event: %d, off\n", __func__, event);
		gpio_set_value(TPA_GPIO_SPK, 0);
		#ifndef CONFIG_GPIO_RT5501 
	
		#endif
	}
	return 0;
}
static const struct snd_soc_dapm_widget speaker_ext_amp_dapm_widgets[] = {
	SND_SOC_DAPM_SPK("EXT_AMP_IHF", speaker_ext_amp_event),
};

static const struct snd_soc_dapm_route speaker_ext_amp_map[] = {
	{"EXT_AMP_IHF", NULL, "EAR"},
};
#endif
#ifdef CONFIG_GPIO_TPA2011B1
static int earpiece_ext_amp_event(struct snd_soc_dapm_widget *w,
	struct snd_kcontrol *k, int event)
{
	if (SND_SOC_DAPM_EVENT_ON(event)) {
		printk("[AUD]: Earpiece amp ---> on !\n");
		pr_debug("[AUD] %s(), event: %d, on\n", __func__, event);
		gpio_set_value(TPA_GPIO_EARPIECE,1);
	} else {
		printk("[AUD]: Earpiece amp ---> off !\n");
		pr_debug("[AUD] %s(), event: %d, off\n", __func__, event);
		gpio_set_value(TPA_GPIO_EARPIECE,0);
	}
	return 0;
}
static const struct snd_soc_dapm_widget earpiece_ext_amp_dapm_widgets[] = {
	SND_SOC_DAPM_HP("EXT_AMP_EAR", earpiece_ext_amp_event),
};

static const struct snd_soc_dapm_route earpiece_ext_amp_map[] = {
	{"EXT_AMP_EAR", NULL, "EAR"},
};
#endif

#ifdef CONFIG_GPIO_RT5501
static int hsetout_ext_amp_event(struct snd_soc_dapm_widget *w,
	struct snd_kcontrol *k, int event)
{
	if (SND_SOC_DAPM_EVENT_ON(event)) {
		printk("[AUD]: Headset  amp ---> on !\n");
		pr_debug("[AUD] %s(), event: %d, on\n", __func__, event);
	        if(query_rt5501())
			set_rt5501_amp(1);
		gpio_set_value(TPA_GPIO_HEADSET, 1);

	} else {
		printk("[AUD]: Headset  amp ---> off !\n");
		pr_debug("[AUD] %s(), event: %d, off\n", __func__, event);
		gpio_set_value(TPA_GPIO_HEADSET, 0);
	        if(query_rt5501())
			set_rt5501_amp(0);
	}
	return 0;
}
static const struct snd_soc_dapm_widget hsetout_ext_amp_dapm_widgets[] = {
	SND_SOC_DAPM_LINE("EXT_AMP_HSETOUT", hsetout_ext_amp_event),
};

static const struct snd_soc_dapm_route hsetout_ext_amp_map[] = {
	{"EXT_AMP_HSETOUT", NULL,"IHFL"},
};
#endif
#endif 

#ifdef CONFIG_SPI_AIC3254
static int codec_3254_main_mic_event(struct snd_soc_dapm_widget *w,
	struct snd_kcontrol *k, int event)
{
	if (SND_SOC_DAPM_EVENT_ON(event)) {
		pr_info("[AUD] %s(), event: %d, on\n", __func__, event);
		aic3254_set_mode(AIC3254_CONFIG_TX, VOICERECORD_IMIC);
	}
	else {
		pr_info("[AUD] %s(), event: %d, off\n", __func__, event);
		aic3254_set_mode(AIC3254_CONFIG_TX, UPLINK_OFF);
	}
	return 0;
}

static int codec_3254_sec_mic_event(struct snd_soc_dapm_widget *w,
	struct snd_kcontrol *k, int event)
{
	if (SND_SOC_DAPM_EVENT_ON(event)) {
		pr_info("[AUD] %s(), event: %d, on\n", __func__, event);
		aic3254_set_mode(AIC3254_CONFIG_TX, VOICERECORD_EMIC);
	}
	else {
		pr_info("[AUD] %s(), event: %d, off\n", __func__, event);
		aic3254_set_mode(AIC3254_CONFIG_TX, UPLINK_OFF);
	}
	return 0;
}

static const struct snd_soc_dapm_widget fit_dapm_widgets[] = {
	SND_SOC_DAPM_MIC("3254_MAIN_MIC", codec_3254_main_mic_event),
	SND_SOC_DAPM_MIC("3254_SEC_MIC", codec_3254_sec_mic_event),
};

static const struct snd_soc_dapm_route fit_audio_map[] = {
	{"MIC1A Input", NULL, "3254_MAIN_MIC"},
	{"MIC2 Input", NULL, "3254_SEC_MIC"},
};
#endif

static const struct snd_soc_dapm_route ab8500_dapm_routes[] = {

	
	{"IHFL DAC", NULL, "IHF Left"},
	{"IHFR DAC", NULL, "IHF Right"},

	{"IHFL Enable", NULL, "IHFL DAC"},
	{"IHFR Enable", NULL, "IHFR DAC"},

	
	{"AD1 to IHF Left", "Enabled", "AD 1 Select Capture Route"},
	{"AD2 to IHF Right", "Enabled", "AD 2 Select Capture Route"},

	{"IHFL DAC", NULL, "AD1 to IHF Left"},
	{"IHFR DAC", NULL, "AD2 to IHF Right"},

	
	{"DA6 Channel Gain", NULL, "DA_IN6"},
	{"VIB2 DAC", NULL, "DA6 Channel Gain"},

	{"Vibra 2 Playback Route", "Audio Path", "VIB2 DAC"},
	{"Vibra 2 Playback Route", "PWM Generator", "PWMGEN2"},

	{"Vibra 2", "Enabled", "Vibra 2 Playback Route"},

	{"VIB2 Enable", NULL, "Vibra 2"},

	{"VIB2", NULL, "VIB2 Enable"},
};

static const struct snd_soc_dapm_route ab8505_vx_dapm_routes[] = {

	

	{"USBHSL Mute", NULL, "Charge Pump"},
	{"USBHSR Mute", NULL, "Charge Pump"},

	{"USBHSL Mute", NULL, "HSL DAC Driver"},
	{"USBHSR Mute", NULL, "HSR DAC Driver"},
	{"CKL Enable", NULL, "HSL DAC Driver"},
	{"CKR Enable", NULL, "HSR DAC Driver"},

	{"USB Headset Left", "Enabled", "USBHSL Mute"},
	{"USB Headset Right", "Enabled", "USBHSR Mute"},
	{"Carkit Left", "Enabled", "CKL Enable"},
	{"Carkit Right", "Enabled", "CKR Enable"},
	{"Carkit Left to DM", NULL, "Carkit Left"},
	{"Carkit Right to DP", NULL, "Carkit Right"},

	{"USBHSL Enable", NULL, "USB Headset Left"},
	{"USBHSR Enable", NULL, "USB Headset Right"},

	{"USBHSL Gain", NULL, "USBHSL Enable"},
	{"USBHSR Gain", NULL, "USBHSR Enable"},

	{"USBHSL", NULL, "USBHSL Gain"},
	{"USBHSR", NULL, "USBHSR Gain"},
	{"CKL", NULL, "Carkit Left to DM"},
	{"CKR", NULL, "Carkit Right to DP"},

	

	

	{"IHF Left Select Playback Route", "DA3", "IHF Left"},
	{"IHF Right Select Playback Route", "DA4", "IHF Right"},
	{"IHF Right Select Playback Route", "DA1", "DA1 Enable"},

	{"IHFL DAC", NULL, "IHF Left Select Playback Route"},
	{"IHFR DAC", NULL, "IHF Right Select Playback Route"},

	

	{"PDM 1", "Enabled", "IHF Left"},
	{"PDM 2", "Enabled", "IHF Right"},

	{"PDM1 Enable", NULL, "PDM 1"},
	{"PDM2 Enable", NULL, "PDM 2"},

	{"PDM", NULL, "PDM1 Enable"},
	{"PDM", NULL, "PDM2 Enable"},

	

	{"DA4 Channel Gain", NULL, "DA_IN4"},
	{"DA6 Channel Gain", NULL, "DA_IN6"},

	{"EPWM 2", "Enabled", "DA4 Channel Gain"},
	{"EPWM 1", "Enabled", "DA6 Channel Gain"},

	{"EPWM2 Enable", NULL, "EPWM 2"},
	{"EPWM1 Enable", NULL, "EPWM 1"},

	{"EPWM2", NULL, "EPWM2 Enable"},
	{"EPWM1", NULL, "EPWM1 Enable"},
#ifdef CONFIG_GPIO_RT5501 
	

	{"Ext Headset Left", "Enabled", "IHFL"},
	{"Ext Headset Right", "Enabled", "IHFR"},

	{"Ext Headset Control Left", NULL, "Ext Headset Left"},
	{"Ext Headset Control Right", NULL, "Ext Headset Right"},

	{"EXT_HSL", NULL, "Ext Headset Control Left"},
	{"EXT_HSR", NULL, "Ext Headset Control Right"},

	{"Ext Earpiece", "Enabled", "EAR"},
        {"Ext Earpiece Control", NULL, "Ext Earpiece"},
        {"EXT_EAR", NULL, "Ext Earpiece Control"},
#endif 
};

static const struct snd_soc_dapm_route ab8505_v1_dapm_routes[] = {

	

	{"IHF Left Select Playback Route", "DA5", "DA5 Channel Gain"},

	{"IHFL DAC", NULL, "IHF Left"},
	{"IHFR DAC", NULL, "IHF Right"},

	{"IHFL Enable", NULL, "IHFL DAC"},
	{"IHFR Enable", NULL, "IHFR DAC"},

	

	{"AD1 to IHF Left", "Enabled", "AD 1 Select Capture Route"},
	{"AD2 to IHF Right", "Enabled", "AD 2 Select Capture Route"},

	{"IHFL DAC", NULL, "AD1 to IHF Left"},
	{"IHFR DAC", NULL, "AD2 to IHF Right"},
};

static const struct snd_soc_dapm_route ab8505_v2_dapm_routes[] = {

	

	{"DA7 to DA1", "Enabled", "DA_IN7"},
	{"DA7DA1 Enable", NULL, "DA7 to DA1"},
	{"DA1 Enable", NULL, "DA7DA1 Enable"},

	{"DA7 to DA3", "Enabled", "DA_IN7"},
	{"DA7DA3 Enable", NULL, "DA7 to DA3"},
	{"DA3 Channel Gain", NULL, "DA7DA3 Enable"},

	{"DA8 to DA2", "Enabled", "DA_IN8"},
	{"DA8DA2 Enable", NULL, "DA8 to DA2"},
	{"DA2 Enable", NULL, "DA8DA2 Enable"},

	{"DA8 to DA4", "Enabled", "DA_IN8"},
	{"DA8DA4 Enable", NULL, "DA8 to DA2"},
	{"DA4 Channel Gain", NULL, "DA8DA4 Enable"},

	

	{"AD1 to IHF Left", "Enabled", "AD12 Enable"},
	{"AD2 to IHF Right", "Enabled", "AD12 Enable"},
	{"DA3 Channel Gain", NULL, "AD1 to IHF Left"},
	{"DA4 Channel Gain", NULL, "AD2 to IHF Right"},

	

	{"IHF Left Select Playback Route", "DA6", "DA6 Channel Gain"},

	{"IHF Left Select 2 Playback Route", "IHF Left", "IHFL DAC"},
	{"IHF Right Select 2 Playback Route", "IHF Right", "IHFR DAC"},

	{"IHFL Enable", NULL, "IHF Left Select 2 Playback Route"},
	{"IHFR Enable", NULL, "IHF Right Select 2 Playback Route"},

	

	{"IHF Left Select 2 Playback Route", "EPWM 2", "EPWM2 Enable"},
	{"IHF Right Select 2 Playback Route", "EPWM 1", "EPWM1 Enable"},
};


static DECLARE_TLV_DB_SCALE(adx_dig_gain_tlv, -3200, 100, 1);

static DECLARE_TLV_DB_SCALE(dax_dig_gain_tlv, -6300, 100, 1);

static DECLARE_TLV_DB_SCALE(hs_ear_dig_gain_tlv, -100, 100, 1);

static DECLARE_TLV_DB_SCALE(stfir_dig_gain_tlv, -3100, 100, 1);

static const unsigned int ab8500_hs_gain_tlv[] = {
	TLV_DB_RANGE_HEAD(2),
	0, 3, TLV_DB_SCALE_ITEM(-3200, 400, 0),
	4, 15, TLV_DB_SCALE_ITEM(-1800, 200, 0),
};

static const unsigned int ab8505_hs_gain_tlv[] = {
	TLV_DB_RANGE_HEAD(4),
	0, 0, TLV_DB_SCALE_ITEM(-3180, 0, 0),
	1, 1, TLV_DB_SCALE_ITEM(-2820, 0, 0),
	2, 3, TLV_DB_SCALE_ITEM(-2400, 400, 0),
	4, 15, TLV_DB_SCALE_ITEM(-1800, 200, 0),
};

static const unsigned int uhs_gain_tlv[] = {
	TLV_DB_RANGE_HEAD(4),
	0, 0, TLV_DB_SCALE_ITEM(-3180, 0, 0),
	1, 1, TLV_DB_SCALE_ITEM(-2820, 0, 0),
	2, 3, TLV_DB_SCALE_ITEM(-2400, 400, 0),
	4, 15, TLV_DB_SCALE_ITEM(-1800, 200, 0),
};

static DECLARE_TLV_DB_SCALE(hf_dig_gain_v1_tlv, -300, 100, 0);

static DECLARE_TLV_DB_SCALE(hf_dig_gain_v2_tlv, -400, 100, 1);

static DECLARE_TLV_DB_SCALE(vib_dig_gain_v1_tlv, -300, 100, 0);

static DECLARE_TLV_DB_SCALE(vib_dig_gain_v2_tlv, -400, 100, 1);

static DECLARE_TLV_DB_SCALE(ear_gain_tlv, -800, 200, 0);

static DECLARE_TLV_DB_SCALE(mic_gain_tlv, 0, 100, 0);

static DECLARE_TLV_DB_SCALE(lin_gain_tlv, -1000, 200, 0);

static DECLARE_TLV_DB_SCALE(lin2hs_gain_tlv, -3800, 200, 1);

static SOC_ENUM_SINGLE_DECL(soc_enum_hshpen,
	REG_ANACONF1, REG_ANACONF1_HSHPEN, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_hslowpow,
	REG_ANACONF1, REG_ANACONF1_HSLOWPOW, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_daclowpow1,
	REG_ANACONF1, REG_ANACONF1_DACLOWPOW1, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_daclowpow0,
	REG_ANACONF1, REG_ANACONF1_DACLOWPOW0, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_eardaclowpow,
	REG_ANACONF1, REG_ANACONF1_EARDACLOWPOW, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_eardrvlowpow,
	REG_ANACONF1, REG_ANACONF1_EARDRVLOWPOW, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_enhpear,
	REG_DAPATHENA, REG_DAPATHENA_ENHPEAR, enum_dis_ena);

static const char * const enum_earselcm[] = {"0.95V", "1.10V", "1.27V",
		"1.58V"};
static SOC_ENUM_SINGLE_DECL(soc_enum_earselcm,
	REG_ANACONF1, REG_ANACONF1_EARSELCM, enum_earselcm);

static const char * const enum_hsfadspeed[] = {"2ms", "0.5ms", "10.6ms", "5ms"};
static SOC_ENUM_SINGLE_DECL(soc_enum_hsfadspeed,
	REG_DIGMICCONF, REG_DIGMICCONF_HSFADSPEED, enum_hsfadspeed);

static const char * const enum_envdetthre[] = {
	"250mV", "300mV", "350mV", "400mV",
	"450mV", "500mV", "550mV", "600mV",
	"650mV", "700mV", "750mV", "800mV",
	"850mV", "900mV", "950mV", "1.00V" };
static SOC_ENUM_SINGLE_DECL(soc_enum_envdetcpen,
	REG_SIGENVCONF, REG_SIGENVCONF_ENVDETCPEN, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_envdeththre,
	REG_ENVCPCONF, REG_ENVCPCONF_ENVDETHTHRE, enum_envdetthre);
static SOC_ENUM_SINGLE_DECL(soc_enum_envdetlthre,
	REG_ENVCPCONF, REG_ENVCPCONF_ENVDETLTHRE, enum_envdetthre);

static const char * const enum_envdettime[] = {
	"26.6us", "53.2us", "106us",  "213us",
	"426us",  "851us",  "1.70ms", "3.40ms",
	"6.81ms", "13.6ms", "27.2ms", "54.5ms",
	"109ms",  "218ms",  "436ms",  "872ms" };
static SOC_ENUM_SINGLE_DECL(soc_enum_envdettime,
	REG_SIGENVCONF, REG_SIGENVCONF_ENVDETTIME, enum_envdettime);

static const char * const enum_ensemicx[] = {"Differential", "Single Ended"};
static SOC_ENUM_SINGLE_DECL(soc_enum_ensemic1,
	REG_ANAGAIN1, REG_ANAGAINX_ENSEMICX, enum_ensemicx);
static SOC_ENUM_SINGLE_DECL(soc_enum_ensemic2,
	REG_ANAGAIN2, REG_ANAGAINX_ENSEMICX, enum_ensemicx);
static SOC_ENUM_SINGLE_DECL(soc_enum_lowpowmic1,
	REG_ANAGAIN1, REG_ANAGAINX_LOWPOWMICX, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_lowpowmic2,
	REG_ANAGAIN2, REG_ANAGAINX_LOWPOWMICX, enum_dis_ena);

static SOC_ENUM_DOUBLE_DECL(soc_enum_ad12nh, REG_ADFILTCONF,
	REG_ADFILTCONF_AD1NH, REG_ADFILTCONF_AD2NH, enum_ena_dis);
static SOC_ENUM_DOUBLE_DECL(soc_enum_ad34nh, REG_ADFILTCONF,
	REG_ADFILTCONF_AD3NH, REG_ADFILTCONF_AD4NH, enum_ena_dis);

static const char * const enum_av_mode[] = {"Audio", "Voice"};
static SOC_ENUM_DOUBLE_DECL(soc_enum_ad12voice, REG_ADFILTCONF,
	REG_ADFILTCONF_AD1VOICE, REG_ADFILTCONF_AD2VOICE, enum_av_mode);
static SOC_ENUM_DOUBLE_DECL(soc_enum_ad34voice, REG_ADFILTCONF,
	REG_ADFILTCONF_AD3VOICE, REG_ADFILTCONF_AD4VOICE, enum_av_mode);

static SOC_ENUM_SINGLE_DECL(soc_enum_da12voice,
	REG_DASLOTCONF1, REG_DASLOTCONF1_DA12VOICE, enum_av_mode);
static SOC_ENUM_SINGLE_DECL(soc_enum_da34voice,
	REG_DASLOTCONF3, REG_DASLOTCONF3_DA34VOICE, enum_av_mode);
static SOC_ENUM_SINGLE_DECL(soc_enum_da56voice,
	REG_DASLOTCONF5, REG_DASLOTCONF5_DA56VOICE, enum_av_mode);

static SOC_ENUM_SINGLE_DECL(soc_enum_swapda12_34,
	REG_DASLOTCONF1, REG_DASLOTCONF1_SWAPDA12_34, enum_dis_ena);

static SOC_ENUM_DOUBLE_DECL(soc_enum_vib12swap, REG_CLASSDCONF1,
	REG_CLASSDCONF1_VIB1SWAPEN, REG_CLASSDCONF1_VIB2SWAPEN, enum_dis_ena);
static SOC_ENUM_DOUBLE_DECL(soc_enum_hflrswap, REG_CLASSDCONF1,
	REG_CLASSDCONF1_HFLSWAPEN, REG_CLASSDCONF1_HFRSWAPEN, enum_dis_ena);

static SOC_ENUM_DOUBLE_DECL(soc_enum_fir01byp, REG_CLASSDCONF2,
	REG_CLASSDCONF2_FIRBYP0, REG_CLASSDCONF2_FIRBYP1, enum_dis_ena);
static SOC_ENUM_DOUBLE_DECL(soc_enum_fir23byp, REG_CLASSDCONF2,
	REG_CLASSDCONF2_FIRBYP2, REG_CLASSDCONF2_FIRBYP3, enum_dis_ena);
static SOC_ENUM_DOUBLE_DECL(soc_enum_highvol01, REG_CLASSDCONF2,
	REG_CLASSDCONF2_HIGHVOLEN0, REG_CLASSDCONF2_HIGHVOLEN1, enum_dis_ena);
static SOC_ENUM_DOUBLE_DECL(soc_enum_highvol23, REG_CLASSDCONF2,
	REG_CLASSDCONF2_HIGHVOLEN2, REG_CLASSDCONF2_HIGHVOLEN3, enum_dis_ena);

static const char * const enum_sinc53[] = {"Sinc 5", "Sinc 3"};
static SOC_ENUM_DOUBLE_DECL(soc_enum_dmic12sinc, REG_DMICFILTCONF,
	REG_DMICFILTCONF_DMIC1SINC3, REG_DMICFILTCONF_DMIC2SINC3, enum_sinc53);
static SOC_ENUM_DOUBLE_DECL(soc_enum_dmic34sinc, REG_DMICFILTCONF,
	REG_DMICFILTCONF_DMIC3SINC3, REG_DMICFILTCONF_DMIC4SINC3, enum_sinc53);
static SOC_ENUM_DOUBLE_DECL(soc_enum_dmic56sinc, REG_DMICFILTCONF,
	REG_DMICFILTCONF_DMIC5SINC3, REG_DMICFILTCONF_DMIC6SINC3, enum_sinc53);

static const char * const enum_da2hslr[] = {"Sidetone", "Audio Path"};
static SOC_ENUM_DOUBLE_DECL(soc_enum_da2hslr, REG_DIGMULTCONF1,
	REG_DIGMULTCONF1_DATOHSLEN, REG_DIGMULTCONF1_DATOHSREN,	enum_da2hslr);

static const char * const enum_sinc31[] = {"Sinc 3", "Sinc 1"};
static SOC_ENUM_SINGLE_DECL(soc_enum_hsesinc,
		REG_HSLEARDIGGAIN, REG_HSLEARDIGGAIN_HSSINC1, enum_sinc31);

static const char * const enum_fadespeed[] = {"1ms", "4ms", "8ms", "16ms"};
static SOC_ENUM_SINGLE_DECL(soc_enum_fadespeed,
	REG_HSRDIGGAIN, REG_HSRDIGGAIN_FADESPEED, enum_fadespeed);

static SOC_ENUM_SINGLE_DECL(soc_enum_mastgen,
	REG_DIGIFCONF1, REG_DIGIFCONF1_ENMASTGEN, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_fsbitclk0,
	REG_DIGIFCONF1, REG_DIGIFCONF1_ENFSBITCLK0, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_fsbitclk1,
	REG_DIGIFCONF1, REG_DIGIFCONF1_ENFSBITCLK1, enum_dis_ena);

static const char * const enum_da_from_slot_map[] = {"SLOT0",
					"SLOT1",
					"SLOT2",
					"SLOT3",
					"SLOT4",
					"SLOT5",
					"SLOT6",
					"SLOT7",
					"SLOT8",
					"SLOT9",
					"SLOT10",
					"SLOT11",
					"SLOT12",
					"SLOT13",
					"SLOT14",
					"SLOT15",
					"SLOT16",
					"SLOT17",
					"SLOT18",
					"SLOT19",
					"SLOT20",
					"SLOT21",
					"SLOT22",
					"SLOT23",
					"SLOT24",
					"SLOT25",
					"SLOT26",
					"SLOT27",
					"SLOT28",
					"SLOT29",
					"SLOT30",
					"SLOT31"};
static SOC_ENUM_SINGLE_DECL(soc_enum_da1slotmap,
	REG_DASLOTCONF1, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da2slotmap,
	REG_DASLOTCONF2, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da3slotmap,
	REG_DASLOTCONF3, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da4slotmap,
	REG_DASLOTCONF4, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da5slotmap,
	REG_DASLOTCONF5, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da6slotmap,
	REG_DASLOTCONF6, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da7slotmap,
	REG_DASLOTCONF7, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_da8slotmap,
	REG_DASLOTCONF8, REG_DASLOTCONFX_SLTODAX_SHIFT, enum_da_from_slot_map);

static const char * const enum_ad_to_slot_map[] = {"AD_OUT1",
					"AD_OUT2",
					"AD_OUT3",
					"AD_OUT4",
					"AD_OUT5",
					"AD_OUT6",
					"AD_OUT7",
					"AD_OUT8",
					"zeroes",
					"tristate"};
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot0map,
	REG_ADSLOTSEL1, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot1map,
	REG_ADSLOTSEL1, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot2map,
	REG_ADSLOTSEL2, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot3map,
	REG_ADSLOTSEL2, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot4map,
	REG_ADSLOTSEL3, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot5map,
	REG_ADSLOTSEL3, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot6map,
	REG_ADSLOTSEL4, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot7map,
	REG_ADSLOTSEL4, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot8map,
	REG_ADSLOTSEL5, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot9map,
	REG_ADSLOTSEL5, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot10map,
	REG_ADSLOTSEL6, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot11map,
	REG_ADSLOTSEL6, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot12map,
	REG_ADSLOTSEL7, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot13map,
	REG_ADSLOTSEL7, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot14map,
	REG_ADSLOTSEL8, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot15map,
	REG_ADSLOTSEL8, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot16map,
	REG_ADSLOTSEL9, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot17map,
	REG_ADSLOTSEL9, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot18map,
	REG_ADSLOTSEL10, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot19map,
	REG_ADSLOTSEL10, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot20map,
	REG_ADSLOTSEL11, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot21map,
	REG_ADSLOTSEL11, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot22map,
	REG_ADSLOTSEL12, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot23map,
	REG_ADSLOTSEL12, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot24map,
	REG_ADSLOTSEL13, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot25map,
	REG_ADSLOTSEL13, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot26map,
	REG_ADSLOTSEL14, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot27map,
	REG_ADSLOTSEL14, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot28map,
	REG_ADSLOTSEL15, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot29map,
	REG_ADSLOTSEL15, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot30map,
	REG_ADSLOTSEL16, REG_ADSLOTSELX_EVEN_SHIFT, enum_ad_to_slot_map);
static SOC_ENUM_SINGLE_DECL(soc_enum_adslot31map,
	REG_ADSLOTSEL16, REG_ADSLOTSELX_ODD_SHIFT, enum_ad_to_slot_map);

static SOC_ENUM_SINGLE_DECL(soc_enum_ad1loop,
	REG_DASLOTCONF1, REG_DASLOTCONF1_DAI7TOADO1, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad2loop,
	REG_DASLOTCONF2, REG_DASLOTCONF2_DAI8TOADO2, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad3loop,
	REG_DASLOTCONF3, REG_DASLOTCONF3_DAI7TOADO3, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad4loop,
	REG_DASLOTCONF4, REG_DASLOTCONF4_DAI8TOADO4, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad5loop,
	REG_DASLOTCONF5, REG_DASLOTCONF5_DAI7TOADO5, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad6loop,
	REG_DASLOTCONF6, REG_DASLOTCONF6_DAI8TOADO6, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad7loop,
	REG_DASLOTCONF7, REG_DASLOTCONF7_DAI8TOADO7, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_ad8loop,
	REG_DASLOTCONF8, REG_DASLOTCONF8_DAI7TOADO8, enum_dis_ena);

static SOC_ENUM_SINGLE_EXT_DECL(soc_enum_if0fifoen, enum_dis_ena);
static const char * const enum_mask[] = {"Unmasked", "Masked"};
static SOC_ENUM_SINGLE_DECL(soc_enum_bfifomask,
	REG_FIFOCONF1, REG_FIFOCONF1_BFIFOMASK, enum_mask);
static const char * const enum_bitclk0[] = {"38_4_MHz", "19_2_MHz"};
static SOC_ENUM_SINGLE_DECL(soc_enum_bfifo19m2,
	REG_FIFOCONF1, REG_FIFOCONF1_BFIFO19M2, enum_bitclk0);
static const char * const enum_slavemaster[] = {"Slave", "Master"};
static SOC_ENUM_SINGLE_DECL(soc_enum_bfifomast,
	REG_FIFOCONF3, REG_FIFOCONF3_BFIFOMAST_SHIFT, enum_slavemaster);
static SOC_ENUM_SINGLE_DECL(soc_enum_bfifoint,
	REG_FIFOCONF3, REG_FIFOCONF3_BFIFORUN_SHIFT, enum_dis_ena);
static SOC_ENUM_SINGLE_EXT_DECL(soc_enum_digimute, enum_dis_ena);
static const char * const enum_dmicfreq[] = {"2.4MHz", "3.84MHz", "4.8MHz"};
static SOC_ENUM_SINGLE_DECL(soc_enum_dmic12freq,
		REG_DMICFREQ, REG_DMICFREQ_MIC12FREQ, enum_dmicfreq);
static SOC_ENUM_SINGLE_DECL(soc_enum_dmic34freq,
		REG_DMICFREQ, REG_DMICFREQ_MIC34FREQ, enum_dmicfreq);
static SOC_ENUM_SINGLE_DECL(soc_enum_dmic56freq,
		REG_DMICFREQ, REG_DMICFREQ_MIC56FREQ, enum_dmicfreq);

static SOC_ENUM_SINGLE_DECL(soc_enum_enfirsids,
	REG_SIDFIRCONF, REG_SIDFIRCONF_ENFIRSIDS, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_parlhf,
	REG_CLASSDCONF1, REG_CLASSDCONF1_PARLHF, enum_dis_ena);
static SOC_ENUM_SINGLE_DECL(soc_enum_parlvib,
	REG_CLASSDCONF1, REG_CLASSDCONF1_PARLVIB, enum_dis_ena);
static SOC_ENUM_SINGLE_EXT_DECL(soc_enum_applysidetone, enum_rdy_apl);

static const char * const enum_vib_mode[] = {"N/P Polarity", "Duty Cycle"};
static SOC_ENUM_SINGLE_DECL(soc_enum_vib1_mode,
	REG_PWMGENCONF1, REG_PWMGENCONF1_PWM1CTRL, enum_vib_mode);
static SOC_ENUM_SINGLE_DECL(soc_enum_vib2_mode,
	REG_PWMGENCONF1, REG_PWMGENCONF1_PWM2CTRL, enum_vib_mode);

static const char * const enum_vib_pol[] = {"GndVib", "VinVib"};
static SOC_ENUM_SINGLE_DECL(soc_enum_vib1npol,
	REG_PWMGENCONF2, REG_PWMGENCONFX_PWMVIBXPOL, enum_vib_pol);
static SOC_ENUM_SINGLE_DECL(soc_enum_vib1ppol,
	REG_PWMGENCONF3, REG_PWMGENCONFX_PWMVIBXPOL, enum_vib_pol);
static SOC_ENUM_SINGLE_DECL(soc_enum_vib2npol,
	REG_PWMGENCONF4, REG_PWMGENCONFX_PWMVIBXPOL, enum_vib_pol);
static SOC_ENUM_SINGLE_DECL(soc_enum_vib2ppol,
	REG_PWMGENCONF5, REG_PWMGENCONFX_PWMVIBXPOL, enum_vib_pol);

static const char * const enum_epwmfreq[] = {
	"20kHz", "24kHz", "30kHz", "48kHz",
	"60kHz", "64kHz", "80kHz", "100kHz",
	"120kHz", "150kHz", "192kHz", "256kHz",
	"480kHz", "600kHz", "768kHz", "960kHz" };
static SOC_ENUM_SINGLE_DECL(soc_enum_epwm1freq,
		REG_EPWM1CONF, REG_EPWM1CONF_FREQ, enum_epwmfreq);
static SOC_ENUM_SINGLE_DECL(soc_enum_epwm2freq,
		REG_EPWM2CONF, REG_EPWM2CONF_FREQ, enum_epwmfreq);

static const char * const enum_epwmedge[] = {"Sawtooth", "Triangular"};
static SOC_ENUM_SINGLE_DECL(soc_enum_epwm1edge,
		REG_EPWM1CONF, REG_EPWM1CONF_EDGE, enum_epwmedge);
static SOC_ENUM_SINGLE_DECL(soc_enum_epwm2edge,
		REG_EPWM2CONF, REG_EPWM2CONF_EDGE, enum_epwmedge);

static SOC_ENUM_SINGLE_DECL(soc_enum_adc3lpswitch,
		REG_ADPATHENA, REG_ADPATHENA_LPADC3, enum_dis_ena);

static const char * const enum_lineincfg[] = {"Differential", "Single Ended"};
static SOC_ENUM_SINGLE_DECL(soc_enum_lineincfg,
		REG_ADPATHENA, REG_ADPATHENA_SELIN, enum_lineincfg);

static const char * const enum_dacmode[] = {
		"Normal", "Low High Freq Noise Mode"
};
static SOC_ENUM_SINGLE_DECL(soc_enum_dacmode,
		REG_CIDEMICTRL, REG_CIDEMICTRL_DALOWHFNOI, enum_dacmode);

static const char * const enum_pwmacmode[] = {"DC", "AC"};
static SOC_ENUM_SINGLE_DECL(soc_enum_pwmacmode,
		REG_CIDEMICTRL, REG_CIDEMICTRL_PWMACMODE, enum_pwmacmode);

static const char * const enum_ad12lb[] = {"Stereo", "Mono"};
static SOC_ENUM_SINGLE_DECL(soc_enum_ad12lb,
		REG_DMICFREQ, REG_DMICFREQ_AD12LBMONO, enum_ad12lb);

static const char * const enum_ad78[] = {"Stereo", "Mono"};
static SOC_ENUM_SINGLE_DECL(soc_enum_ad78,
		REG_MIXCTRL, REG_MIXCTRL_DA78MONO, enum_ad78);

static const char * const enum_epwm2gpiosel[] = {"PdmClk", "PWM2"};
static SOC_ENUM_SINGLE_DECL(soc_enum_epwm2gpiosel,
		REG_EPWM2CONF, REG_EPWM2CONF_GPIOSEL, enum_epwm2gpiosel);

static const char * const enum_epwmsprwin[] = {
	"376kHz", "376kHz to 400kHz", "376kHz to 427kHz",
	"376kHz to 457kHz", "376kHz to 492kHz", "376kHz to 533kHz"};
static SOC_ENUM_SINGLE_DECL(soc_enum_epwmsprwin, REG_CIDEMICTRL,
		REG_CIDEMICTRL_PWMSPRWIN_SHIFT, enum_epwmsprwin);

static struct snd_kcontrol_new ab850x_snd_controls[] = {
	SOC_ENUM("Headset High Pass Playback Switch", soc_enum_hshpen),
	SOC_ENUM("Headset Low Power Playback Switch", soc_enum_hslowpow),
	SOC_ENUM("Headset DAC Low Power Playback Switch", soc_enum_daclowpow1),
	SOC_ENUM("Headset DAC Drv Low Power Playback Switch",
		soc_enum_daclowpow0),
	SOC_ENUM("Earpiece High Pass Playback Switch", soc_enum_enhpear),
	SOC_ENUM("Earpiece DAC Low Power Playback Switch",
		soc_enum_eardaclowpow),
	SOC_ENUM("Earpiece DAC Drv Low Power Playback Switch",
		soc_enum_eardrvlowpow),
	SOC_ENUM("Earpiece Common Mode Playback Switch", soc_enum_earselcm),

	SOC_ENUM("Headset Fade Speed Playback Switch", soc_enum_hsfadspeed),

	SOC_ENUM("Charge Pump High Threshold For Low Voltage",
		soc_enum_envdeththre),
	SOC_ENUM("Charge Pump Low Threshold For Low Voltage",
		soc_enum_envdetlthre),
	SOC_ENUM("Charge Pump Envelope Detection", soc_enum_envdetcpen),
	SOC_ENUM("Charge Pump Envelope Detection Decay Time",
		soc_enum_envdettime),

	SOC_ENUM("Mic 1 Type Capture Switch", soc_enum_ensemic1),
	SOC_ENUM("Mic 2 Type Capture Switch", soc_enum_ensemic2),
	SOC_ENUM("Mic 1 Low Power Capture Switch", soc_enum_lowpowmic1),
	SOC_ENUM("Mic 2 Low Power Capture Switch", soc_enum_lowpowmic2),

	SOC_ENUM("LineIn High Pass Capture Switch", soc_enum_ad12nh),
	SOC_ENUM("Mic High Pass Capture Switch", soc_enum_ad34nh),
	SOC_ENUM("LineIn Mode Capture Switch", soc_enum_ad12voice),
	SOC_ENUM("Mic Mode Capture Switch", soc_enum_ad34voice),

	SOC_ENUM("Headset Mode Playback Switch", soc_enum_da12voice),
	SOC_ENUM("IHF Mode Playback Switch", soc_enum_da34voice),
	SOC_ENUM("Vibra Mode Playback Switch", soc_enum_da56voice),

	SOC_ENUM("IHF Bridge Playback Route", soc_enum_parlhf),
	SOC_ENUM("IHF and Headset Swap Playback Switch", soc_enum_swapda12_34),

	SOC_ENUM("Vibra 1 PWM Mode", soc_enum_vib1_mode),
	SOC_ENUM("Vibra 1 PWM Polarity N", soc_enum_vib1npol),
	SOC_ENUM("Vibra 1 PWM Polarity P", soc_enum_vib1ppol),

	SOC_ENUM("LineIn Filter Capture Switch", soc_enum_dmic12sinc),
	SOC_ENUM("Mic Filter Capture Switch", soc_enum_dmic34sinc),
	SOC_ENUM("HD Mic Filter Capture Switch", soc_enum_dmic56sinc),

	SOC_ENUM("Headset Source Playback Route", soc_enum_da2hslr),

	
	SOC_ENUM("Headset Filter Playback Switch", soc_enum_hsesinc),

	SOC_ENUM("Digital Gain Fade Speed Switch", soc_enum_fadespeed),

	
	SOC_ENUM("Sidetone Playback Switch", soc_enum_enfirsids),

	

	SOC_DOUBLE_R_TLV("LineIn Master Gain Capture Volume",
		REG_ADDIGGAIN1, REG_ADDIGGAIN2,
		0, REG_ADDIGGAINX_ADXGAIN_MAX, INVERT, adx_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("Mic Master Gain Capture Volume",
		REG_ADDIGGAIN3, REG_ADDIGGAIN4,
		0, REG_ADDIGGAINX_ADXGAIN_MAX, INVERT, adx_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("HD Mic Master Gain Capture Volume",
		REG_ADDIGGAIN5, REG_ADDIGGAIN6,
		0, REG_ADDIGGAINX_ADXGAIN_MAX, INVERT, adx_dig_gain_tlv),

	

	SOC_DOUBLE_R_TLV("Headset Master Gain Playback Volume",
		REG_DADIGGAIN1, REG_DADIGGAIN2,
		0, REG_DADIGGAINX_DAXGAIN_MAX, INVERT, dax_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("IHF Master Gain Playback Volume",
		REG_DADIGGAIN3, REG_DADIGGAIN4,
		0, REG_DADIGGAINX_DAXGAIN_MAX, INVERT, dax_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("Vibra Master Gain Playback Volume",
		REG_DADIGGAIN5, REG_DADIGGAIN6,
		0, REG_DADIGGAINX_DAXGAIN_MAX, INVERT, dax_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("Analog Loopback Gain Playback Volume",
		REG_ADDIGLOOPGAIN1, REG_ADDIGLOOPGAIN2,
		0, REG_ADDIGLOOPGAINX_ADXLBGAIN_MAX, INVERT, dax_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("Headset Digital Gain Playback Volume",
		REG_HSLEARDIGGAIN, REG_HSRDIGGAIN,
		0, REG_HSLEARDIGGAIN_HSLDGAIN_MAX, INVERT, hs_ear_dig_gain_tlv),
	SOC_DOUBLE_R_TLV("Sidetone Digital Gain Playback Volume",
		REG_SIDFIRGAIN1, REG_SIDFIRGAIN2,
		0, REG_SIDFIRGAINX_FIRSIDXGAIN_MAX, INVERT, stfir_dig_gain_tlv),

	

	SOC_SINGLE_TLV("Mic 1 Capture Volume",
		REG_ANAGAIN1,
		REG_ANAGAINX_MICXGAIN,
		REG_ANAGAINX_MICXGAIN_MAX, NORMAL, mic_gain_tlv),
	SOC_SINGLE_TLV("Mic 2 Capture Volume",
		REG_ANAGAIN2,
		REG_ANAGAINX_MICXGAIN,
		REG_ANAGAINX_MICXGAIN_MAX, NORMAL, mic_gain_tlv),
	SOC_DOUBLE_TLV("LineIn Capture Volume",
		REG_ANAGAIN4,
		REG_ANAGAIN4_LINLGAIN, REG_ANAGAIN4_LINRGAIN,
		REG_ANAGAIN4_LINXGAIN_MAX, NORMAL, lin_gain_tlv),
	SOC_DOUBLE_R_TLV("LineIn to Headset Bypass Playback Volume",
		REG_DIGLINHSLGAIN, REG_DIGLINHSRGAIN,
		REG_DIGLINHSXGAIN_LINTOHSXGAIN,
		REG_DIGLINHSXGAIN_LINTOHSXGAIN_MAX, INVERT, lin2hs_gain_tlv),

	
	SOC_ENUM("Digital Interface Master Generator Switch", soc_enum_mastgen),
	SOC_ENUM("Digital Interface 0 Bit-clock Switch", soc_enum_fsbitclk0),
	SOC_ENUM("Digital Interface 1 Bit-clock Switch", soc_enum_fsbitclk1),

	
	SOC_ENUM("Digital Interface DA 1 From Slot Map", soc_enum_da1slotmap),
	SOC_ENUM("Digital Interface DA 2 From Slot Map", soc_enum_da2slotmap),
	SOC_ENUM("Digital Interface DA 3 From Slot Map", soc_enum_da3slotmap),
	SOC_ENUM("Digital Interface DA 4 From Slot Map", soc_enum_da4slotmap),
	SOC_ENUM("Digital Interface DA 5 From Slot Map", soc_enum_da5slotmap),
	SOC_ENUM("Digital Interface DA 6 From Slot Map", soc_enum_da6slotmap),
	SOC_ENUM("Digital Interface DA 7 From Slot Map", soc_enum_da7slotmap),
	SOC_ENUM("Digital Interface DA 8 From Slot Map", soc_enum_da8slotmap),

	
	SOC_ENUM("Digital Interface AD To Slot 0 Map", soc_enum_adslot0map),
	SOC_ENUM("Digital Interface AD To Slot 1 Map", soc_enum_adslot1map),
	SOC_ENUM("Digital Interface AD To Slot 2 Map", soc_enum_adslot2map),
	SOC_ENUM("Digital Interface AD To Slot 3 Map", soc_enum_adslot3map),
	SOC_ENUM("Digital Interface AD To Slot 4 Map", soc_enum_adslot4map),
	SOC_ENUM("Digital Interface AD To Slot 5 Map", soc_enum_adslot5map),
	SOC_ENUM("Digital Interface AD To Slot 6 Map", soc_enum_adslot6map),
	SOC_ENUM("Digital Interface AD To Slot 7 Map", soc_enum_adslot7map),
	SOC_ENUM("Digital Interface AD To Slot 8 Map", soc_enum_adslot8map),
	SOC_ENUM("Digital Interface AD To Slot 9 Map", soc_enum_adslot9map),
	SOC_ENUM("Digital Interface AD To Slot 10 Map", soc_enum_adslot10map),
	SOC_ENUM("Digital Interface AD To Slot 11 Map", soc_enum_adslot11map),
	SOC_ENUM("Digital Interface AD To Slot 12 Map", soc_enum_adslot12map),
	SOC_ENUM("Digital Interface AD To Slot 13 Map", soc_enum_adslot13map),
	SOC_ENUM("Digital Interface AD To Slot 14 Map", soc_enum_adslot14map),
	SOC_ENUM("Digital Interface AD To Slot 15 Map", soc_enum_adslot15map),
	SOC_ENUM("Digital Interface AD To Slot 16 Map", soc_enum_adslot16map),
	SOC_ENUM("Digital Interface AD To Slot 17 Map", soc_enum_adslot17map),
	SOC_ENUM("Digital Interface AD To Slot 18 Map", soc_enum_adslot18map),
	SOC_ENUM("Digital Interface AD To Slot 19 Map", soc_enum_adslot19map),
	SOC_ENUM("Digital Interface AD To Slot 20 Map", soc_enum_adslot20map),
	SOC_ENUM("Digital Interface AD To Slot 21 Map", soc_enum_adslot21map),
	SOC_ENUM("Digital Interface AD To Slot 22 Map", soc_enum_adslot22map),
	SOC_ENUM("Digital Interface AD To Slot 23 Map", soc_enum_adslot23map),
	SOC_ENUM("Digital Interface AD To Slot 24 Map", soc_enum_adslot24map),
	SOC_ENUM("Digital Interface AD To Slot 25 Map", soc_enum_adslot25map),
	SOC_ENUM("Digital Interface AD To Slot 26 Map", soc_enum_adslot26map),
	SOC_ENUM("Digital Interface AD To Slot 27 Map", soc_enum_adslot27map),
	SOC_ENUM("Digital Interface AD To Slot 28 Map", soc_enum_adslot28map),
	SOC_ENUM("Digital Interface AD To Slot 29 Map", soc_enum_adslot29map),
	SOC_ENUM("Digital Interface AD To Slot 30 Map", soc_enum_adslot30map),
	SOC_ENUM("Digital Interface AD To Slot 31 Map", soc_enum_adslot31map),

	
	SOC_ENUM("Digital Interface AD 1 Loopback Switch", soc_enum_ad1loop),
	SOC_ENUM("Digital Interface AD 2 Loopback Switch", soc_enum_ad2loop),
	SOC_ENUM("Digital Interface AD 3 Loopback Switch", soc_enum_ad3loop),
	SOC_ENUM("Digital Interface AD 4 Loopback Switch", soc_enum_ad4loop),
	SOC_ENUM("Digital Interface AD 5 Loopback Switch", soc_enum_ad5loop),
	SOC_ENUM("Digital Interface AD 6 Loopback Switch", soc_enum_ad6loop),
	SOC_ENUM("Digital Interface AD 7 Loopback Switch", soc_enum_ad7loop),
	SOC_ENUM("Digital Interface AD 8 Loopback Switch", soc_enum_ad8loop),

	
	SOC_ENUM_EXT("Digital Interface 0 FIFO Enable Switch",
		soc_enum_if0fifoen,
		if0_fifo_enable_control_get,
		if0_fifo_enable_control_put),
	SOC_ENUM("Burst FIFO Mask", soc_enum_bfifomask),
	SOC_ENUM("Burst FIFO Bit-clock Frequency", soc_enum_bfifo19m2),
	SOC_SINGLE("Burst FIFO Threshold",
		REG_FIFOCONF1,
		REG_FIFOCONF1_BFIFOINT_SHIFT,
		REG_FIFOCONF1_BFIFOINT_MAX,
		NORMAL),
	SOC_SINGLE("Burst FIFO Length",
		REG_FIFOCONF2,
		REG_FIFOCONF2_BFIFOTX_SHIFT,
		REG_FIFOCONF2_BFIFOTX_MAX,
		NORMAL),
	SOC_SINGLE("Burst FIFO EOS Extra Slots",
		REG_FIFOCONF3,
		REG_FIFOCONF3_BFIFOEXSL_SHIFT,
		REG_FIFOCONF3_BFIFOEXSL_MAX,
		NORMAL),
	SOC_SINGLE("Burst FIFO FS Extra Bit-clocks",
		REG_FIFOCONF3,
		REG_FIFOCONF3_PREBITCLK0_SHIFT,
		REG_FIFOCONF3_PREBITCLK0_MAX,
		NORMAL),
	SOC_ENUM("Burst FIFO Interface Mode", soc_enum_bfifomast),
	SOC_ENUM("Burst FIFO Interface Switch", soc_enum_bfifoint),
	SOC_SINGLE("Burst FIFO Switch Frame Number",
		REG_FIFOCONF4,
		REG_FIFOCONF4_BFIFOFRAMSW_SHIFT,
		REG_FIFOCONF4_BFIFOFRAMSW_MAX,
		NORMAL),
	SOC_SINGLE("Burst FIFO Wake Up Delay",
		REG_FIFOCONF5,
		REG_FIFOCONF5_BFIFOWAKEUP_SHIFT,
		REG_FIFOCONF5_BFIFOWAKEUP_MAX,
		NORMAL),
	SOC_SINGLE("Burst FIFO Samples In FIFO",
		REG_FIFOCONF6,
		REG_FIFOCONF6_BFIFOSAMPLE_SHIFT,
		REG_FIFOCONF6_BFIFOSAMPLE_MAX,
		NORMAL),

	
	SOC_SINGLE_S1R("ANC Warp Delay Shift",
		REG_ANCCONF2,
		REG_ANCCONF2_VALUE_MIN,
		REG_ANCCONF2_VALUE_MAX,
		0),
	SOC_SINGLE_S1R("ANC FIR Output Shift",
		REG_ANCCONF3,
		REG_ANCCONF3_VALUE_MIN,
		REG_ANCCONF3_VALUE_MAX,
		0),
	SOC_SINGLE_S1R("ANC IIR Output Shift",
		REG_ANCCONF4,
		REG_ANCCONF4_VALUE_MIN,
		REG_ANCCONF4_VALUE_MAX,
		0),
	SOC_SINGLE_S2R("ANC Warp Delay",
		REG_ANCCONF9, REG_ANCCONF10,
		REG_ANC_WARP_DELAY_MIN,
		REG_ANC_WARP_DELAY_MAX,
		0),
	SOC_MULTIPLE_SA("ANC FIR Coefficients",
		anc_fir_cache,
		REG_ANC_FIR_COEFF_MIN,
		REG_ANC_FIR_COEFF_MAX,
		0),
	SOC_MULTIPLE_SA("ANC IIR Coefficients",
		anc_iir_cache,
		REG_ANC_IIR_COEFF_MIN,
		REG_ANC_IIR_COEFF_MAX,
		0),

	
	SOC_MULTIPLE_SA("Sidetone FIR Coefficients",
		sid_fir_cache,
		REG_SID_FIR_COEFF_MIN,
		REG_SID_FIR_COEFF_MAX,
		0),
	SOC_ENUM_EXT("Sidetone FIR Apply Coefficients",
		soc_enum_applysidetone,
		snd_soc_get_enum_double,
		sid_apply_control_put),
	SOC_ENUM_EXT("Digital Interface Mute", soc_enum_digimute,
		digital_mute_control_get, digital_mute_control_put),
};

static struct snd_kcontrol_new ab8500_snd_controls[] = {
	SOC_ENUM("IHF Low EMI Mode Playback Switch", soc_enum_hflrswap),
	SOC_ENUM("Vibra Low EMI Mode Playback Switch", soc_enum_vib12swap),
	SOC_ENUM("Vibra Bridge Playback Route", soc_enum_parlvib),

	SOC_ENUM("IHF FIR Bypass Playback Switch", soc_enum_fir01byp),
	SOC_ENUM("Vibra FIR Bypass Playback Switch", soc_enum_fir23byp),

	
	SOC_ENUM("IHF High Volume Playback Switch", soc_enum_highvol01),
	SOC_ENUM("Vibra High Volume Playback Switch", soc_enum_highvol23),

	SOC_SINGLE("ClassD High Pass Gain Playback Volume",
		REG_CLASSDCONF3, REG_CLASSDCONF3_DITHHPGAIN,
		REG_CLASSDCONF3_DITHHPGAIN_MAX, 0),
	SOC_SINGLE("ClassD White Gain Playback Volume",
		REG_CLASSDCONF3, REG_CLASSDCONF3_DITHWGAIN,
		REG_CLASSDCONF3_DITHWGAIN_MAX, 0),

	SOC_DOUBLE_R("Vibra PWM Duty Cycle N Playback Volume",
		REG_PWMGENCONF3, REG_PWMGENCONF5,
		REG_PWMGENCONFX_PWMVIBXDUTCYC,
		REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX, 0),
	SOC_DOUBLE_R("Vibra PWM Duty Cycle P Playback Volume",
		REG_PWMGENCONF2, REG_PWMGENCONF4,
		REG_PWMGENCONFX_PWMVIBXDUTCYC,
		REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX, 0),

	SOC_ENUM("Vibra 2 PWM Mode", soc_enum_vib2_mode),
	SOC_ENUM("Vibra 2 PWM Polarity N", soc_enum_vib2npol),
	SOC_ENUM("Vibra 2 PWM Polarity P", soc_enum_vib2ppol),

	SOC_DOUBLE_TLV("Headset Gain Playback Volume",
		REG_ANAGAIN3, REG_ANAGAIN3_HSLGAIN, REG_ANAGAIN3_HSRGAIN,
		REG_ANAGAIN3_HSXGAIN_MAX, 1, ab8500_hs_gain_tlv),
};

static struct snd_kcontrol_new ab8505_vx_snd_controls[] = {
	SOC_ENUM("EPWM 1 Modulation Type", soc_enum_epwm1edge),
	SOC_ENUM("EPWM 2 Modulation Type", soc_enum_epwm2edge),
	SOC_ENUM("EPWM 1 Frequency", soc_enum_epwm1freq),
	SOC_ENUM("EPWM 2 Frequency", soc_enum_epwm2freq),
	SOC_ENUM("EPWM 2 GPIO Signal Source", soc_enum_epwm2gpiosel),
	SOC_ENUM("EPWM Spreading Frequency", soc_enum_epwmsprwin),

	SOC_SINGLE("Vibra PWM Duty Cycle P Playback Volume",
		REG_PWMGENCONF3, REG_PWMGENCONFX_PWMVIBXDUTCYC,
		REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX, 0),
	SOC_SINGLE("Vibra PWM Duty Cycle N Playback Volume",
		REG_PWMGENCONF2, REG_PWMGENCONFX_PWMVIBXDUTCYC,
		REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX, 0),

	SOC_DOUBLE_TLV("USB Headset Gain Playback Volume",
		REG_USBHSGAIN, REG_USBHSGAIN_UHSL,
		REG_USBHSGAIN_UHSR, REG_USBHSGAIN_UHSX_MAX, 1, uhs_gain_tlv),

	SOC_SINGLE_TLV("Earpiece Analog Gain Playback Volume",
		REG_EARGAINMICSEL, REG_EARGAINMICSEL_GAIN,
		REG_EARGAINMICSEL_GAIN_MAX, 1, ear_gain_tlv),

	SOC_ENUM("DMic 1 and 2 Frequency", soc_enum_dmic12freq),
	SOC_ENUM("DMic 3 and 4 Frequency", soc_enum_dmic34freq),
	SOC_ENUM("DMic 5 and 6 Frequency", soc_enum_dmic56freq),

	SOC_DOUBLE_TLV("Headset Gain Playback Volume",
		REG_ANAGAIN3, REG_ANAGAIN3_HSLGAIN, REG_ANAGAIN3_HSRGAIN,
		REG_ANAGAIN3_HSXGAIN_MAX, 1, ab8505_hs_gain_tlv),
};

static struct snd_kcontrol_new ab8505_v1_snd_controls[] = {

	SOC_SINGLE_TLV("Vibra Digital Gain Playback Volume",
		REG_VIBGAINCTRL_V1, REG_VIBGAINCTRL_V1_VIB_SHIFT,
		REG_VIBGAINCTRL_V1_VIB_MAX, 1, vib_dig_gain_v1_tlv),

	SOC_DOUBLE_TLV("IHF Digital Gain Playback Volume", REG_HFGAINCTRL_V1,
		REG_HFGAINCTRL_V1_HFL_SHIFT, REG_HFGAINCTRL_V1_HFR_SHIFT,
		REG_HFGAINCTRL_V1_HFX_MAX, 1, hf_dig_gain_v1_tlv),
};

static struct snd_kcontrol_new ab8505_v2_snd_controls[] = {

	SOC_ENUM("LineIn Configuration", soc_enum_lineincfg),
	SOC_ENUM("ADC3 Low Power Switch", soc_enum_adc3lpswitch),
	SOC_SINGLE("Internal PWM AC Frequence Value", REG_IPWMACFREQ,
		REG_IPWMACFREQ_FREQ, REG_IPWMACFREQ_FREQ_MAX, 0),

	SOC_ENUM("DAC Working Mode", soc_enum_dacmode),
	SOC_ENUM("PWM Generator Mode", soc_enum_pwmacmode),

	SOC_SINGLE("EPWM 1 DC A MAXDC Multiplier", REG_EPWM1ACDCA,
		REG_EPWM1ACDCA_ACDCA, REG_EPWM1ACDCA_ACDCA_MAX, 0),

	SOC_SINGLE("EPWM 1 DC B MAXDC Multiplier", REG_EPWM1ACDCB,
		REG_EPWM1ACDCB_ACDCB, REG_EPWM1ACDCB_ACDCB_MAX, 0),

	SOC_SINGLE("EPWM 1 AC Gen Frequency", REG_EPWM1ACFREQ,
		0, REG_EPWM1ACFREQ_FREQ_MAX, 0),

	SOC_SINGLE("EPWM 2 DC A MAXDC Multiplier", REG_EPWM2ACDCA,
		REG_EPWM2ACDCA_ACDCA, REG_EPWM2ACDCA_ACDCA_MAX, 0),

	SOC_SINGLE("EPWM 2 DC B MAXDC Multiplier", REG_EPWM2ACDCB,
		REG_EPWM2ACDCB_ACDCB, REG_EPWM2ACDCB_ACDCB_MAX, 0),

	SOC_SINGLE("EPWM 2 AC Gen Frequency", REG_EPWM2ACFREQ,
		0, REG_EPWM2ACFREQ_FREQ_MAX, 0),

	SOC_SINGLE_TLV("Vibra Digital Gain Playback Volume",
		REG_VIBGAINCTRL_V2, REG_VIBGAINCTRL_V2_VIB_SHIFT,
		REG_VIBGAINCTRL_V2_VIB_MAX, 1, vib_dig_gain_v2_tlv),

	SOC_DOUBLE_R_TLV("IHF Digital Gain Playback Volume",
		REG_HFLGAINCTRL_V2, REG_HFRGAINCTRL_V2,
		REG_HFXGAINCTRL_V2_HFX_SHIFT, REG_HFXGAINCTRL_V2_HFX_MAX,
		1, hf_dig_gain_v2_tlv),

	SOC_ENUM("AD12 Loopback Mode", soc_enum_ad12lb),
	SOC_ENUM("DA78 Output Mode", soc_enum_ad78),
};

static int ab850x_codec_set_format_if1(struct snd_soc_codec *codec,
		unsigned int fmt)
{
	unsigned int mask, val;

	

	mask = BIT(REG_DIGIFCONF3_IF1MASTER);
	val = 0;

	switch (fmt & SND_SOC_DAIFMT_MASTER_MASK) {
	case SND_SOC_DAIFMT_CBM_CFM: 
		pr_debug("[AUD] %s: IF1 Master-mode: ab850x master.\n", __func__);
		val |= BIT(REG_DIGIFCONF3_IF1MASTER);
		break;
	case SND_SOC_DAIFMT_CBS_CFS: 
		pr_debug("[AUD] %s: IF1 Master-mode: AB850x slave.\n", __func__);
		break;
	case SND_SOC_DAIFMT_CBS_CFM: 
	case SND_SOC_DAIFMT_CBM_CFS: 
		pr_err("[AUD] %s: ERROR: The device is either a master or a slave.\n",
			__func__);
	default:
		pr_err("[AUD] %s: ERROR: Unsupported master mask 0x%x\n",
			__func__,
			fmt & SND_SOC_DAIFMT_MASTER_MASK);
		return -EINVAL;
	}

	snd_soc_update_bits(codec, REG_DIGIFCONF3, mask, val);

	

	mask = BIT(REG_DIGIFCONF4_FSYNC1P) | BIT(REG_DIGIFCONF4_BITCLK1P) |
		BIT(REG_DIGIFCONF4_IF1FORMAT1) |
		BIT(REG_DIGIFCONF4_IF1FORMAT0);
	val = 0;

	switch (fmt & SND_SOC_DAIFMT_FORMAT_MASK) {
	case SND_SOC_DAIFMT_I2S: 
		pr_debug("[AUD] %s: IF1 Protocol: I2S\n", __func__);
		val |= BIT(REG_DIGIFCONF4_IF1FORMAT1);
		break;
	case SND_SOC_DAIFMT_DSP_B: 
		pr_debug("[AUD] %s: IF1 Protocol: DSP B (TDM)\n", __func__);
		val |= BIT(REG_DIGIFCONF4_IF1FORMAT0);
		break;
	default:
		pr_err("[AUD] %s: ERROR: Unsupported format (0x%x)!\n", __func__,
			fmt & SND_SOC_DAIFMT_FORMAT_MASK);
		return -EINVAL;
	}

	snd_soc_update_bits(codec, REG_DIGIFCONF4, mask, val);

	return 0;
}

static int ab850x_codec_set_word_length_if1(struct snd_soc_codec *codec,
		unsigned int wl)
{
	unsigned int mask, val;

	mask = BIT(REG_DIGIFCONF4_IF1WL1) | BIT(REG_DIGIFCONF4_IF1WL0);
	val = 0;

	switch (wl) {
	case 16:
		break;
	case 20:
		val |= BIT(REG_DIGIFCONF4_IF1WL0);
		break;
	case 24:
		val |= BIT(REG_DIGIFCONF4_IF1WL1);
		break;
	case 32:
		val |= BIT(REG_DIGIFCONF2_IF0WL1) | BIT(REG_DIGIFCONF2_IF0WL0);
		break;
	default:
		pr_err("[AUD] %s: Unsupporter word-length 0x%x\n", __func__, wl);
		return -EINVAL;
	}

	pr_debug("[AUD] %s: Word-length: %d bits.\n", __func__, wl);
	snd_soc_update_bits(codec, REG_DIGIFCONF4, mask, val);

	return 0;
}

static int ab850x_codec_set_bit_delay_if1(struct snd_soc_codec *codec,
		unsigned int delay)
{
	unsigned int mask, val;

	mask = BIT(REG_DIGIFCONF4_IF1DEL);
	val = 0;

	switch (delay) {
	case 0:
		break;
	case 1:
		val |= BIT(REG_DIGIFCONF4_IF1DEL);
		break;
	default:
		pr_err("[AUD] %s: ERROR: Unsupported bit-delay (0x%x)!\n", __func__, delay);
		return -EINVAL;
	}

	pr_debug("[AUD] %s: IF1 Bit-delay: %d bits.\n", __func__, delay);
	snd_soc_update_bits(codec, REG_DIGIFCONF4, mask, val);

	return 0;
}

static int audio_macrocell_update_bits(struct snd_soc_codec *codec,
		unsigned short reg, unsigned int mask, unsigned int value)
{
	int change;
	unsigned int old, new;
	int ret;

	ret = ab850x_codec_read_reg(codec, AB8500_MISC, reg);
	if (ret < 0)
		return ret;

	old = ret;
	new = (old & ~mask) | value;
	change = old != new;
	if (change) {
		ret = ab850x_codec_write_reg(codec, AB8500_MISC, reg, new);
		if (ret < 0)
			return ret;
	}

	return change;
}

static int ab850x_codec_configure_audio_macrocell(struct snd_soc_codec *codec)
{
	enum ab850x_audio_chipid chipid;
	int ret;

	ret = ab8500_sysctrl_write(AB8500_STW4500CTRL3,
		AB8500_STW4500CTRL3_CLK32KOUT2DIS |
		AB8500_STW4500CTRL3_RESETAUDN,
		AB8500_STW4500CTRL3_RESETAUDN);
	if (ret < 0)
		pr_err("[AUD] %s: WARN: Unable to set reg STW4500CTRL3!\n", __func__);

	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		ret |= audio_macrocell_update_bits(codec, AB8500_GPIO_DIR4_REG,
			GPIO27_DIR_OUTPUT | GPIO29_DIR_OUTPUT |
			GPIO31_DIR_OUTPUT, GPIO27_DIR_OUTPUT |
			GPIO29_DIR_OUTPUT | GPIO31_DIR_OUTPUT);
		break;
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		
		ret |= abx500_mask_and_set_register_interruptible(codec->dev,
			AB8500_SYS_CTRL1_BLOCK, REG_CTRLUSBUICCPUD,
			REG_CTRLUSBUICCPUD_VAMIC12LPMODEENA_MASK, 1);
		break;
	default:
		break;
	}

	return ret;
}


int ab850x_audio_power_control(struct snd_soc_codec *codec, bool power_on)
{
	pr_debug("[AUD] %s: %s ab850x.", __func__,
			(power_on) ? "Enabling" : "Disabling");

	return snd_soc_update_bits(codec, REG_POWERUP,
		BIT(REG_POWERUP_POWERUP) | BIT(REG_POWERUP_ENANA), (power_on) ?
		BIT(REG_POWERUP_POWERUP) | BIT(REG_POWERUP_ENANA) : 0);
}

int ab850x_audio_pwm_vibra(struct snd_soc_codec *codec,
		unsigned char pdutcyc1, unsigned char ndutcyc1,
		unsigned char pdutcyc2, unsigned char ndutcyc2)
{
	enum ab850x_audio_chipid chipid;
	unsigned int pwm_cfg, pwm_en;
	bool vibra_on;

	chipid = ab850x_audio_get_chipid(codec);
	if (chipid == AB850X_AUDIO_UNKNOWN) {
		pr_err("[AUD] %s: ERROR: ab850x chipset not yet known!\n", __func__);
		return -EIO;
	}

	vibra_on = pdutcyc1 | ndutcyc1;

	pwm_cfg = BIT(REG_PWMGENCONF1_PWMTOVIB1) |
		BIT(REG_PWMGENCONF1_PWM1CTRL) |
		BIT(REG_PWMGENCONF1_PWM1NCTRL) |
		BIT(REG_PWMGENCONF1_PWM1PCTRL);

	if (pdutcyc1 > REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX)
		pdutcyc1 = REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX;
	if (ndutcyc1 > REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX)
		ndutcyc1 = REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX;

	pwm_en = BIT(REG_ANACONF4_ENVIB1);

	if (chipid == AB850X_AUDIO_AB8500) {
		pr_debug("%s: PWM-vibra (%d, %d, %d, %d).\n", __func__,
			pdutcyc1, ndutcyc1, pdutcyc2, ndutcyc2);

		vibra_on |= pdutcyc2 | ndutcyc2;

		pwm_cfg |= BIT(REG_PWMGENCONF1_PWMTOVIB2) |
			BIT(REG_PWMGENCONF1_PWM2CTRL) |
			BIT(REG_PWMGENCONF1_PWM2NCTRL) |
			BIT(REG_PWMGENCONF1_PWM2PCTRL);

		if (pdutcyc2 > REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX)
			pdutcyc2 = REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX;
		if (ndutcyc2 > REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX)
			ndutcyc2 = REG_PWMGENCONFX_PWMVIBXDUTCYC_MAX;

		pwm_en |= BIT(REG_ANACONF4_ENVIB2);
	} else {
		pr_debug("%s: PWM-vibra (%d, %d).\n", __func__,
			pdutcyc1, ndutcyc1);
	}

	snd_soc_update_bits(codec, REG_PWMGENCONF1, pwm_cfg, pwm_cfg);

	snd_soc_update_bits(codec, REG_PWMGENCONF3,
		REG_PWMGENCONFX_PWMVIBXDUTCYC_MASK, pdutcyc1);
	snd_soc_update_bits(codec, REG_PWMGENCONF2,
		REG_PWMGENCONFX_PWMVIBXDUTCYC_MASK, ndutcyc1);

	if (chipid == AB850X_AUDIO_AB8500) {
		snd_soc_update_bits(codec, REG_PWMGENCONF5,
			REG_PWMGENCONFX_PWMVIBXDUTCYC_MASK, pdutcyc2);
		snd_soc_update_bits(codec, REG_PWMGENCONF4,
			REG_PWMGENCONFX_PWMVIBXDUTCYC_MASK, ndutcyc2);
	}

	snd_soc_update_bits(codec, REG_ANACONF4, pwm_en,
			(vibra_on) ? pwm_en : 0);

	return 0;
}

int ab8505_audio_pwm_output(struct snd_soc_codec *codec,
		bool pwm1_mod, unsigned char pwm1_freq,
		bool pwm2_mod, unsigned char pwm2_freq)
{
	enum ab850x_audio_chipid chipid;
	unsigned int mask, value;
	int ret;

	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_UNKNOWN:
		pr_err("%s: ERROR: ab850x chipset not yet known!\n", __func__);
		return -EIO;
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		break;
	default:
		pr_err("%s: ERROR: Functionality only supported by ab8505!\n",
			__func__);
		return -EPERM;
	}

	pr_debug("%s: PWM-output (%d, %d, %d, %d).\n", __func__,
			pwm1_mod, pwm1_freq, pwm2_mod, pwm2_freq);

	mask = BIT(REG_EPWM1CONF_EDGE) | REG_EPWM1CONF_FREQ_MAX;
	value = (pwm1_mod) ? BIT(REG_EPWM1CONF_EDGE) | pwm1_freq : pwm1_freq;
	ret = snd_soc_update_bits_locked(codec, REG_EPWM1CONF,
			mask, value & mask);

	mask = BIT(REG_EPWM2CONF_EDGE) | REG_EPWM2CONF_FREQ_MAX;
	value = (pwm2_mod) ? BIT(REG_EPWM2CONF_EDGE) | pwm2_freq : pwm2_freq;
	ret |= snd_soc_update_bits_locked(codec, REG_EPWM2CONF,
			mask, value & mask);

	return ret;
}

int ab850x_audio_set_word_length(struct snd_soc_codec *codec, unsigned int wl)
{
	unsigned int mask, val;

	mask = BIT(REG_DIGIFCONF2_IF0WL0) | BIT(REG_DIGIFCONF2_IF0WL1);
	val = 0;

	switch (wl) {
	case 16:
		break;
	case 20:
		val |= BIT(REG_DIGIFCONF2_IF0WL0);
		break;
	case 24:
		val |= BIT(REG_DIGIFCONF2_IF0WL1);
		break;
	case 32:
		val |= BIT(REG_DIGIFCONF2_IF0WL1) | BIT(REG_DIGIFCONF2_IF0WL0);
		break;
	default:
		pr_err("[AUD] %s: Unsupported word-length 0x%x\n", __func__, wl);
		return -EINVAL;
	}

	pr_debug("[AUD] %s: IF0 Word-length: %d bits.\n", __func__, wl);
	snd_soc_update_bits(codec, REG_DIGIFCONF2, mask, val);

	return 0;
}

int ab850x_audio_set_bit_delay(struct snd_soc_codec *codec, unsigned int delay)
{
	unsigned int mask, val;

	mask = BIT(REG_DIGIFCONF2_IF0DEL);
	val = 0;

	switch (delay) {
	case 0:
		break;
	case 1:
		val |= BIT(REG_DIGIFCONF2_IF0DEL);
		break;
	default:
		pr_err("[AUD] %s: ERROR: Unsupported bit-delay (0x%x)!\n", __func__,
			delay);
		return -EINVAL;
	}

	pr_debug("[AUD] %s: IF0 Bit-delay: %d bits.\n", __func__, delay);
	snd_soc_update_bits(codec, REG_DIGIFCONF2, mask, val);

	return 0;
}

int ab850x_audio_setup_if1(struct snd_soc_codec *codec,
			unsigned int fmt,
			unsigned int wl,
			unsigned int delay)
{
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	ret = ab850x_codec_set_format_if1(codec, fmt);
	if (ret)
		return -1;

	ret = ab850x_codec_set_bit_delay_if1(codec, delay);
	if (ret)
		return -1;


	ret = ab850x_codec_set_word_length_if1(codec, wl);
	if (ret)
		return -1;

	return 0;
}

int ab850x_audio_set_gpio_if1(struct snd_soc_codec *codec)
{
	int ret = 0;

	
	ret = ab850x_codec_read_reg(codec, AB8500_MISC, 0x02);
	if (ret < 0) {
		pr_err("[AUD] %s: Failed read AB8500_GPIO17~20 (%d).\n", __func__, ret);
		return ret;
	}
	ret |= 0x1;
	ret = ab850x_codec_write_reg(codec, AB8500_MISC, 0x02, ret);
	if (ret < 0) {
		pr_err("[AUD] %s: Failed write AB8500_GPIO17~20 0x1002 (%d).\n", __func__, ret);
		return ret;
	}
	
	ret = ab850x_codec_read_reg(codec, AB8500_MISC, 0x12);
	if (ret < 0) {
		pr_err("[AUD] %s: Failed read AB8500_GPIO17~20 (%d).\n", __func__, ret);
		return ret;
	}
	ret |= 0xF;
	ret = ab850x_codec_write_reg(codec, AB8500_MISC, 0x12, ret);
	if (ret < 0) {
		pr_err("[AUD] %s: Failed write AB8500_GPIO17~20 0x1012 (%d).\n", __func__, ret);
		return ret;
	}
	
	ret = ab850x_codec_read_reg(codec, AB8500_MISC, 0x22);
	if (ret < 0) {
		pr_err("[AUD] %s: Failed read AB8500_GPIO17~20 (%d).\n", __func__, ret);
		return ret;
	}
	ret &= (~0xF);
	ret = ab850x_codec_write_reg(codec, AB8500_MISC, 0x22, ret);
	if (ret < 0) {
		pr_err("[AUD] %s: Failed write AB8500_GPIO17~20 0x1022 (%d).\n", __func__, ret);
		return ret;
	}

	return 0;
}

static void ab850x_audio_anc_fir(struct snd_soc_codec *codec,
		unsigned int bank, unsigned int param)
{
	if (param == 0 && bank == 0)
		snd_soc_update_bits(codec, REG_ANCCONF1,
			BIT(REG_ANCCONF1_ANCFIRUPDATE),
			BIT(REG_ANCCONF1_ANCFIRUPDATE));

	snd_soc_write(codec, REG_ANCCONF5,
		anc_fir_cache[param] >> 8 & REG_MASK_ALL);
	snd_soc_write(codec, REG_ANCCONF6,
		anc_fir_cache[param] & REG_MASK_ALL);

	if (param == REG_ANC_FIR_COEFFS - 1 && bank == 1)
		snd_soc_update_bits(codec, REG_ANCCONF1,
			BIT(REG_ANCCONF1_ANCFIRUPDATE), REG_MASK_NONE);
}

static void ab850x_audio_anc_iir(struct snd_soc_codec *codec,
		unsigned int bank, unsigned int param)
{
	if (param == 0) {
		if (bank == 0) {
			snd_soc_update_bits(codec, REG_ANCCONF1,
				BIT(REG_ANCCONF1_ANCIIRINIT),
				BIT(REG_ANCCONF1_ANCIIRINIT));
			usleep_range(AB850X_ANC_SM_DELAY, AB850X_ANC_SM_DELAY);
			snd_soc_update_bits(codec, REG_ANCCONF1,
				BIT(REG_ANCCONF1_ANCIIRINIT), REG_MASK_NONE);
			usleep_range(AB850X_ANC_SM_DELAY, AB850X_ANC_SM_DELAY);
		} else {
			snd_soc_update_bits(codec, REG_ANCCONF1,
				BIT(REG_ANCCONF1_ANCIIRUPDATE),
				BIT(REG_ANCCONF1_ANCIIRUPDATE));
		}
	} else if (param > 3) {
		snd_soc_write(codec, REG_ANCCONF7, REG_MASK_NONE);
		snd_soc_write(codec, REG_ANCCONF8,
			anc_iir_cache[param] >> 16 & REG_MASK_ALL);
	}

	snd_soc_write(codec, REG_ANCCONF7,
		anc_iir_cache[param] >> 8 & REG_MASK_ALL);
	snd_soc_write(codec, REG_ANCCONF8,
		anc_iir_cache[param] & REG_MASK_ALL);

	if (param == REG_ANC_IIR_COEFFS - 1 && bank == 1)
		snd_soc_update_bits(codec, REG_ANCCONF1,
			BIT(REG_ANCCONF1_ANCIIRUPDATE), REG_MASK_NONE);
}

void ab850x_audio_anc_configure(struct snd_soc_codec *codec,
		bool apply_fir, bool apply_iir)
{
	unsigned int bank, param;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	if (apply_fir)
		snd_soc_update_bits(codec, REG_ANCCONF1,
			BIT(REG_ANCCONF1_ENANC), REG_MASK_NONE);

	snd_soc_update_bits(codec, REG_ANCCONF1,
		BIT(REG_ANCCONF1_ENANC), BIT(REG_ANCCONF1_ENANC));

	if (apply_fir)
		for (bank = 0; bank < AB850X_NR_OF_ANC_COEFF_BANKS; bank++)
			for (param = 0; param < REG_ANC_FIR_COEFFS; param++)
				ab850x_audio_anc_fir(codec, bank, param);

	if (apply_iir)
		for (bank = 0; bank < AB850X_NR_OF_ANC_COEFF_BANKS; bank++)
			for (param = 0; param < REG_ANC_IIR_COEFFS; param++)
				ab850x_audio_anc_iir(codec, bank, param);

	pr_debug("[AUD] %s: Exit.\n", __func__);
}

int ab850x_audio_set_adcm(struct snd_soc_codec *codec,
		enum ab850x_audio_adcm req_adcm)
{
	if (adcm == req_adcm)
		return 0;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	if (AB850X_AUDIO_ADCM_FORCE_UP == req_adcm ||
			AB850X_AUDIO_ADCM_FORCE_DOWN == req_adcm) {

		mutex_lock(&codec->mutex);

		adcm_anaconf5 = snd_soc_read(codec, REG_ANACONF5);
		adcm_muteconf = snd_soc_read(codec, REG_MUTECONF);
		adcm_anaconf4 = snd_soc_read(codec, REG_ANACONF4);

		if (AB850X_AUDIO_ADCM_FORCE_UP == req_adcm) {
			snd_soc_update_bits(codec, REG_ANACONF5,
				ADCM_ANACONF5_MASK, ADCM_ANACONF5_MASK);
			snd_soc_update_bits(codec, REG_MUTECONF,
				ADCM_MUTECONF_MASK, ADCM_MUTECONF_MASK);
			snd_soc_update_bits(codec, REG_ANACONF4,
				ADCM_ANACONF4_MASK, ADCM_ANACONF4_MASK);
		} else {
			snd_soc_update_bits(codec, REG_ANACONF5,
				ADCM_ANACONF5_MASK, REG_MASK_NONE);
		}
	} else if (AB850X_AUDIO_ADCM_NORMAL == req_adcm) {
		if (AB850X_AUDIO_ADCM_FORCE_UP == adcm) {
			snd_soc_update_bits(codec, REG_ANACONF5,
				ADCM_ANACONF5_MASK, adcm_anaconf5);
			snd_soc_update_bits(codec, REG_MUTECONF,
				ADCM_MUTECONF_MASK, adcm_muteconf);
			snd_soc_update_bits(codec, REG_ANACONF4,
				ADCM_ANACONF4_MASK, adcm_anaconf4);
		} else {
			snd_soc_update_bits(codec, REG_ANACONF5,
				ADCM_ANACONF5_MASK, adcm_anaconf5);
		}
	}

	adcm = req_adcm;

	if (AB850X_AUDIO_ADCM_NORMAL == adcm)
		mutex_unlock(&codec->mutex);

	pr_debug("[AUD] %s: Exit.\n", __func__);

	return 0;
}

static int ab850x_codec_add_widgets(struct snd_soc_codec *codec)
{
	enum ab850x_audio_chipid chipid;
	int ret;

	pr_debug("%s Enter.\n", __func__);

	ret = snd_soc_dapm_new_controls(&codec->dapm, ab850x_dapm_widgets,
			ARRAY_SIZE(ab850x_dapm_widgets));
	if (ret < 0) {
		pr_err("[AUD] %s: Failed to add common DAPM-widgets (%d).\n",
			__func__, ret);
		return ret;
	}

	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		ret = snd_soc_dapm_new_controls(&codec->dapm,
				ab8500_dapm_widgets,
				ARRAY_SIZE(ab8500_dapm_widgets));
		break;
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		ret = snd_soc_dapm_new_controls(&codec->dapm,
				ab8505_vx_dapm_widgets,
				ARRAY_SIZE(ab8505_vx_dapm_widgets));
		if (ret < 0)
			break;
		switch (chipid) {
		case AB850X_AUDIO_AB8505_V1:
			ret = snd_soc_dapm_new_controls(&codec->dapm,
					ab8505_v1_dapm_widgets,
					ARRAY_SIZE(ab8505_v1_dapm_widgets));
			break;
		case AB850X_AUDIO_AB8505_V2:
		case AB850X_AUDIO_AB8505_V3:
			ret = snd_soc_dapm_new_controls(&codec->dapm,
					ab8505_v2_dapm_widgets,
					ARRAY_SIZE(ab8505_v2_dapm_widgets));
			break;
		default:
			ret = -EIO;
		}
		break;
	default:
		ret = -EIO;
	}
	if (ret < 0) {
		pr_err("%s: Failed to add %s DAPM-widgets (%d).\n", __func__,
				enum_chipid[chipid], ret);
		return ret;
	}

	ret = snd_soc_dapm_add_routes(&codec->dapm, ab850x_dapm_routes,
			ARRAY_SIZE(ab850x_dapm_routes));
	if (ret < 0) {
		pr_err("%s: Failed to add common DAPM-routes (%d).\n", __func__,
			ret);
		return ret;
	}
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		ret = snd_soc_dapm_add_routes(&codec->dapm, ab8500_dapm_routes,
				ARRAY_SIZE(ab8500_dapm_routes));
		break;
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		ret = snd_soc_dapm_add_routes(&codec->dapm,
				ab8505_vx_dapm_routes,
				ARRAY_SIZE(ab8505_vx_dapm_routes));
		if (ret < 0)
			break;
		switch (chipid) {
		case AB850X_AUDIO_AB8505_V1:
			ret = snd_soc_dapm_add_routes(&codec->dapm,
					ab8505_v1_dapm_routes,
					ARRAY_SIZE(ab8505_v1_dapm_routes));
			break;
		case AB850X_AUDIO_AB8505_V2:
		case AB850X_AUDIO_AB8505_V3:
			ret = snd_soc_dapm_add_routes(&codec->dapm,
					ab8505_v2_dapm_routes,
					ARRAY_SIZE(ab8505_v2_dapm_routes));
			break;
		default:
			ret = -EIO;
		}
		break;
	default:
		ret = -EIO;
	}
	if (ret < 0) {
		pr_err("%s: Failed to add %s DAPM-routes (%d).\n", __func__,
				enum_chipid[chipid], ret);
		return ret;
	}

	
#ifdef CONFIG_SPI_AIC3254
	if (aic3254_get_state()) {
		pr_info("[AUD] register dapm route/widget for codec 3254\n");
		
		snd_soc_dapm_new_controls(&codec->dapm, fit_dapm_widgets, ARRAY_SIZE(fit_dapm_widgets));
		
		snd_soc_dapm_add_routes(&codec->dapm, fit_audio_map, ARRAY_SIZE(fit_audio_map));
		snd_soc_dapm_sync(&codec->dapm);
	}
#endif
#ifndef CONFIG_GPIO_RT5501 
#ifdef CONFIG_GPIO_TPAAMP
	pr_info("[AUD] register dapm route/widget for TPA2051D3\n");
	
	snd_soc_dapm_new_controls(&codec->dapm, speaker_ext_amp_dapm_widgets, ARRAY_SIZE(speaker_ext_amp_dapm_widgets));
	
	snd_soc_dapm_add_routes(&codec->dapm, speaker_ext_amp_map, ARRAY_SIZE(speaker_ext_amp_map));
	snd_soc_dapm_sync(&codec->dapm);
#endif
#ifdef CONFIG_GPIO_TPA2011B1
	
	snd_soc_dapm_new_controls(&codec->dapm, earpiece_ext_amp_dapm_widgets, ARRAY_SIZE(earpiece_ext_amp_dapm_widgets));
	
	snd_soc_dapm_add_routes(&codec->dapm, earpiece_ext_amp_map, ARRAY_SIZE(earpiece_ext_amp_map));
	snd_soc_dapm_sync(&codec->dapm);
#endif

#ifdef CONFIG_GPIO_RT5501
	
	snd_soc_dapm_new_controls(&codec->dapm, hsetout_ext_amp_dapm_widgets, ARRAY_SIZE(hsetout_ext_amp_dapm_widgets));
	
	snd_soc_dapm_add_routes(&codec->dapm, hsetout_ext_amp_map, ARRAY_SIZE(hsetout_ext_amp_map));
	snd_soc_dapm_sync(&codec->dapm);
#endif
#endif 
	

	return 0;
}

static int ab850x_codec_pcm_hw_params(struct snd_pcm_substream *substream,
		struct snd_pcm_hw_params *hw_params, struct snd_soc_dai *dai)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static int ab850x_codec_pcm_startup(struct snd_pcm_substream *substream,
		struct snd_soc_dai *dai)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static int ab850x_codec_pcm_prepare(struct snd_pcm_substream *substream,
		struct snd_soc_dai *dai)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static void ab850x_codec_pcm_shutdown(struct snd_pcm_substream *substream,
		struct snd_soc_dai *dai)
{
	pr_debug("[AUD] %s Enter.\n", __func__);
}

static int ab850x_codec_set_dai_sysclk(struct snd_soc_dai *dai, int clk_id,
		unsigned int freq, int dir)
{
	pr_err("[AUD] %s Enter.\n", __func__);

	return 0;
}

static int ab850x_codec_set_dai_clock_gate(struct snd_soc_codec *codec,
			unsigned int fmt)
{
	enum ab850x_audio_chipid chipid;
	unsigned int mask, val, maskCont, maskGated;

	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
	case AB850X_AUDIO_AB8505_V1:
		maskCont = BIT(REG_DIGIFCONF1_ENMASTGEN) |
			BIT(REG_DIGIFCONF1_ENFSBITCLK0);
		maskGated = BIT(REG_DIGIFCONF1_ENMASTGEN) |
			BIT(REG_DIGIFCONF1_ENFSBITCLK0);
		break;
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		maskCont = BIT(REG_DIGIFCONF1_ENMASTGEN) |
			BIT(REG_DIGIFCONF1_ENFSBITCLK0);
		maskGated = BIT(REG_DIGIFCONF1_ENMASTGEN);
		break;
	default:
		pr_err("%s: chipid not supported.\n", __func__);
		return -EINVAL;
	}

	val = BIT(REG_DIGIFCONF1_ENMASTGEN);

	switch (fmt & SND_SOC_DAIFMT_CLOCK_MASK) {
	case SND_SOC_DAIFMT_CONT: 
		pr_debug("[AUD] %s: IF0 Clock is continuous.\n", __func__);
		mask = maskCont;
		val |= BIT(REG_DIGIFCONF1_ENFSBITCLK0);
		break;
	case SND_SOC_DAIFMT_GATED: 
		pr_debug("[AUD] %s: IF0 Clock is gated.\n", __func__);
		mask = maskGated;
		break;
	default:
		pr_err("[AUD] %s: ERROR: Unsupported clock mask (0x%x)!\n", __func__,
			fmt & SND_SOC_DAIFMT_CLOCK_MASK);
		return -EINVAL;
	}

	snd_soc_update_bits(codec, REG_DIGIFCONF1, mask, val);

	return 0;
}

static int ab850x_codec_set_dai_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	unsigned int mask, val;
	struct snd_soc_codec *codec = dai->codec;
	int err;

	pr_debug("[AUD] %s: Enter (fmt = 0x%x)\n", __func__, fmt);

	mask = BIT(REG_DIGIFCONF3_IF1DATOIF0AD) |
			BIT(REG_DIGIFCONF3_IF1CLKTOIF0CLK) |
			BIT(REG_DIGIFCONF3_IF0BFIFOEN) |
			BIT(REG_DIGIFCONF3_IF0MASTER);
	val = 0;

	switch (fmt & SND_SOC_DAIFMT_MASTER_MASK) {
	case SND_SOC_DAIFMT_CBM_CFM: 
		pr_debug("[AUD] %s: IF0 Master-mode: AB850X master.\n", __func__);
		val |= BIT(REG_DIGIFCONF3_IF0MASTER);
		break;
	case SND_SOC_DAIFMT_CBS_CFS: 
		pr_debug("[AUD] %s: IF0 Master-mode: AB850X slave.\n", __func__);
		break;
	case SND_SOC_DAIFMT_CBS_CFM: 
	case SND_SOC_DAIFMT_CBM_CFS: 
		pr_err("[AUD] %s: ERROR: The device is either a master or a slave.\n", __func__);
	default:
		pr_err("[AUD] %s: ERROR: Unsupported master mask 0x%x\n", __func__,
				(fmt & SND_SOC_DAIFMT_MASTER_MASK));
		return -EINVAL;
	}

	snd_soc_update_bits(codec, REG_DIGIFCONF3, mask, val);

	
	err = ab850x_codec_set_dai_clock_gate(codec, fmt);
	if (err) {
		pr_err("[AUD] %s: ERRROR: Failed to set clock gate (%d).\n", __func__, err);
		return err;
	}

	

	mask = BIT(REG_DIGIFCONF2_IF0FORMAT0) |
		BIT(REG_DIGIFCONF2_IF0FORMAT1) | BIT(REG_DIGIFCONF2_FSYNC0P) |
		BIT(REG_DIGIFCONF2_BITCLK0P);
	val = 0;

	switch (fmt & SND_SOC_DAIFMT_FORMAT_MASK) {
	case SND_SOC_DAIFMT_I2S: 
		pr_debug("[AUD] %s: IF0 Protocol: I2S\n", __func__);
		val |= BIT(REG_DIGIFCONF2_IF0FORMAT1);

		
		ab850x_audio_set_word_length(dai->codec, 32);
		ab850x_audio_set_bit_delay(dai->codec, 0);

		break;
	case SND_SOC_DAIFMT_DSP_A: 
		pr_debug("[AUD] %s: IF0 Protocol: DSP A (TDM)\n", __func__);
		val |= BIT(REG_DIGIFCONF2_IF0FORMAT0);
		break;
	case SND_SOC_DAIFMT_DSP_B: 
		pr_debug("[AUD] %s: IF0 Protocol: DSP B (TDM)\n", __func__);
		val |= BIT(REG_DIGIFCONF2_IF0FORMAT0);
		break;
	default:
		pr_err("[AUD] %s: ERROR: Unsupported format (0x%x)!\n", __func__,
				fmt & SND_SOC_DAIFMT_FORMAT_MASK);
		return -EINVAL;
	}

	switch (fmt & SND_SOC_DAIFMT_INV_MASK) {
	case SND_SOC_DAIFMT_NB_NF: 
		pr_debug("[AUD] %s: IF0: Normal bit clock, normal frame\n", __func__);
		break;
	case SND_SOC_DAIFMT_NB_IF: 
		pr_debug("[AUD] %s: IF0: Normal bit clock, inverted frame\n",
			__func__);
		val |= BIT(REG_DIGIFCONF2_FSYNC0P);
		break;
	case SND_SOC_DAIFMT_IB_NF: 
		pr_debug("[AUD] %s: IF0: Inverted bit clock, normal frame\n",
			__func__);
		val |= BIT(REG_DIGIFCONF2_BITCLK0P);
		break;
	case SND_SOC_DAIFMT_IB_IF: 
		pr_debug("[AUD] %s: IF0: Inverted bit clock, inverted frame\n",
			__func__);
		val |= BIT(REG_DIGIFCONF2_FSYNC0P);
		val |= BIT(REG_DIGIFCONF2_BITCLK0P);
		break;
	default:
		pr_err("[AUD] %s: ERROR: Unsupported INV mask 0x%x\n", __func__,
			(fmt & SND_SOC_DAIFMT_INV_MASK));
		return -EINVAL;
	}

	snd_soc_update_bits(codec, REG_DIGIFCONF2, mask, val);

	return 0;
}

static int ab850x_codec_set_dai_tdm_slot(struct snd_soc_dai *dai,
		unsigned int tx_mask, unsigned int rx_mask,
		int slots, int slot_width)
{
	struct snd_soc_codec *codec = dai->codec;
	unsigned int set_mask, mask, slots_active, i;


	if (!(slot_width == 16 || slot_width == 32 || slot_width == 20)) {
		pr_err("[AUD] %s: ERROR: Unsupported slot_width %d.\n",
			__func__, slot_width);
		return -EINVAL;
	}

	
	pr_debug("[AUD] %s: Slots, total: (%d) slot_width: (%d)\n", __func__, slots,
		slot_width);

	mask = BIT(REG_DIGIFCONF1_IF0BITCLKOS0) |
			BIT(REG_DIGIFCONF1_IF0BITCLKOS1);

	i = slots * slot_width;

	if (i > 128)
		set_mask = BIT(REG_DIGIFCONF1_IF0BITCLKOS0) |
				BIT(REG_DIGIFCONF1_IF0BITCLKOS1);
	else if (i > 64)
		set_mask = BIT(REG_DIGIFCONF1_IF0BITCLKOS1);
	else if (i > 32)
		set_mask = BIT(REG_DIGIFCONF1_IF0BITCLKOS0);
	else
		set_mask = REG_MASK_NONE;

	snd_soc_update_bits(codec, REG_DIGIFCONF1, mask, set_mask);

	mask = REG_DASLOTCONFX_SLTODAX_MASK;
	slots_active = hweight32(tx_mask);
	pr_debug("[AUD] %s: Slots: (%d), TX: (%d)\n", __func__, slots_active,
		tx_mask);
	switch (slots_active) {
	case 0:
		break;
	case 1:
		i = find_first_bit((long unsigned int*)&tx_mask,
			sizeof(tx_mask));
		snd_soc_update_bits(codec, REG_DASLOTCONF1, mask, slots+i);
		snd_soc_update_bits(codec, REG_DASLOTCONF2, mask, slots+i);
		snd_soc_update_bits(codec, REG_DASLOTCONF3, mask, slots+i);
		snd_soc_update_bits(codec, REG_DASLOTCONF4, mask, slots+i);
		break;
	case 2:
		i = find_first_bit((long unsigned int*)&tx_mask,
			sizeof(tx_mask));
		snd_soc_update_bits(codec, REG_DASLOTCONF1, mask, slots+i);
		snd_soc_update_bits(codec, REG_DASLOTCONF3, mask, slots+i);
		i = find_next_bit((long unsigned int*)&tx_mask,
			sizeof(tx_mask), i+1);
		snd_soc_update_bits(codec, REG_DASLOTCONF2, mask, slots+i);
		snd_soc_update_bits(codec, REG_DASLOTCONF4, mask, slots+i);
		break;
	case 8:
		pr_debug("[AUD] %s: In 8-channel mode DA-from-slot mapping is set manually.",
			__func__);
		break;
	default:
		pr_err("[AUD] %s: Unsupported number of active TX-slots (%d)!\n",
			__func__, slots_active);
		return -EINVAL;
	}

	slots_active = hweight32(rx_mask);
	pr_debug("[AUD] %s: Slots, active, RX: %d\n", __func__, slots_active);
	switch (slots_active) {
	case 0:
		break;
	case 1:
		
		snd_soc_update_bits(codec, REG_ADSLOTSEL1, REG_MASK_ALL,
			REG_ADSLOTSELX_AD_OUT3_TO_SLOT_EVEN |
			REG_ADSLOTSELX_AD_OUT3_TO_SLOT_ODD);
		break;
	case 2:
		
		snd_soc_update_bits(codec, REG_ADSLOTSEL1, REG_MASK_ALL,
			REG_ADSLOTSELX_AD_OUT3_TO_SLOT_EVEN |
			REG_ADSLOTSELX_AD_OUT2_TO_SLOT_ODD);
		break;
	case 8:
		pr_debug("[AUD] %s: In 8-channel mode AD-to-slot mapping is set manually.",
			__func__);
		break;
	default:
		pr_err("[AUD] %s: Unsupported number of active RX-slots (%d)!\n",
			__func__, slots_active);
		return -EINVAL;
	}

	return 0;
}

struct snd_soc_dai_driver ab850x_codec_dai[] = {
	{
		.name = "ab850x-codec-dai.0",
		.id = 0,
		.playback = {
			.stream_name = "ab850x_0p",
			.channels_min = 1,
			.channels_max = 8,
			.rates = AB850X_SUPPORTED_RATE,
			.formats = AB850X_SUPPORTED_FMT,
		},
		.ops = (struct snd_soc_dai_ops[]) {
			{
				.startup = ab850x_codec_pcm_startup,
				.prepare = ab850x_codec_pcm_prepare,
				.hw_params = ab850x_codec_pcm_hw_params,
				.shutdown = ab850x_codec_pcm_shutdown,
				.set_sysclk = ab850x_codec_set_dai_sysclk,
				.set_tdm_slot = ab850x_codec_set_dai_tdm_slot,
				.set_fmt = ab850x_codec_set_dai_fmt,
			}
		},
		.symmetric_rates = 1
	},
	{
		.name = "ab850x-codec-dai.1",
		.id = 1,
		.capture = {
			.stream_name = "ab850x_0c",
			.channels_min = 1,
			.channels_max = 8,
			.rates = AB850X_SUPPORTED_RATE,
			.formats = AB850X_SUPPORTED_FMT,
		},
		.ops = (struct snd_soc_dai_ops[]) {
			{
				.startup = ab850x_codec_pcm_startup,
				.prepare = ab850x_codec_pcm_prepare,
				.hw_params = ab850x_codec_pcm_hw_params,
				.shutdown = ab850x_codec_pcm_shutdown,
				.set_sysclk = ab850x_codec_set_dai_sysclk,
				.set_tdm_slot = ab850x_codec_set_dai_tdm_slot,
				.set_fmt = ab850x_codec_set_dai_fmt,
			}
		},
		.symmetric_rates = 1
	}
};

static int ab850x_codec_override_reg_defaults(struct snd_soc_codec *codec)
{
	enum ab850x_audio_chipid chipid;
	u8 *reg_cache = codec->reg_cache;
	short reg_size = codec->reg_size;
	int reg, ret = 0;

	
	for (reg = reg_size - 1; reg >= 0; reg--) {
		if (!codec->volatile_register(codec, reg)) {
			ret = ab850x_codec_read_reg(codec, AB8500_AUDIO, reg);
			if (ret < 0) {
				pr_err("%s: ERROR: Failed to read hardware register 0x%02x:0x%02x.\n",
					__func__, AB8500_AUDIO, reg);
				return ret;
			}
			reg_cache[reg] = ret;
		}
	}

	
	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		ret |= snd_soc_update_bits(codec, REG_PWMGENCONF1,
			BIT(REG_PWMGENCONF1_PWM2CTRL) |
			BIT(REG_PWMGENCONF1_PWM2NCTRL) |
			BIT(REG_PWMGENCONF1_PWM2PCTRL),
			BIT(REG_PWMGENCONF1_PWM2CTRL) |
			BIT(REG_PWMGENCONF1_PWM2NCTRL) |
			BIT(REG_PWMGENCONF1_PWM2PCTRL));
		break;
	case AB850X_AUDIO_AB8505_V1:
		ret |= snd_soc_update_bits(codec, REG_VIBGAINCTRL_V1,
			REG_VIBGAINCTRL_V1_VIB_MAX <<
			REG_VIBGAINCTRL_V1_VIB_SHIFT,
			REG_VIBGAINCTRL_V1_VIB_MAX <<
			REG_VIBGAINCTRL_V1_VIB_SHIFT);
		ret |= snd_soc_update_bits(codec, REG_HFGAINCTRL_V1,
			(REG_HFGAINCTRL_V1_HFX_MAX <<
			REG_HFGAINCTRL_V1_HFL_SHIFT) |
			(REG_HFGAINCTRL_V1_HFX_MAX <<
			REG_HFGAINCTRL_V1_HFR_SHIFT),
			(REG_HFGAINCTRL_V1_HFX_MAX <<
			REG_HFGAINCTRL_V1_HFL_SHIFT) |
			(REG_HFGAINCTRL_V1_HFX_MAX <<
			REG_HFGAINCTRL_V1_HFR_SHIFT));
		break;
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		ret |= snd_soc_update_bits(codec, REG_VIBGAINCTRL_V2,
			REG_VIBGAINCTRL_V2_VIB_MASK,
			REG_VIBGAINCTRL_V2_VIB_MAX);
		ret |= snd_soc_update_bits(codec, REG_HFRGAINCTRL_V2,
			REG_HFXGAINCTRL_V2_HFX_MASK,
			REG_HFXGAINCTRL_V2_HFX_MAX);
		ret |= snd_soc_update_bits(codec, REG_HFLGAINCTRL_V2,
			REG_HFXGAINCTRL_V2_HFX_MASK,
			REG_HFXGAINCTRL_V2_HFX_MAX);
		break;
	default:
		break;
	}

	ret |= snd_soc_update_bits(codec, REG_HSRDIGGAIN,
		REG_HSRDIGGAIN_HSRDGAIN_MASK, REG_HSRDIGGAIN_HSRDGAIN_MAX);
	ret |= snd_soc_update_bits(codec, REG_HSLEARDIGGAIN,
		REG_HSLEARDIGGAIN_HSLDGAIN_MASK,
		REG_HSLEARDIGGAIN_HSLDGAIN_MAX);

	ret |= snd_soc_update_bits(codec, REG_PWMGENCONF1,
		BIT(REG_PWMGENCONF1_PWM1CTRL) | BIT(REG_PWMGENCONF1_PWM1NCTRL) |
		BIT(REG_PWMGENCONF1_PWM1PCTRL), BIT(REG_PWMGENCONF1_PWM1CTRL) |
		BIT(REG_PWMGENCONF1_PWM1NCTRL) |
		BIT(REG_PWMGENCONF1_PWM1PCTRL));

	ret |= snd_soc_update_bits(codec, REG_ANACONF5,
		BIT(REG_ANACONF5_HSAUTOEN), BIT(REG_ANACONF5_HSAUTOEN));

	ret |= snd_soc_update_bits(codec, REG_SHORTCIRCONF,
		BIT(REG_SHORTCIRCONF_HSZCDDIS),
		BIT(REG_SHORTCIRCONF_HSZCDDIS));

	return ret;
}

static int ab850x_codec_probe(struct snd_soc_codec *codec)
{
	enum ab850x_audio_chipid chipid;
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	ret = ab850x_codec_configure_audio_macrocell(codec);
	if (ret < 0) {
		pr_err("[AUD] %s: ERROR: Failed to configure audio macrocell (%d).\n",
			__func__, ret);
		return ret;
	}

	ret = ab850x_codec_override_reg_defaults(codec);
	if (ret < 0) {
		pr_err("[AUD] %s: ERROR: Failed to set register defaults (%d).\n",
			__func__, ret);
		return ret;
	}

	
	ret = snd_soc_add_controls(codec, ab850x_snd_controls,
			ARRAY_SIZE(ab850x_snd_controls));
	chipid_control.access = SNDRV_CTL_ELEM_ACCESS_READ;
	ret |= snd_ctl_add(codec->card->snd_card,
			snd_ctl_new1(&chipid_control, codec));
	if (ret < 0) {
		pr_err("[AUD] %s: Failed to add controls (%d).\n", __func__, ret);
		return ret;
	}

	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		ret = snd_soc_add_controls(codec, ab8500_snd_controls,
			ARRAY_SIZE(ab8500_snd_controls));
		break;
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		ret = snd_soc_add_controls(codec, ab8505_vx_snd_controls,
			ARRAY_SIZE(ab8505_vx_snd_controls));
		if (ret < 0)
			break;
		switch (chipid) {
		case AB850X_AUDIO_AB8505_V1:
			ret = snd_soc_add_controls(codec,
				ab8505_v1_snd_controls,
				ARRAY_SIZE(ab8505_v1_snd_controls));
			break;
		case AB850X_AUDIO_AB8505_V2:
		case AB850X_AUDIO_AB8505_V3:
			ret = snd_soc_add_controls(codec,
				ab8505_v2_snd_controls,
				ARRAY_SIZE(ab8505_v2_snd_controls));
			break;
		default:
			ret = -EIO;
		}
		break;
	default:
		ret = -EIO;
	}
	if (ret < 0) {
		pr_err("[AUD] %s: Failed to add %s controls (%d).\n", __func__,
				enum_chipid[chipid], ret);
		return ret;
	}

#ifdef CONFIG_GPIO_RT5501 
	
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		
		ret = gpio_request(AB850X_GPIO_AUD_SPK_EN, codec->name);
		if (ret < 0) {
			pr_err("[AUD] %s: ERROR: Failed to claim control over AB850X_GPIO_AUD_SPK_EN (%d) (%d).\n",
				__func__, AB850X_GPIO_AUD_SPK_EN, ret);
			return ret;
		}
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		
		ret = gpio_request(AB8505_GPIO_AUD_HP_EN, codec->name);
		if (ret < 0) {
			pr_err("[AUD] %s: ERROR: Failed to claim control over AB8505_GPIO_AUD_HP_EN (%d) (%d).\n",
				__func__, AB8505_GPIO_AUD_HP_EN, ret);
			return ret;
		}
		ret = gpio_request(AB8505_GPIO_AUD_REC_EN, codec->name);
		if (ret < 0) {
			pr_err("%s: ERROR: Failed to claim control over AB8505_GPIO_AUD_REC_EN (%d) (%d).\n",
				__func__, AB8505_GPIO_AUD_REC_EN, ret);
			return ret;
		}
		break;
	default:
		break;
	}
#endif 
	
	ret = ab850x_codec_add_widgets(codec);
	if (ret < 0)
		pr_err("[AUD] %s: Failed add widgets (%d).\n", __func__, ret);

	return ret;
}

#ifdef CONFIG_GPIO_RT5501 
static int ab850x_codec_remove(struct snd_soc_codec *codec)
{
	enum ab850x_audio_chipid chipid;

	snd_soc_dapm_free(&codec->dapm);

	chipid = ab850x_audio_get_chipid(codec);
	switch (chipid) {
	case AB850X_AUDIO_AB8500:
		gpio_free(AB850X_GPIO_AUD_SPK_EN);
	case AB850X_AUDIO_AB8505_V1:
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		gpio_free(AB8505_GPIO_AUD_HP_EN);
		gpio_free(AB8505_GPIO_AUD_REC_EN);
		break;
	default:
		break;
	}

	return 0;
}
#else
static int ab850x_codec_remove(struct snd_soc_codec *codec)
{
	snd_soc_dapm_free(&codec->dapm);

	return 0;
}
#endif

static int ab850x_codec_suspend(struct snd_soc_codec *codec,
		pm_message_t state)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static int ab850x_codec_resume(struct snd_soc_codec *codec)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static int ab850x_codec_volatile_register(struct snd_soc_codec *codec,
		unsigned int reg)
{
	switch (reg) {
	case REG_SIDFIRCONF:
	case REG_AUDINTSOURCE1:
	case REG_AUDINTSOURCE2:
	case REG_ANCCONF11:
	case REG_ANCCONF12:
	case REG_ANCCONF13:
	case REG_ANCCONF14:
	case REG_AUDREV:
		return 1;
	default:
		return 0;
	}
}

struct snd_soc_codec_driver ab850x_codec_driver = {
	.probe =		ab850x_codec_probe,
	.remove =		ab850x_codec_remove,
	.suspend =		ab850x_codec_suspend,
	.resume =		ab850x_codec_resume,
	.read =			ab850x_codec_read_reg_audio,
	.write =		ab850x_codec_write_reg_audio,
	.volatile_register =	ab850x_codec_volatile_register,
	.reg_word_size =	sizeof(u8),
};

enum ab850x_audio_chipid ab850x_audio_get_chipid(struct snd_soc_codec *codec)
{
	struct ab850x_codec_drvdata *drvdata;

	drvdata = snd_soc_codec_get_drvdata(codec);

	return drvdata->chipid;
}

static enum ab850x_audio_chipid detect_chipid(struct platform_device *pdev)
{
	struct ab8500 *ab850x_drvdata;
	enum ab850x_audio_chipid chipid;
	int chipid_raw;

	ab850x_drvdata = dev_get_drvdata(pdev->dev.parent);
	chipid_raw = abx500_get_chip_id(&pdev->dev);
	chipid = AB850X_AUDIO_UNKNOWN;

	if (is_ab8500(ab850x_drvdata)) {
		chipid = AB850X_AUDIO_AB8500;
	} else if (is_ab8505(ab850x_drvdata)) {
		switch (chipid_raw) {
		case AB850X_CUT1P0:
			chipid = AB850X_AUDIO_AB8505_V1;
			break;
		case AB850X_CUT2P0:
			chipid = AB850X_AUDIO_AB8505_V2;
			break;
		case AB850X_CUT3P0:
		case AB850X_CUT3P1:
			chipid = AB850X_AUDIO_AB8505_V3;
			break;
		default:
			break;
		}
	}

	if (chipid == AB850X_AUDIO_UNKNOWN)
		pr_err("%s: Unsupported chipset detected! (cid %d)\n",
			__func__, chipid_raw);
	else
		pr_info("[AUD] %s: %s chipset detected! (cid %d)\n", __func__,
			enum_chipid[chipid], chipid_raw);

	return chipid;
}


static int ab85xx_codec_cache_init(struct device *dev, short reg_cache_size)
{
	u8 *reg_cache;

	reg_cache = devm_kzalloc(dev,
		reg_cache_size * ab850x_codec_driver.reg_word_size, GFP_KERNEL);
	if (reg_cache == NULL) {
		pr_err("[AUD] %s: ERROR: Failed to kzalloc register cache.\n",
			__func__);
		return -ENOMEM;
	}

	ab850x_codec_driver.reg_cache_default = reg_cache;
	ab850x_codec_driver.reg_cache_size = reg_cache_size;

	return 0;
}

static int __devinit ab850x_codec_driver_probe(struct platform_device *pdev)
{
	struct ab850x_codec_drvdata *drvdata;
	int ret;

	pr_debug("[AUD] %s: Enter.\n", __func__);

	
	drvdata = devm_kzalloc(&pdev->dev, sizeof(struct ab850x_codec_drvdata),
			GFP_KERNEL);
	if (drvdata == NULL) {
		pr_err("%s: Error: Failed to kzalloc driver private-data.\n",
			__func__);
		ret = -ENOMEM;
		goto cleanup;
	}
	dev_set_drvdata(&pdev->dev, drvdata);

	drvdata->chipid = detect_chipid(pdev);

	switch (drvdata->chipid) {
	case AB850X_AUDIO_AB8500:
		ret = ab85xx_codec_cache_init(&pdev->dev,
			REG_AUDREV - REG_POWERUP + 1);
		break;
	case AB850X_AUDIO_AB8505_V1:
		ret = ab85xx_codec_cache_init(&pdev->dev,
			REG_VIBGAINCTRL_V1 - REG_POWERUP + 1);
		break;
	case AB850X_AUDIO_AB8505_V2:
	case AB850X_AUDIO_AB8505_V3:
		ret = ab85xx_codec_cache_init(&pdev->dev,
			REG_MIXCTRL - REG_POWERUP + 1);
		break;
	default:
		pr_err("[AUD] %s: ERROR: %s chipset not supported!\n", __func__,
			enum_chipid[drvdata->chipid]);
		ret = -ENODEV;
		break;
	}
	if (ret < 0)
		goto cleanup;

	pr_info("[AUD] %s: Register codec.\n", __func__);
	ret = snd_soc_register_codec(&pdev->dev, &ab850x_codec_driver,
			ab850x_codec_dai, ARRAY_SIZE(ab850x_codec_dai));
	if (ret < 0)
		pr_err("[AUD] %s: ERROR: Failed to register codec (%d).\n",
			__func__, ret);

cleanup:
	pr_debug("[AUD] %s: Exit.\n", __func__);

	return ret;
}

static int __devexit ab850x_codec_driver_remove(struct platform_device *pdev)
{
	pr_info("[AUD] %s Enter.\n", __func__);

	snd_soc_unregister_codec(&pdev->dev);

	return 0;
}

static int ab850x_codec_driver_suspend(struct platform_device *pdev,
		pm_message_t state)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static int ab850x_codec_driver_resume(struct platform_device *pdev)
{
	pr_debug("[AUD] %s Enter.\n", __func__);

	return 0;
}

static struct platform_driver ab850x_codec_platform_driver = {
	.driver	= {
		.name	= "ab850x-codec",
		.owner	= THIS_MODULE,
	},
	.probe		= ab850x_codec_driver_probe,
	.remove		= __devexit_p(ab850x_codec_driver_remove),
	.suspend	= ab850x_codec_driver_suspend,
	.resume		= ab850x_codec_driver_resume,
};

static int __devinit ab850x_codec_platform_driver_init(void)
{
	int ret;

	pr_info("[AUD] %s: Enter.\n", __func__);

	ret = platform_driver_register(&ab850x_codec_platform_driver);
	if (ret != 0) {
		pr_err("[AUD] %s: Failed to register AB850x platform driver (%d)!\n",
			__func__, ret);
	}

	return ret;
}

static void __exit ab850x_codec_platform_driver_exit(void)
{
	pr_info("[AUD] %s: Enter.\n", __func__);

	platform_driver_unregister(&ab850x_codec_platform_driver);
}

module_init(ab850x_codec_platform_driver_init);
module_exit(ab850x_codec_platform_driver_exit);

MODULE_DESCRIPTION("AB850X Codec driver");
MODULE_ALIAS("platform:ab850x-codec");
MODULE_AUTHOR("ST-Ericsson");
MODULE_LICENSE("GPL v2");
