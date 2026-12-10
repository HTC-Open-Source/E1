/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * Author: Hanumath Prasad <hanumath.prasad@stericsson.com>
 * License terms: GNU General Public License (GPL) version 2
 */

#include <linux/kernel.h>
#include <linux/gpio.h>
#include <linux/amba/bus.h>
#include <linux/amba/mmci.h>
#include <linux/mmc/host.h>
#include <linux/mmc/card.h>  
#include <linux/platform_device.h>
#include <linux/delay.h>

#include <asm/mach-types.h>
#include <plat/gpio-nomadik.h>
#include <plat/ste_dma40.h>
#include <mach/devices.h>
#include <mach/hardware.h>
#include <mach/ste-dma40-db8500.h>

#include <mach/board_htc.h>
#include "devices-db8500.h"
#include "board-csndug.h"
#include "pins-db8500.h"
#include "pins.h"



extern void pincfg_sd_suspend(void);
extern void pincfg_sd_resume(void);
static int csndug_sdi0_ios_handler(struct device *dev, struct mmc_ios *ios,
									enum rpm_status pm)
{
	int ret = 0;
	static int power_mode = -1;

	if (power_mode == ios->power_mode)
		return  0;

	switch (ios->power_mode) {
	case MMC_POWER_UP:
		break;
	case MMC_POWER_ON:
		pincfg_sd_resume();
		ret = gpio_request(GPIO_SDMMC_EN, "level shift enable");
		if (!ret) {
			pr_info("[SD]%s level shift enable\n", __func__ );
			gpio_direction_output(GPIO_SDMMC_EN, 1);
			udelay(1000);
		} else
			pr_err( "[SD]%s level shift enable failed %d\n", __func__ , ret);

		gpio_free(GPIO_SDMMC_EN);
		break;
	case MMC_POWER_OFF:
		pincfg_sd_suspend();
		ret = gpio_request(GPIO_SDMMC_EN, "level shift disable");
		if (!ret) {
		       pr_info("[SD]%s level shift disable\n", __func__ );
		       gpio_direction_output(GPIO_SDMMC_EN, 0);
		       udelay(1000);
		} else
		       pr_err("[SD]%s level shift disable failed\n", __func__);

		gpio_free(GPIO_SDMMC_EN);

		break;
	}

	power_mode = ios->power_mode;

	return 0;
}

#ifdef CONFIG_STE_DMA40
struct stedma40_chan_cfg csndug_sdi0_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type = DB8500_DMA_DEV1_SD_MMC0_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
	.use_fixed_channel = true,
	.phy_channel = 0,
};

static struct stedma40_chan_cfg csndug_sdi0_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV1_SD_MMC0_TX,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
	.use_fixed_channel = true,
	.phy_channel = 0,
};
#endif

static void modem_sdi0_configure(void)
{
	int ret = 0;

	
	nmk_config_pin(GPIO23_STMMOD_CLK, false);
	nmk_config_pin(GPIO24_UARTMOD_RXD, false);
	nmk_config_pin(GPIO25_STMMOD_DAT0, false);
	nmk_config_pin(GPIO26_STMMOD_DAT1, false);
	nmk_config_pin(GPIO27_STMMOD_DAT2, false);
	nmk_config_pin(GPIO28_STMMOD_DAT3, false);

	nmk_config_pin(GPIO18_GPIO | PIN_OUTPUT_LOW, false);
	nmk_config_pin(GPIO19_GPIO | PIN_OUTPUT_HIGH, false);
	nmk_config_pin(GPIO20_GPIO | PIN_OUTPUT_HIGH, false);
	
	nmk_config_pin(GPIO22_GPIO | PIN_INPUT_NOPULL, false);

	ret = gpio_request(GPIO200_GPIO, "level shift enable");
	if (!ret)
		gpio_direction_output(GPIO200_GPIO, 1);
	else
		printk(KERN_ERR "level shift enable failed\n");

	gpio_free(GPIO200_GPIO);

	return ;
}
static unsigned int csndug_SDCard_slot_type = MMC_TYPE_SD;
static struct mmci_platform_data csndug_sdi0_data = {
	.ios_handler	= csndug_sdi0_ios_handler,
	.ocr_mask	= MMC_VDD_29_30,
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA |
				MMC_CAP_SD_HIGHSPEED |
				MMC_CAP_MMC_HIGHSPEED,
	.capabilities2	= MMC_CAP2_DETECT_ON_ERR,
	.gpio_cd        = GPIO197_GPIO,
	.gpio_wp        = -1,
	.cd_invert      = 1,

