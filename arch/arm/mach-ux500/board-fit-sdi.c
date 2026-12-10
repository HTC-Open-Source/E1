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
#include "board-fit.h"
#include "pins-db8500.h"
#include "pins.h"


/*
 * SDI 0 (MicroSD slot)
 */

/* GPIO pins used by the sdi0 level shifter */
static int sdi0_en = GPIO_SDMMC_EN;
static int sdi0_vsel = GPIO_SDMMC_1V8_3V_SEL;

static int fit_sdi0_ios_handler(struct device *dev, struct mmc_ios *ios,
				   enum rpm_status pm)
{
	int ret = 0;
	static int power_mode = -1;

	if (power_mode == ios->power_mode)
		return 0;

	switch (ios->power_mode) {
	case MMC_POWER_UP:
		break;
	case MMC_POWER_ON:
		/*
		 * Level shifter voltage should depend on vdd to when deciding
		 * on either 1.8V or 2.9V. Once the decision has been made the
		 * level shifter must be disabled and re-enabled with a changed
		 * select signal in order to switch the voltage. Since there is
		 * no framework support yet for indicating 1.8V in vdd, use the
		 * default 2.9V.
		 */
		ret = gpio_request(GPIO_SDMMC_EN, "level shift enable");
		if (!ret)
			gpio_direction_output(GPIO_SDMMC_EN, 1);
		else
			printk(KERN_ERR "[MMC_SD]%s level shift enable failed %d\n", __func__ , ret);
		gpio_free(GPIO_SDMMC_EN);

		udelay(100);
		ret = gpio_request(GPIO_SDMMC_1V8_3V_SEL, "SDMMC_1V8_3V_SEL enable");
		if (!ret)
		  gpio_direction_output(GPIO_SDMMC_1V8_3V_SEL, 1);
		else
			printk(KERN_ERR "[MMC_SD]%s GPIO_SDMMC_1V8_3V_SEL enable failed, %d\n", __func__, ret);

		gpio_free(GPIO_SDMMC_1V8_3V_SEL);
		udelay(100);
		break;
	case MMC_POWER_OFF:
		ret = gpio_request(GPIO_SDMMC_EN, "level shift disable");
//HTC_KER_MARK: FIXME, prevent power of SDCard be turned off.
//		if (!ret)
//			gpio_direction_output(GPIO_SDMMC_EN, 0);
//		else
//			printk(KERN_ERR "[MMC_SD]%s level shift disable failed\n", __func__);
		gpio_free(GPIO_SDMMC_EN);

//HTC_KER_MARK: FIXME, prevent power of SDCard be turned off.
		ret = gpio_request(GPIO_SDMMC_1V8_3V_SEL, "SDMMC_1V8_3V_SEL enable");
//		if (!ret)
//		  gpio_direction_output(GPIO_SDMMC_1V8_3V_SEL, 0);
//		else
//			printk(KERN_ERR "[MMC_SD]%s GPIO_SDMMC_1V8_3V_SEL enable failed, %d\n", __func__, ret);

		gpio_free(GPIO_SDMMC_1V8_3V_SEL);
		//udelay(100);
		break;
	}

	power_mode = ios->power_mode;

	return 0;
}

#ifdef CONFIG_STE_DMA40
struct stedma40_chan_cfg fit_sdi0_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type = DB8500_DMA_DEV1_SD_MMC0_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
	.use_fixed_channel = true,
	.phy_channel = 0,
};

static struct stedma40_chan_cfg fit_sdi0_dma_cfg_tx = {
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

static void sdi0_configure(void)
{
	int ret = 0;

	nmk_config_pin(GPIO18_MC0_CMDDIR, false);
	nmk_config_pin(GPIO19_MC0_DAT0DIR, false);
	nmk_config_pin(GPIO20_MC0_DAT2DIR, false);
	nmk_config_pin(GPIO21_GPIO | PIN_OUTPUT_LOW, false);
	nmk_config_pin(GPIO31_GPIO | PIN_INPUT_PULLUP, false);
	ret = gpio_request(GPIO_SDMMC_EN, "level shift enable");
	if (!ret)
		gpio_direction_output(GPIO_SDMMC_EN, 1);
	else
		printk(KERN_ERR "[MMC_SD]%slevel shift enable failed\n", __func__);
	gpio_free(GPIO_SDMMC_EN);
	ret = gpio_request(GPIO_SDMMC_1V8_3V_SEL, "SDMMC_1V8_3V_SEL enable");
	if (!ret)
	  gpio_direction_output(GPIO_SDMMC_1V8_3V_SEL, 1);
	else
		printk(KERN_ERR "[MMC_SD]%s GPIO_SDMMC_1V8_3V_SEL enable failed, %d\n", __func__, ret);

	gpio_free(GPIO_SDMMC_1V8_3V_SEL);
	udelay(100);

	nmk_config_pin(GPIO22_MC0_FBCLK, false);
	nmk_config_pin(GPIO23_MC0_CLK, false);
	nmk_config_pin(GPIO24_MC0_CMD, false);
	nmk_config_pin(GPIO25_MC0_DAT0, false);
	nmk_config_pin(GPIO26_MC0_DAT1, false);
	nmk_config_pin(GPIO27_MC0_DAT2, false);
	nmk_config_pin(GPIO28_MC0_DAT3, false);
}

static void modem_sdi0_configure(void)
{
	int ret = 0;

	/* pin 23-28, 4-bit MicroSD */
	nmk_config_pin(GPIO23_STMMOD_CLK, false);
	nmk_config_pin(GPIO24_UARTMOD_RXD, false);
	nmk_config_pin(GPIO25_STMMOD_DAT0, false);
	nmk_config_pin(GPIO26_STMMOD_DAT1, false);
	nmk_config_pin(GPIO27_STMMOD_DAT2, false);
	nmk_config_pin(GPIO28_STMMOD_DAT3, false);

	nmk_config_pin(GPIO18_GPIO | PIN_OUTPUT_LOW, false);
	nmk_config_pin(GPIO19_GPIO | PIN_OUTPUT_HIGH, false);
	nmk_config_pin(GPIO20_GPIO | PIN_OUTPUT_HIGH, false);
	/* pin 21 intentionally not included */
	nmk_config_pin(GPIO22_GPIO | PIN_INPUT_NOPULL, false);

	ret = gpio_request(GPIO200_GPIO, "level shift enable");
	if (!ret)
		gpio_direction_output(GPIO200_GPIO, 1);
	else
		printk(KERN_ERR "level shift enable failed\n");

	gpio_free(GPIO200_GPIO);

	return ;
}

static struct mmci_platform_data fit_sdi0_data = {
	.ios_handler	= fit_sdi0_ios_handler,
	.ocr_mask	= MMC_VDD_29_30,
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA |
				MMC_CAP_SD_HIGHSPEED |
				MMC_CAP_MMC_HIGHSPEED |
				MMC_CAP_UHS_SDR12 |
				MMC_CAP_UHS_SDR25,
	.capabilities2	= MMC_CAP2_DETECT_ON_ERR,
	.gpio_cd        = 31,
	.gpio_wp        = -1,
	.cd_invert      = 1,

	.sigdir		= MCI_ST_FBCLKEN |
				MCI_ST_CMDDIREN |
				MCI_ST_DATA0DIREN |
				MCI_ST_DATA2DIREN,

#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &fit_sdi0_dma_cfg_rx,
	.dma_tx_param	= &fit_sdi0_dma_cfg_tx,
#endif

};

/*
 * SDI1 (SDIO WLAN)
 */
#ifdef SDIO_DMA_ON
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
#endif

static struct mmci_platform_data fit_sdi1_data = {
	.ocr_mask	= MMC_VDD_29_30,
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA,
	.gpio_cd	= -1,
	.gpio_wp	= -1,
#ifdef SDIO_DMA_ON

#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &sdi1_dma_cfg_rx,
	.dma_tx_param	= &sdi1_dma_cfg_tx,
#endif

#endif
};

#if 0  //[HTC_REMOVE_FOR_STABILITY]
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

	/* Select the default 2.9V and enable level shifter */
	gpio_direction_output(sdi0_vsel, 0);
	gpio_direction_output(sdi0_en, 1);


	db8500_add_sdi0(&fit_sdi0_data, periphid);
	db8500_add_sdi1(&fit_sdi1_data, periphid);
}

void fit_sdi_tc35892_init(void)
{
	fit_sdi0_data.gpio_cd = GPIO_SDMMC_CD;
	sdi0_en = GPIO_SDMMC_EN;
	sdi0_vsel = GPIO_SDMMC_1V8_3V_SEL;
	sdi0_sdi1_configure();
}
#endif //[HTC_REMOVE_FOR_STABILITY]

/*
 * SDI 2 (POP eMMC, not on DB8500ed)
 */

#ifdef CONFIG_STE_DMA40
struct stedma40_chan_cfg fit_sdi2_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV28_SD_MM2_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};

static struct stedma40_chan_cfg fit_sdi2_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV28_SD_MM2_TX,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};
#endif

static struct mmci_platform_data fit_sdi2_data = {
	.ocr_mask	= MMC_VDD_165_195,
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA |
				MMC_CAP_8_BIT_DATA |
				MMC_CAP_MMC_HIGHSPEED |
				MMC_CAP_ERASE |
				MMC_CAP_CMD23,
	.capabilities2	= MMC_CAP2_NO_SLEEP_CMD,
	.gpio_cd	= -1,
	.gpio_wp	= -1,

#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &fit_sdi2_dma_cfg_rx,
	.dma_tx_param	= &fit_sdi2_dma_cfg_tx,
#endif
};

/*
 * SDI 4 (on-board eMMC)
 */

#ifdef CONFIG_STE_DMA40
struct stedma40_chan_cfg fit_sdi4_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV42_SD_MM4_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};

static struct stedma40_chan_cfg fit_sdi4_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV42_SD_MM4_TX,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
};
#endif

static struct mmci_platform_data fit_sdi4_data = {
	.f_max		= 50000000,
	.capabilities	= MMC_CAP_4_BIT_DATA |
				MMC_CAP_8_BIT_DATA |
				MMC_CAP_MMC_HIGHSPEED |
				MMC_CAP_CMD23,
	.gpio_cd	= -1,
	.gpio_wp	= -1,

#ifdef CONFIG_STE_DMA40
	.dma_filter	= stedma40_filter,
	.dma_rx_param	= &fit_sdi4_dma_cfg_rx,
	.dma_tx_param	= &fit_sdi4_dma_cfg_tx,
#endif

};

void __init fit_sdi_init(void)
{
	/* v2 has a new version of this block that need to be forced */
	u32 periphid = 0x10480180;

	db8500_add_sdi2(&fit_sdi2_data, periphid);/*EMMC*/

	if (!modem_own_sd_card()) {
		sdi0_configure();
		db8500_add_sdi0(&fit_sdi0_data, periphid);
	} else {
		/* If SD-card is used by modem, don't load SD driver */
		printk(KERN_INFO "SD-card interface is used by modem!\n");
		modem_sdi0_configure();
	}

	db8500_add_sdi1(&fit_sdi1_data, periphid);/*SDIO WLAN*/


	/*
	 * On boards with the TC35892 GPIO expander, sdi0 and sdi1 will finally
	 * be added when the TC35892 initializes and calls
	 * fit_sdi_tc35892_init() above.
	 */
}