	.sigdir		= MCI_ST_FBCLKEN |
				MCI_ST_CMDDIREN |
				MCI_ST_DATA0DIREN |
				MCI_ST_DATA2DIREN,
	.slot_type	= &csndug_SDCard_slot_type,
	.levelshifter = TRUE,
#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &csndug_sdi0_dma_cfg_rx,
	.dma_tx_param	= &csndug_sdi0_dma_cfg_tx,
#endif

};

#define CSNDUG_WIFI_PMENA_GPIO  226
#define CSNDUG_WIFI_IRQ_GPIO    156

static pin_cfg_t csndug_pins_sdio_power_on_wifi[] = {
	GPIO226_GPIO | PIN_OUTPUT_HIGH,      
	GPIO156_GPIO | PIN_INPUT_PULLDOWN,   
	GPIO208_MC1_CLK,                     
	GPIO210_MC1_CMD         | PIN_INPUT_PULLUP,     
	GPIO211_MC1_DAT0        | PIN_INPUT_PULLUP,     
	GPIO212_MC1_DAT1        | PIN_INPUT_PULLUP,     
	GPIO213_MC1_DAT2        | PIN_INPUT_PULLUP,     
	GPIO214_MC1_DAT3        | PIN_INPUT_PULLUP,     
};

static pin_cfg_t csndug_pins_sdio_power_off_wifi[] = {
	GPIO226_GPIO | PIN_OUTPUT_LOW,       
	GPIO156_GPIO | PIN_INPUT_PULLDOWN,   
	GPIO208_GPIO | PIN_OUTPUT_LOW,       
	GPIO210_GPIO | PIN_OUTPUT_LOW,     
	GPIO211_GPIO | PIN_OUTPUT_LOW,     
	GPIO212_GPIO | PIN_OUTPUT_LOW,     
	GPIO213_GPIO | PIN_OUTPUT_LOW,     
	GPIO214_GPIO | PIN_OUTPUT_LOW,     
};

static struct embedded_sdio_data csndug_wifi_emb_data = {
	.cccr   = {
		.sdio_vsn       = 2,
		.multi_block    = 1,
		.low_speed      = 0,
		.wide_bus       = 0,
		.high_power     = 1,
		.high_speed     = 1,
	}
};

static void (*wifi_status_cb)(int card_present, void *dev_id);
static void *wifi_status_cb_devid;

static int
csndug_wifi_status_register(void (*callback)(int card_present, void *dev_id),
		void *dev_id)
{
	if (wifi_status_cb)
		return -EAGAIN;

	wifi_status_cb = callback;
	wifi_status_cb_devid = dev_id;
	return 0;
}
static int csndug_wifi_cd;      

static unsigned int csndug_wifi_status(struct device *dev)
{
	return csndug_wifi_cd;
}

int csndug_wifi_set_carddetect(int val)
{
	printk(KERN_INFO "%s: %d\n", __func__, val);
	csndug_wifi_cd = val;
	if (wifi_status_cb)
		wifi_status_cb(val, wifi_status_cb_devid);
	else
		printk(KERN_WARNING "%s: Nobody to notify\n", __func__);
	return 0;
}
EXPORT_SYMBOL(csndug_wifi_set_carddetect);

int csndug_wifi_power(int on)
{
	printk(KERN_INFO "%s: %d\n", __func__, on);

	if (on)
		nmk_config_pins(csndug_pins_sdio_power_on_wifi, ARRAY_SIZE(csndug_pins_sdio_power_on_wifi));
	else
		nmk_config_pins(csndug_pins_sdio_power_off_wifi, ARRAY_SIZE(csndug_pins_sdio_power_off_wifi));

	mdelay(1); 
	gpio_set_value(CSNDUG_WIFI_PMENA_GPIO, on); 

	mdelay(120);
	return 0;
}
EXPORT_SYMBOL(csndug_wifi_power);

int csndug_wifi_reset(int on)
{
	printk(KERN_INFO "%s: do nothing\n", __func__);
	return 0;
}

#ifdef CONFIG_STE_DMA40
static struct stedma40_chan_cfg sdi1_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type = DB8500_DMA_DEV32_SD_MM1_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};

static struct stedma40_chan_cfg sdi1_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV32_SD_MM1_TX,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};
#endif

static unsigned int csndug_wifislot_type = MMC_TYPE_SDIO_WIFI;
static struct mmci_platform_data csndug_sdi1_data = {
	.ocr_mask	= MMC_VDD_28_29,  
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA | MMC_CAP_SD_HIGHSPEED,
	.gpio_cd	= -1,
	.gpio_wp	= -1,
#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &sdi1_dma_cfg_rx,
	.dma_tx_param	= &sdi1_dma_cfg_tx,
#endif
	.status                 = csndug_wifi_status,
	.register_status_notify = csndug_wifi_status_register,
	.embedded_sdio          = &csndug_wifi_emb_data,
	.slot_type	= &csndug_wifislot_type,
};

#if 0  
static void sdi0_sdi1_configure(void)
{
	int ret;
	u32 periphid = 0;


	ret = gpio_request(sdi0_en, "level shifter enable");
	if (!ret)
		ret = gpio_request(sdi0_vsel,
					"level shifter 1v8-3v select");

	if (ret) {
		pr_warning("unable to config sdi0 gpios for level shifter.\n");
		return;
	}

	
	gpio_direction_output(sdi0_vsel, 0);
	gpio_direction_output(sdi0_en, 1);


	db8500_add_sdi0(&csndug_sdi0_data, periphid);
	db8500_add_sdi1(&csndug_sdi1_data, periphid);
}

void csndug_sdi_tc35892_init(void)
{
	csndug_sdi0_data.gpio_cd = GPIO_SDMMC_CD;
	sdi0_en = GPIO_SDMMC_EN;
	sdi0_vsel = GPIO_SDMMC_1V8_3V_SEL;
	sdi0_sdi1_configure();
}
#endif 


#ifdef CONFIG_STE_DMA40
struct stedma40_chan_cfg csndug_sdi2_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV28_SD_MM2_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};

static struct stedma40_chan_cfg csndug_sdi2_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV28_SD_MM2_TX,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};
#endif

static unsigned int csndug_MMC_slot_type = MMC_TYPE_MMC;
static struct mmci_platform_data csndug_sdi2_data = {
	.ocr_mask	= MMC_VDD_29_30 | MMC_VDD_30_31,
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA |
				MMC_CAP_8_BIT_DATA |
				MMC_CAP_MMC_HIGHSPEED |
				MMC_CAP_ERASE |
				MMC_CAP_CMD23,
	.capabilities2	= MMC_CAP2_NO_SLEEP_CMD,
	.gpio_cd	= -1,
	.gpio_wp	= -1,
	.slot_type	= &csndug_MMC_slot_type,

#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &csndug_sdi2_dma_cfg_rx,
	.dma_tx_param	= &csndug_sdi2_dma_cfg_tx,
#endif
};

void __init csndug_sdi_init(void)
{
	
	u32 periphid = 0x10480180;

	db8500_add_sdi2(&csndug_sdi2_data, periphid);

	if (!modem_own_sd_card()) {

		db8500_add_sdi0(&csndug_sdi0_data, periphid);
	} else {
		
		printk(KERN_INFO "SD-card interface is used by modem!\n");
		modem_sdi0_configure();
	}

	db8500_add_sdi1(&csndug_sdi1_data, periphid);


}
