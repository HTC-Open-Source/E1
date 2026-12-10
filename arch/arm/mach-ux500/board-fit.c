/*
 * Copyright (C) 2008-2009 ST-Ericsson
 *
 * Author: Srinidhi KASAGAR <srinidhi.kasagar@stericsson.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2, as
 * published by the Free Software Foundation.
 *
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#include <linux/i2c.h>
#include <linux/gpio.h>
#include <linux/amba/bus.h>
#include <linux/amba/pl022.h>
#include <linux/amba/serial.h>
#include <linux/spi/spi.h>
#include <linux/hsi/hsi.h>
#include <linux/mfd/ab8500.h>
#include <linux/regulator/ab8500.h>
#include <linux/mfd/tc3589x.h>
#include <linux/mfd/abx500/ab8500-gpio.h>
#include <linux/regulator/fixed.h>
#include <linux/leds-lp5521.h>
#include <linux/input.h>
#include <linux/smsc911x.h>
#include <linux/gpio_keys.h>
#include <linux/delay.h>
#include <linux/mfd/abx500/ab8500-denc.h>
#include <linux/spi/stm_msp.h>
#include <linux/leds_pwm.h>
#include <linux/pwm_backlight.h>
#include <linux/leds.h>
#include <linux/mfd/abx500/ux500_sysctrl.h>
#include <linux/input/abx500-accdet.h>
#include <linux/cpuidle-dbx500.h>
#include <linux/usb/android_board.h>
#include <linux/akm8975.h>
#include <linux/bma250.h>
#include <mach/board_htc.h>

#include <asm/mach-types.h>
#include <asm/mach/arch.h>

#include <plat/gpio-nomadik.h>
#include <plat/i2c.h>
#include <plat/ste_dma40.h>
#include <plat/pincfg.h>

#include <mach/hardware.h>
#include <mach/setup.h>
#include <mach/devices.h>
#include <mach/irqs.h>
#include <mach/ste-dma40-db8500.h>
#include <../../../drivers/staging/android/timed_gpio.h>
#ifdef CONFIG_U8500_SIM_DETECT
#include <mach/sim_detect.h>
#endif
#include <mach/crypto-ux500.h>
#include <mach/pm.h>

#include <video/av8100.h>

//#ifdef CONFIG_KEYBOARD_NOMADIK_SKE
//#include <plat/ske.h>
//#endif

#include "pins.h"
#include "pins-db8500.h"
#include "devices-db8500.h"
#include "board-fit.h"
#include "board-fit-regulators.h"
#include "board-fit-bm.h"
#include "board-ux500-usb.h"

#ifdef CONFIG_INPUT_CAPELLA_CM3628
#include <linux/cm3628.h>
#endif
#ifdef CONFIG_INPUT_CAPELLA_CM36282
#include <linux/cm36282.h>
#endif

#define PRCM_DEBUG_NOPWRDOWN_VAL	0x194
#define ARM_DEBUG_NOPOWER_DOWN_REQ	1

/* HTC_PROC_EMMC_START */
#include <mach/board.h>
#include <mach/board_htc.h>
#include <linux/proc_fs.h>
/* HTC_PROC_EMMC_END */

#ifdef CONFIG_SPI_AIC3254
#define AUD_A3254_RST 219
#endif

#include <mach/htc_flashlight.h>
#include <mach/htc_headset_mgr.h>
#include <mach/htc_headset_gpio.h>
#include <linux/leds.h>

/* Vibrator*/
static struct timed_gpio timed_gpios_str[] = {
	{
		.name = "vibrator",
		.gpio = 206,
		.max_timeout = 15000,
	},
};

static struct timed_gpio_platform_data timed_gpio_data = {
	.num_gpios	= ARRAY_SIZE(timed_gpios_str),
	.gpios		= timed_gpios_str,
};

static struct platform_device timed_gpios = {
	.name	= TIMED_GPIO_NAME,
	.id		= -1,
	.dev	= 	{
					.platform_data  = &timed_gpio_data,
				},
};
/* HTC_HEADSET_GPIO Driver */
static struct htc_headset_gpio_platform_data htc_headset_gpio_data = {
	.hpin_gpio			= 205,
	.key_gpio			= 218,
	.key_enable_gpio	= 0,
	.mic_select_gpio	= 0,
	.adc_remote			= {0, 50, 51, 166, 166, 400},
};
static struct headset_adc_config htc_headset_mgr_config[] = {
	{
		.type = HEADSET_MIC,
		.adc_max = 1900,
		.adc_min = 1303,
	},
	{
		.type = HEADSET_BEATS,
		.adc_max = 1303,
		.adc_min = 960,
	},
	{
		.type = HEADSET_BEATS_SOLO,
		.adc_max = 959,
		.adc_min = 593,
	},
	{
		.type = HEADSET_NO_MIC, /* HEADSET_INDICATOR */
		.adc_max = 592,
		.adc_min = 267,
	},
	{
		.type = HEADSET_NO_MIC,
		.adc_max = 266,
		.adc_min = 0,
	},
};
static struct platform_device htc_headset_gpio = {
	.name	= "HTC_HEADSET_GPIO",
	.id		= -1,
	.dev	=	{
					.platform_data	= &htc_headset_gpio_data,
				},
};


/* HTC_HEADSET_MGR Driver */
static struct platform_device *headset_devices[] = {
	&htc_headset_gpio,
	/* Please put the headset detection driver on the last */
};

static struct htc_headset_mgr_platform_data htc_headset_mgr_data = {
	.driver_flag			= 0,
	.headset_devices_num	= ARRAY_SIZE(headset_devices),
	.headset_devices		= headset_devices,
	.headset_config_num		= ARRAY_SIZE(htc_headset_mgr_config),
	.headset_config			= htc_headset_mgr_config,
};
static struct platform_device htc_headset_mgr = {
	.name	= "HTC_HEADSET_MGR",
	.id		= -1,
	.dev	= 	{
					.platform_data	= &htc_headset_mgr_data,
				},
};

#ifdef CONFIG_HTC_FLASHLIGHT

#define HTC_EVM_FLASH_EN 150
#define HTC_EVM_TORCH_EN 152

static void config_flashlight_gpios(void){
	static pin_cfg_t flashlight_gpio_table[] = {
		/*  Enable the flash Active :H */
		GPIO150_IP_GPIO1 | PIN_OUTPUT_LOW, /*  FLASH_EN */
		/*  FLASH Torch Enable Active :H */
		GPIO152_GPIO | PIN_OUTPUT_LOW, /*  TORCH_EN */
	};

	nmk_config_pins(flashlight_gpio_table, ARRAY_SIZE(flashlight_gpio_table));
}

static struct flashlight_platform_data flashlight_data = {
	.gpio_init              = config_flashlight_gpios,
	.torch                  = HTC_EVM_TORCH_EN,
	.flash                  = HTC_EVM_FLASH_EN,
	.flash_duration_ms      = 600,
	.chip_model             = AAT3177,
};

static struct platform_device flashlight_device = {
	.name = FLASHLIGHT_NAME,
	.dev = {
		.platform_data  = &flashlight_data,
	},
};
#endif

#ifdef	CONFIG_TOUCHSCREEN_SYNAPTICS_3200
	#include <linux/synaptics_i2c_rmi.h>
	
#endif
#ifdef	CONFIG_TOUCHSCREEN_ATMEL
	#include <linux/atmel_qt602240.h>
#endif
#ifdef CONFIG_TOUCHSCREEN_HIMAX
	#include <plat/gpio-nomadik.h>
	#include <linux/himax8526a.h>
	#include <linux/delay.h>
#endif

/* Touch Screen */
struct fit_ts_extra {
	struct ux500_pins *pins;
	struct regulator *regulator_1v8;
	struct regulator *regulator_3v3;
	int power_enabled;
};

/* Keys/buttons connected directly to GPIO pins */
static struct gpio_keys_button gpio_keys[] = {
	{
		.gpio		= 223,
		.code		= KEY_POWER,
		.desc		= "Power",
		.active_low	= 1,
		/* This is the power key, wake from platform sleep */
		.wakeup		= 1,
	},
	{
		.gpio		= 224,
		.code		= KEY_VOLUMEUP,
		.desc		= "VolUp",
		.active_low	= 1,
	},
	{
		.gpio		= 225,
		.code		= KEY_VOLUMEDOWN,
		.desc		= "VolDown",
		.active_low	= 1,
	},
};

static struct gpio_keys_platform_data gpio_keys_data = {
	.buttons	= gpio_keys,
	.nbuttons	= ARRAY_SIZE(gpio_keys),
};

static struct platform_device gpio_keys_device = {
	.name			= "gpio-keys",
	.id				= -1,
	.num_resources	= 0,
	.dev			=	{
							.platform_data	= &gpio_keys_data,
						}
};

static void __init add_gpio_keys(void)
{
	platform_device_register(&gpio_keys_device);
}

#ifdef CONFIG_AB8500_DENC
static struct ab8500_denc_platform_data ab8500_denc_pdata = {
	.ddr_enable = true,
	.ddr_little_endian = false,
};
#endif

static struct ab8500_gpio_platform_data ab8500_gpio_pdata = {
	.gpio_base		= AB8500_PIN_GPIO(1),
	.irq_base		= MOP500_AB8500_VIR_GPIO_IRQ_BASE,
	/*
	 * config_reg is the initial configuration of ab8500 pins.
	 * The pins can be configured as GPIO or alt functions based
	 * on value present in GpioSel1 to GpioSel6 and AlternatFunction
	 * register. This is the array of 7 configuration settings.
	 * One has to compile time decide these settings. Below is the
	 * explanation of these setting
	 * GpioSel1 = 0x0F => Pin GPIO1 (SysClkReq2)
	 *                    Pin GPIO2 (SysClkReq3)
	 *                    Pin GPIO3 (SysClkReq4)
	 *                    Pin GPIO4 (SysClkReq6) are configured as GPIO
	 * GpioSel2 = 0x9E => Pins GPIO10 to GPIO13 are configured as GPIO
	 * GpioSel3 = 0x80 => Pin GPIO24 (SysClkReq7) is configured as GPIO
	 * GpioSel4 = 0x01 => Pin GPIO25 (SysClkReq8) is configured as GPIO
	 * GpioSel5 = 0x78 => Pin GPIO36 (ApeSpiClk)
	 *		      Pin GPIO37 (ApeSpiCSn)
	 *		      Pin GPIO38 (ApeSpiDout)
	 *		      Pin GPIO39 (ApeSpiDin) are configured as GPIO
	 * GpioSel6 = 0x02 => Pin GPIO42 (SysClkReq5) is configured as GPIO
	 * AlternaFunction = 0x00 => If Pins GPIO10 to 13 are not configured
	 * as GPIO then this register selectes the alternate functions
	 */
	/*
	.config_reg 	= {0x0F, 0x9E, 0x80, 0x01, 0x78, 0x02, 0x00},
	*/
	/*
	 * HTC: Only set function as GPIO or Alter prevent some one change it
	 */
	.config_reg = {0xEF, 0xFF, 0xF0, 0xFF, 0x04, 0x02, 0x00},

	/*
	 * config_direction allows for the initial GPIO direction to
	 * be set. For Snowball we set GPIO26 to output.
	 */
	.config_direction  = {0x00, 0x00, 0x00, 0x02, 0x00, 0x00},

	/*
	 * config_pullups allows for the intial configuration of the
	 * GPIO pullup/pulldown configuration.
	 */
	.config_pullups    = {0xE0, 0x01, 0x00, 0x00, 0x00, 0x00},
};

static struct ab8500_sysctrl_platform_data ab8500_sysctrl_pdata = {
	/*
	 * SysClkReq1RfClkBuf - SysClkReq8RfClkBuf
	 * The initial values should not be changed because of the way
	 * the system works today
	 */
	.initial_req_buf_config
			= {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
};

#ifdef CONFIG_INPUT_AB8500_ACCDET
static struct abx500_accdet_platform_data ab8500_accdet_pdata = {
	.btn_keycode = KEY_MEDIA,
	.accdet1_dbth = ACCDET1_TH_1200mV | ACCDET1_DB_70ms,
	.accdet2122_th = ACCDET21_TH_1000mV | ACCDET22_TH_1000mV,
	.video_ctrl_gpio = AB8500_PIN_GPIO(35),
};
#endif

#ifdef CONFIG_MODEM_U8500
static struct platform_device u8500_modem_dev = {
	.name = "u8500-modem",
	.id   = 0,
	.dev  = {
		.platform_data = NULL,
	},
};
#endif

static struct dbx500_cpuidle_platform_data db8500_cpuidle_platform_data = {
	.wakeups = PRCMU_WAKEUP(ARM) | PRCMU_WAKEUP(RTC) | PRCMU_WAKEUP(ABB),
};

struct platform_device db8500_cpuidle_device = {
	.name	= "dbx500-cpuidle",
	.id	= -1,
	.dev	= {
		.platform_data = &db8500_cpuidle_platform_data,
	},
};

static struct ab8500_platform_data ab8500_platdata = {
	.irq_base	= MOP500_AB8500_IRQ_BASE,
	.regulator	= &ab8500_regulator_plat_data,
#ifdef CONFIG_AB8500_DENC
	.denc		= &ab8500_denc_pdata,
#endif
	.battery	= &ab8500_bm_data,
	.charger	= &ab8500_charger_plat_data,
	.btemp		= &ab8500_btemp_plat_data,
	.fg		= &ab8500_fg_plat_data,
	.chargalg	= &ab8500_chargalg_plat_data,
	.gpio		= &ab8500_gpio_pdata,
	.usb		= &abx500_usbgpio_plat_data,
	.sysctrl	= &ab8500_sysctrl_pdata,
	.pwmled		= &ab8500_pwmled_plat_data,
#ifdef CONFIG_INPUT_AB8500_ACCDET
	.accdet = &ab8500_accdet_pdata,
#endif
#ifdef CONFIG_PM
	.pm_power_off = true,
#endif
	.thermal_time_out = 20, /* seconds */
	.func = &ab8500_func_plat_data, /* HTC_KER_ADD ken, porting form FIT#U */
};

static struct resource ab8500_resources[] = {
	[0] = {
		.start	= IRQ_DB8500_AB8500,
		.end	= IRQ_DB8500_AB8500,
		.flags	= IORESOURCE_IRQ
	}
};

struct platform_device ab8500_device = {
	.name = "ab8500-i2c",
	.id = 0,
	.dev = {
		.platform_data = &ab8500_platdata,
	},
	.num_resources = 1,
	.resource = ab8500_resources,
};

#ifdef	CONFIG_TOUCHSCREEN_ATMEL

#define FIT_TS_GPIO_IRQ 202
#define FIT_TS_GPIO_RESET 204

static int fit_ts_atmel_init(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	int err = 0;
	struct fit_ts_extra *extra;

	dev_dbg(dev, "%s() Enter\n", __func__);

	/* Alloc memory for our own extra data */
	extra = kzalloc(sizeof(struct fit_ts_extra), GFP_KERNEL);
	if (!extra) {
		dev_err(dev, "ERROR: Memory alloc failed\n");
		err = -ENOMEM;
		goto err_alloc;
	}
	/* Hook the data for other callbacks to use */
	pdata->extra = extra;

	/* Get the GPIO pins config we will be using */
	extra->pins = ux500_pins_get(ATMEL_QT602240_NAME);


	if (!extra->pins) {
		dev_err(dev, "ERROR: Couldn't get gpio config \n");
		err = -ENOENT;
		goto err_pins_cfg;
	}

	/*
	* Request the GPIO pinss we are using. The main driver
	 * doesn't know here are any GPIO pins involved. Only which irq
	 * number to use for the interrupt
	*/
	err = gpio_request(FIT_TS_GPIO_IRQ, ATMEL_QT602240_NAME " irq");

	if (err) {
		dev_err(dev, "ERROR: Could not request irq gpio %d.\n",
			FIT_TS_GPIO_IRQ);
		goto err_irq_pin;
	}

	err = gpio_request(FIT_TS_GPIO_RESET,
	ATMEL_QT602240_NAME " reset");

	if (err) {
		dev_err(dev, "ERROR: Could not request reset gpio %d.\n",
			FIT_TS_GPIO_RESET);
		goto err_reset_pin;
	}

	/* Get the 3.3V regulator from Vaux2 on AB8500 */
	extra->regulator_3v3 = regulator_get(dev, "v-touch_3v3");
	if (IS_ERR(extra->regulator_3v3)) {
		err = PTR_ERR(extra->regulator_3v3);
		dev_err(dev, "ERROR: Regulator 'v-touch_3v3' not found.\n");
		goto err_regu_3v3;
	}
	dev_dbg(dev, "%s() Leave successfully\n", __func__);

	return 0;


err_regu_3v3:
	regulator_put(extra->regulator_3v3);
/*
err_regu_1v8:
	regulator_put(extra->regulator_1v8);
*/
err_reset_pin:
	gpio_free(FIT_TS_GPIO_RESET);
err_irq_pin:
	gpio_free(FIT_TS_GPIO_IRQ);
err_pins_cfg:
	ux500_pins_put(extra->pins);
err_alloc:
	kfree(extra);
	pdata->extra = NULL;
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static int fit_ts_atmel_enable(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	int err = 0;
	struct fit_ts_extra *extra = pdata->extra;

	dev_dbg(dev, "%s() Enter\n", __func__);

	/* We need to enable the pin cfg each time, as GPIO block might
	 * also have lost power if we been into really deep power save
	 */
	err = ux500_pins_enable(extra->pins);
	if (err) {
		dev_err(dev, "ERROR: Couldn't enable pins config.\n");
		goto err_pins_cfg;
	}

	/* The config pdata->power_keep_on can make disable skip disabling
	 * power. In such case, we will be called again, and power is already
	 * enabled. Skip reenable the power if so.
	 */
	if (extra->power_enabled) {
		dev_dbg(dev, "Power is already enabled.\n");
		goto out;
	}

	/* Enabling the reset signal */
	gpio_set_value(FIT_TS_GPIO_RESET, 0); /* Reset */

	/* Enable regulators */
	err = regulator_enable(extra->regulator_3v3);
	if (err) {
		dev_err(dev, "ERROR: Can't enable 3.3v regulator.\n");
		goto err_regu_3v3;
	}

	/* Release reset */
	gpio_set_value(FIT_TS_GPIO_RESET, 1);

	/* Give some time for the touch panel to start, before the driver
	 * probes it via I2C.
	 */
	msleep(50);

	/* Save state */
	extra->power_enabled = true;

err_pins_cfg:
err_regu_3v3:
/* err_regu_1v8: */
out:
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static int fit_ts_atmel_disable(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	int err = 0;
	struct fit_ts_extra *extra = pdata->extra;
	dev_dbg(dev, "%s() Enter\n", __func__);

	if (pdata->power_keep_on) {
		dev_dbg(dev, "Configured to keep power enabled. "
			"Skipping power disable.\n");
		goto out;
	}

	/* Start with enabling the reset signal */
	gpio_set_value(FIT_TS_GPIO_RESET, 0); /* Reset */

	/* Disable regulators */
	err = regulator_disable(extra->regulator_3v3);
	if (err) {
		dev_err(dev, "ERROR: Can't disable 3.3v regulator.\n");
		goto err_regu_3v3;
	}

	/* Save state */
	extra->power_enabled = false;

	/* We can't disable the pin cfg here as we are still using the reset */

err_regu_3v3:
/* err_regu_1v8: */
out:
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static void fit_ts_atmel_exit(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	struct fit_ts_extra *extra = pdata->extra;
	dev_dbg(dev, "%s() Enter\n", __func__);

	if (extra->power_enabled) {
		(void) regulator_disable(extra->regulator_1v8);
		(void) regulator_disable(extra->regulator_3v3);
	}
	regulator_put(extra->regulator_3v3);
	regulator_put(extra->regulator_1v8);

	gpio_free(FIT_TS_GPIO_RESET);
	gpio_free(FIT_TS_GPIO_IRQ);

	(void) ux500_pins_disable(extra->pins);
	ux500_pins_put(extra->pins);

	kfree(extra);
	pdata->extra = NULL;
	dev_dbg(dev, "%s() Leave\n", __func__);
}

struct atmel_i2c_platform_data atmel_qt6x_data[] = {
	{
		.version = 0x0021,
		.abs_x_min = 3,
		.abs_x_max = 1015,
		.abs_y_min = 50,
		.abs_y_max = 945,
		.abs_pressure_min = 0,
		.abs_pressure_max = 255,
		.abs_width_min = 0,
		.abs_width_max = 20,
		.gpio_irq = FIT_TS_GPIO_IRQ,
		.unlock_attr = 1,
		.config_T6 = {0, 0, 0, 0, 0, 0},
		.config_T7 = {15, 10, 50},
		.config_T8 = {8, 0, 5, 2, 0, 0, 5, 15, 4, 170},
		.config_T9 = {139, 0, 0, 19, 11, 0, 16, 30, 2, 1, 0, 10, 5, 15, 4, 5, 5, 5, 0, 0, 0, 0, 205, 250, 35, 40, 160, 40, 143, 75, 20, 10},
		.config_T15 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T18 = {0, 0},
		.config_T19 = {3, 0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T20 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T22 = {15, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 7, 18, 255, 255, 0},
		.config_T23 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T24 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T25 = {3, 0, 28, 37, 124, 21, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T28 = {0, 0, 3, 4, 8, 60},
		.object_crc = {0xDA, 0x9A, 0xC1},
		.cable_config = {35, 25, 8, 16},
		.GCAF_level = {20, 24, 28, 40, 63},

		.init = fit_ts_atmel_init,
		.enable = fit_ts_atmel_enable,
		.disable = fit_ts_atmel_disable,
		.exit = __devexit_p(fit_ts_atmel_exit),

		/* Setting (changeable by driver) to never disable the regulators for
		 * the touch panel. In order to have the fastest recovery from
		 * suspend state we can't wait for power to be reenabled.
		 */
		.power_keep_on = 1,
	},
	{
		.version = 0x0020,
		.abs_x_min = 3,
		.abs_x_max = 1015,
		.abs_y_min = 50,
		.abs_y_max = 945,
		.abs_pressure_min = 0,
		.abs_pressure_max = 255,
		.abs_width_min = 0,
		.abs_width_max = 20,
		.gpio_irq = FIT_TS_GPIO_IRQ,
		.unlock_attr = 1,
		.config_T6 = {0, 0, 0, 0, 0, 0},
		.config_T7 = {15, 10, 50},
		.config_T8 = {8, 0, 5, 2, 0, 0, 5, 15, 4, 170},
		.config_T9 = {139, 0, 0, 19, 11, 0, 16, 30, 2, 1, 0, 10, 5, 15, 4, 5, 5, 5, 0, 0, 0, 0, 205, 250, 35, 40, 160, 40, 143, 75, 20, 10},
		.config_T15 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T18 = {0, 0},
		.config_T19 = {3, 0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T20 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T22 = {15, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 7, 18, 255, 255, 0},
		.config_T23 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T24 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T25 = {3, 0, 28, 37, 124, 21, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T28 = {0, 0, 3, 4, 8, 60},
		.object_crc = {0xDA, 0x9A, 0xC1},
		.cable_config = {35, 25, 8, 16},
		.GCAF_level = {20, 24, 28, 40, 63},

		.init = fit_ts_atmel_init,
		.enable = fit_ts_atmel_enable,
		.disable = fit_ts_atmel_disable,
		.exit = __devexit_p(fit_ts_atmel_exit),

		/* Setting (changeable by driver) to never disable the regulators for
		 * the touch panel. In order to have the fastest recovery from
		 * suspend state we can't wait for power to be reenabled.
		 */
		.power_keep_on = 1,
	},
	{
		.version = 0x0016,
		.abs_x_min = 3,
		.abs_x_max = 1015,
		.abs_y_min = 50,
		.abs_y_max = 945,
		.abs_pressure_min = 0,
		.abs_pressure_max = 255,
		.abs_width_min = 0,
		.abs_width_max = 20,
		.gpio_irq = FIT_TS_GPIO_IRQ,
		.unlock_attr = 1,
		.config_T6 = {0, 0, 0, 0, 0, 0},
		.config_T7 = {15, 10, 50},
		.config_T8 = {8, 0, 5, 2, 0, 0, 5, 15},
		.config_T9 = {139, 0, 0, 19, 11, 0, 16, 30, 2, 1, 0, 10, 5, 15, 4, 5, 5, 5, 0, 0, 0, 0, 205, 250, 35, 40, 160, 40, 143, 75, 20},
		.config_T15 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T18 = {0, 0},
		.config_T19 = {3, 0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T20 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T22 = {15, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 7, 18, 255, 255, 0},
		.config_T23 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T24 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T25 = {3, 0, 28, 37, 124, 21, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T27 = {0, 0, 0, 0, 0, 0, 0},
		.config_T28 = {0, 0, 3, 4, 8, 60},
		.cable_config = {35, 25, 8, 16},

		.init = fit_ts_atmel_init,
		.enable = fit_ts_atmel_enable,
		.disable = fit_ts_atmel_disable,
		.exit = __devexit_p(fit_ts_atmel_exit),

		/* Setting (changeable by driver) to never disable the regulators for
		 * the touch panel. In order to have the fastest recovery from
		 * suspend state we can't wait for power to be reenabled.
		 */
		.power_keep_on = 1,
	},
	{
		.version = 0x0010,
		.abs_x_min = 0,
		.abs_x_max = 2047,
		.abs_y_min = 0,
		.abs_y_max = 1890,

		.abs_pressure_min = 0,
		.abs_pressure_max = 255,
		.abs_width_min = 0,
		.abs_width_max = 20,
		.unlock_attr = 1,
		.config_T6 = {0, 0, 0, 0, 0, 0},
		.config_T7 = {16, 15, 50},
		.config_T8 = {25, 0, 5, 20, 0, 0, 0, 1, 0, 0},
		.config_T9 = {139, 0, 0, 19, 11, 0, 16, 40, 3, 1, 10, 10, 5, 33, 5, 20, 40, 10, 255, 7, 255, 7, 0, 0, 30, 40, 138, 60, 148, 75, 18, 17, 53, 58, 4},
		.config_T15 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T18 = {0, 0},
		.config_T19 = {3, 0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T23 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T24 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T25 = {3, 0, 4, 41, 88, 27, 0, 0, 0, 0, 0, 0, 0, 0},
		.config_T40 = {0, 0, 0, 0, 0},
		.config_T42 = {0, 0, 40, 35, 128, 2, 0, 10},
		.config_T46 = {0, 3, 8, 16, 0, 0, 0, 0, 0},
		.config_T47 = {0, 20, 50, 5, 2, 50, 40, 0, 0, 63},
		.config_T48 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
		.cable_config = {35, 25, 8, 16},
		.GCAF_level = {20, 24, 28, 40, 63},

		/* FIXME: Remove this.
		 * irq is configured by .irq pydtd_i2c1_devices
		 * Driver shouldn't need to know about gpio pinss
		 */
		.gpio_irq = FIT_TS_GPIO_IRQ,

		.init = fit_ts_atmel_init,
		.enable = fit_ts_atmel_enable,
		.disable = fit_ts_atmel_disable,
		.exit = __devexit_p(fit_ts_atmel_exit),

		/* Setting (changeable by driver) to never disable the regulators for
		 * the touch panel. In order to have the fastest recovery from
		 * suspend state we can't wait for power to be reenabled.
		 */
		.power_keep_on = 1,
	},
};

static ssize_t u8500_virtual_keys_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	return sprintf(buf,
	__stringify(EV_KEY) ":" __stringify(KEY_HOME)	":45:1026:70:80"
	":" __stringify(EV_KEY) ":" __stringify(KEY_MENU)	":200:1026:76:80"
	":" __stringify(EV_KEY) ":" __stringify(KEY_BACK)	":350:1026:80:80"
	":" __stringify(EV_KEY) ":" __stringify(KEY_SEARCH) ":495:1026:70:80"
	"\n");
}

static struct kobj_attribute u8500_virtual_keys_attr = {
	.attr = {
		.name = "virtualkeys.atmel-touchscreen",
		.mode = S_IRUGO,
	},
	.show = &u8500_virtual_keys_show,
};

static struct kobj_attribute u8500_virtual_keys_syn_attr = {
	.attr = {
		.name = "virtualkeys.synaptics-rmi-touchscreen",
		.mode = S_IRUGO,
	},
	.show = &u8500_virtual_keys_show,
};

static struct attribute *u8500_properties_attrs[] = {
	&u8500_virtual_keys_attr.attr,
	&u8500_virtual_keys_syn_attr.attr,
	NULL
};

static struct attribute_group u8500_properties_attr_group = {
	.attrs = u8500_properties_attrs,
};

static __init void init_virtual_keys(void)
{
	int ret = 0;
	struct kobject *properties_kobj;

	properties_kobj = kobject_create_and_add("board_properties", NULL);
	if (properties_kobj)
		ret = sysfs_create_group(properties_kobj,
		&u8500_properties_attr_group);
	if (!properties_kobj || ret)
		pr_err("Failed to create board_properties.\n");
}
#endif

#ifdef CONFIG_TOUCHSCREEN_HIMAX

#define FIT_TS_GPIO_RESET      204
#define FIT_TS_GPIO_IRQ        202
/*#define EVM_TP_LDO1_EN1           (208)*/
/*#define EVM_TP_LDO1_EN2           (209)*/

static int fit_ts_himax_init(struct device *dev,
	struct himax_i2c_platform_data *pdata)
{
	int err = 0;
	struct fit_ts_extra *extra;

	dev_dbg(dev, "%s() Enter\n", __func__);

	/* Alloc memory for our own extra data */
	extra = kzalloc(sizeof(struct fit_ts_extra), GFP_KERNEL);
	if (!extra) {
		dev_err(dev, "ERROR: Memory alloc failed\n");
		err = -ENOMEM;
		goto err_alloc;
	}
	/* Hook the data for other callbacks to use */
	pdata->extra = extra;

	/* Get the GPIO pins config we will be using */
	extra->pins = ux500_pins_get(HIMAX8526A_NAME);

	if (!extra->pins) {
		dev_err(dev, "ERROR: Couldn't get gpio config \n");
		err = -ENOENT;
		goto err_pins_cfg;
	}

	/*
	* Request the GPIO pinss we are using. The main driver
	 * doesn't know here are any GPIO pins involved. Only which irq
	 * number to use for the interrupt
	*/
	err = gpio_request(FIT_TS_GPIO_IRQ, HIMAX8526A_NAME " irq");

	if (err) {
		dev_err(dev, "ERROR: Could not request irq gpio %d.\n",
			FIT_TS_GPIO_IRQ);
		goto err_irq_pin;
	}

	err = gpio_request(FIT_TS_GPIO_RESET, HIMAX8526A_NAME " reset");

	if (err) {
		dev_err(dev, "ERROR: Could not request reset gpio %d.\n",
			FIT_TS_GPIO_RESET);
		goto err_reset_pin;
	}

	/* Get the 3.3V regulator from Vaux2 on AB8500 */
	extra->regulator_3v3 = regulator_get(dev, "v-touch_3v3");
	if (IS_ERR(extra->regulator_3v3)) {
		err = PTR_ERR(extra->regulator_3v3);
		dev_err(dev, "ERROR: Regulator 'v-touch_3v3' not found.\n");
		goto err_regu_3v3;
	}
	dev_dbg(dev, "%s() Leave successfully\n", __func__);

	return 0;


err_regu_3v3:
	regulator_put(extra->regulator_3v3);
/*
err_regu_1v8:
	regulator_put(extra->regulator_1v8);
*/
err_reset_pin:
	gpio_free(FIT_TS_GPIO_RESET);
err_irq_pin:
	gpio_free(FIT_TS_GPIO_IRQ);
err_pins_cfg:
	ux500_pins_put(extra->pins);
err_alloc:
	kfree(extra);
	pdata->extra = NULL;
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static int fit_ts_himax_enable(struct device *dev,
	struct himax_i2c_platform_data *pdata)
{
	int err = 0;
	struct fit_ts_extra *extra = pdata->extra;

	dev_dbg(dev, "%s() Enter\n", __func__);

	/* We need to enable the pin cfg each time, as GPIO block might
	 * also have lost power if we been into really deep power save
	 */
	err = ux500_pins_enable(extra->pins);
	if (err) {
		dev_err(dev, "ERROR: Couldn't enable pins config.\n");
		goto err_pins_cfg;
	}

	/* The config pdata->power_keep_on can make disable skip disabling
	 * power. In such case, we will be called again, and power is already
	 * enabled. Skip reenable the power if so.
	 */
	if (extra->power_enabled) {
		dev_dbg(dev, "Power is already enabled.\n");
		goto out;
	}

	/* Enabling the reset signal */
	gpio_set_value(FIT_TS_GPIO_RESET, 0); /* Reset */

	/* Enable regulators */
	err = regulator_enable(extra->regulator_3v3);
	if (err) {
		dev_err(dev, "ERROR: Can't enable 3.3v regulator.\n");
		goto err_regu_3v3;
	}

	/* Release reset */
	gpio_set_value(FIT_TS_GPIO_RESET, 1);

	/* Give some time for the touch panel to start, before the driver
	 * probes it via I2C.
	 */
	msleep(50);

	/* Save state */
	extra->power_enabled = true;

err_pins_cfg:
err_regu_3v3:
/* err_regu_1v8: */
out:
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static int fit_ts_himax_disable(struct device *dev,
	struct himax_i2c_platform_data *pdata)
{
	int err = 0;
	struct fit_ts_extra *extra = pdata->extra;
	dev_dbg(dev, "%s() Enter\n", __func__);

	if (pdata->power_keep_on) {
		dev_dbg(dev, "Configured to keep power enabled. "
			"Skipping power disable.\n");
		goto out;
	}

	/* Start with enabling the reset signal */
	gpio_set_value(FIT_TS_GPIO_RESET, 0); /* Reset */

	/* Disable regulators */
	err = regulator_disable(extra->regulator_3v3);
	if (err) {
		dev_err(dev, "ERROR: Can't disable 3.3v regulator.\n");
		goto err_regu_3v3;
	}

	/* Save state */
	extra->power_enabled = false;

	/* We can't disable the pin cfg here as we are still using the reset */

err_regu_3v3:
/* err_regu_1v8: */
out:
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static void fit_ts_himax_exit(struct device *dev,
	struct himax_i2c_platform_data *pdata)
{
	struct fit_ts_extra *extra = pdata->extra;
	dev_dbg(dev, "%s() Enter\n", __func__);

	if (extra->power_enabled) {
		(void) regulator_disable(extra->regulator_1v8);
		(void) regulator_disable(extra->regulator_3v3);
	}
	regulator_put(extra->regulator_3v3);
	regulator_put(extra->regulator_1v8);

	gpio_free(FIT_TS_GPIO_RESET);
	gpio_free(FIT_TS_GPIO_IRQ);

	(void) ux500_pins_disable(extra->pins);
	ux500_pins_put(extra->pins);

	kfree(extra);
	pdata->extra = NULL;
	dev_dbg(dev, "%s() Leave\n", __func__);
}

/*static int evm_ts_himax_power(int on)
{
	int err = 0;
	printk(KERN_INFO "%s():\n", __func__);
	if (on) {
		err = gpio_request(FIT_TS_GPIO_IRQ, HIMAX8526A_NAME " irq");
		err = gpio_request(FIT_TS_GPIO_RESET, HIMAX8526A_NAME " reset");
		//err = gpio_request(EVM_TP_LDO1_EN1, HIMAX8526A_NAME " ldo_en1");
		//err = gpio_request(EVM_TP_LDO1_EN2, HIMAX8526A_NAME " ldo_en2");
		if (err)
			goto gpio_pins_acquired_failed;

		//gpio_set_value(EVM_TP_LDO1_EN1, 1);
		//gpio_set_value(EVM_TP_LDO1_EN2, 1);
	}

	return 0;

gpio_pins_acquired_failed:
	return -1;
}*/

static void evm_ts_himax_reset(void)
{
	printk(KERN_INFO "%s():\n", __func__);
	gpio_direction_output(FIT_TS_GPIO_RESET, 0);
	mdelay(20);
	gpio_direction_output(FIT_TS_GPIO_RESET, 1);
}

struct himax_i2c_platform_data_config_type_3 config_type3[] = {
	{
		.version = 0x0D,
		.tw_id = 0,/* YFO */

		.c1 = { 0x62, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x34, 0x00 },
		.c2 = { 0x63, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0x00 },
		.c3 = { 0x64, 0x31, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x31, 0x00 },
		.c4 = { 0x65, 0x10, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00 },
		.c5 = { 0x66, 0x10, 0x43, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00 },
		.c6 = { 0x67, 0x30, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x00 },
		.c7 = { 0x68, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0x00 },
		.c8 = { 0x69, 0x43, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x43, 0x00 },
		.c9 = { 0x6A, 0x43, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x43, 0x00 },
		.c10 = { 0x6B, 0x04, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00 },
		.c11 = { 0x6C, 0x01, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00 },
		.c12 = { 0x6D, 0x21, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00 },
		.c13 = { 0xC9, 0x00, 0x00, 0x00, 0x00, 0x2E, 0x2E, 0x2C, 0x2C, 0x26, 0x26, 0x25, 0x25, 0x06, 0x06, 0x1C, 0x1C, 0x2D, 0x2D, 0x2B, 0x2B, 0x22, 0x22, 0x23, 0x23, 0x1D, 0x1D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
		.c14 = { 0x8A, 0x06, 0x04, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x38, 0xE4, 0x00, 0x00, 0x00, 0x00, 0x00, 0x66, 0x66, 0x00, 0x00, 0xFF, 0xFF, 0x08, 0x0E, 0xFF, 0x07, 0xFF, 0x0F, 0x0C, 0xFF, 0x03, 0x13, 0x01, 0xFF, 0x18, 0x19, 0x05, 0xFF, 0x1D, 0x14, 0x17, 0xFF, 0x0A, 0x1A, 0x02, 0xFF, 0xFF, 0x10, 0xFF, 0xFF, 0x09, 0x11, 0xFF, 0xFF, 0x04, 0x12, 0xFF, 0xFF, 0x1B, 0x0D, 0x0B, 0xFF, 0x1C, 0x15, 0x00, 0x06, 0xFF, 0x16 },
		.c15 = { 0xC5, 0x0A, 0x1C, 0x00, 0x10, 0x1C, 0x1F, 0x0B },
		.c16 = { 0xC6, 0x12, 0x10, 0x18 },
		.c17 = { 0x7D, 0x00, 0x04, 0x0A, 0x0A, 0x04 },
		.c18 = { 0x7F, 0x05, 0x01, 0x01, 0x01, 0x01, 0x07, 0x0D, 0x0B, 0x0D, 0x0B, 0x0D, 0x02, 0x0B, 0x00 },
		.c19 = { 0xD5, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
		.c20 = { 0xE9, 0x00, 0x00 },
		.c21 = { 0xEA, 0x13, 0x0B, 0x00, 0x24 },
		.c22 = { 0xEB, 0x28, 0x32, 0x8A, 0x83 },
		.c23 = { 0xEC, 0x01, 0x0F, 0x0A, 0x2D, 0x2D, 0x00, 0x00, 0x00, 0x00 },
		.c24 = { 0xED, 0x03, 0x06 },
		.c25 = { 0xEE, 0x00 },
		.c26 = { 0xEF, 0x11, 0x00 },
		.c27 = { 0xF0, 0x40 },
		.c28 = { 0xF1, 0x06, 0x04, 0x06, 0x03 },
		.c29 = { 0xF2, 0x0A, 0x06, 0x14, 0x3C },
		.c30 = { 0xF3, 0x1F },
		.c31 = { 0xF4, 0x7D, 0x96, 0x3E, 0x2C },
		.c32 = { 0xF6, 0x00, 0x0F, 0x14, 0x2A, 0x05 },
		.c33 = { 0xF7, 0x50, 0x6D, 0x4E, 0x0D },
		.c34 = { 0x35, 0x02, 0x01 },
		.c35 = { 0x36, 0x0F, 0x53 },
		.c36 = { 0x37, 0xFF, 0x08, 0xFF, 0x08 },
		.c37 = { 0x39, 0x03 },
		.c38 = { 0x3A, 0x00 },
		.c39 = { 0x50, 0xAB },
		.c40 = { 0x6E, 0x04 },
		.c41 = { 0x76, 0x01, 0x36 },
		.c42 = { 0x78, 0x03 },
		.c43 = { 0x7A, 0x00, 0xD8, 0x0C },
		.c44 = { 0x8B, 0x01, 0x00 },
		.c45 = { 0x8C, 0x30, 0x0C, 0x08, 0x0C, 0x08, 0x08, 0x08, 0x32, 0x24, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
		.c46 = { 0x8D, 0xA0, 0x5A, 0x14, 0x0A, 0x32, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
		.c47 = { 0xC2, 0x11, 0x00, 0x00, 0x00 },
		.c48 = { 0xCB, 0x01, 0xF5, 0xFF, 0xFF, 0x01, 0x00, 0x05, 0x00, 0x05, 0x00 },
		.c49 = { 0xD4, 0x01, 0x04, 0x07 },
		.c50 = { 0xDD, 0x04, 0x02 },
		.checksum = { 0xAC, 0x39, 0x4E },

	},
};

struct himax_i2c_platform_data evm_ts_himax_data = {
	.slave_addr = 0x90,
	.abs_x_min = 0,
	.abs_x_max = 1024,
	.abs_y_min = 0,
	.abs_y_max = 980,
	.abs_pressure_min = 0,
	.abs_pressure_max = 200,
	.abs_width_min = 0,
	.abs_width_max = 200,
	.gpio_irq = FIT_TS_GPIO_IRQ,
	.version = 0x00,
	.tw_id = 0,
	.event_htc_enable = 0,
	.cable_config = { 0x90, 0x00},
	.powerOff3V3 = 0,
	.support_htc_event = 0,
	.screenWidth = 480,
	.screenHeight = 800,
	.ID0 = "YFO",
	.ID1 = "N/A",
	.ID2 = "N/A",
	.ID3 = "N/A",
	.reset = evm_ts_himax_reset,
	/*.power = evm_ts_himax_power,*/
	.type1 = 0,
	.type1_size = 0,
	.type2 = 0,
	.type2_size = 0,
	.type3 = config_type3,
	.type3_size = sizeof(config_type3),
	.init = fit_ts_himax_init,
	.enable = fit_ts_himax_enable,
	.disable = fit_ts_himax_disable,
	.exit = __devexit_p(fit_ts_himax_exit),

	/* Setting (changeable by driver) to never disable the regulators for
	 * the touch panel. In order to have the fastest recovery from
	 * suspend state we can't wait for power to be reenabled.
	 */
	.power_keep_on = 1,
};

static ssize_t evm_virtual_keys_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	return sprintf(buf,
		__stringify(EV_KEY) ":" __stringify(KEY_BACK)	    ":32:1015:110:100"
		":" __stringify(EV_KEY) ":" __stringify(KEY_HOME)   ":256:1015:110:100"
		":" __stringify(EV_KEY) ":" __stringify(KEY_APP_SWITCH) ":482:1015:110:100"
		"\n");	/* HTC_KER_MOD afeng comment. */
}

static struct kobj_attribute evm_himax_virtual_keys_attr = {
	.attr = {
		.name = "virtualkeys.himax-touchscreen",
		.mode = S_IRUGO,
	},
	.show = &evm_virtual_keys_show,
};

static struct attribute *evm_properties_attrs[] = {
	&evm_himax_virtual_keys_attr.attr,
	NULL
};

static struct attribute_group evm_properties_attr_group = {
	.attrs = evm_properties_attrs,
};

static __init void init_virtual_keys(void)
{
	int rc = 0;
	struct kobject *properties_kobj;

	properties_kobj = kobject_create_and_add("board_properties", NULL);
		if (properties_kobj)
			rc = sysfs_create_group(properties_kobj,
			&evm_properties_attr_group);
		if (!properties_kobj || rc)
			pr_err("failed to create board_properties\n");
}

#endif


/* Sensor platform data */
static struct bma250_platform_data gsensor_platform_data =
{
	.intr = FIT_GPIO_GSENSOR_INT,
	.chip_layout = 0,
	.layouts = FIT_LAYOUTS,
};

#ifdef CONFIG_INPUT_CAPELLA_CM3628
static struct cm3628_platform_data cm3628_pdata = {
	.intr = FIT_PS_VOUT,
	.levels = {1, 3, 25, 50, 101, 1189,
			2037, 2165, 2292, 0xFFFF},
	.golden_adc = 0x5C6,
	.power = NULL,
	.ALS_slave_address = 0xC0>>1,
	.PS_slave_address = 0xC2>>1,
	.check_interrupt_add = 0x2C>>1	,
	.is_cmd = CM3628_ALS_IT_400ms | CM3628_ALS_PERS_2,
	.ps_thd_set = 0x3,
	.ps_conf2_val = 0,
	.ps_calibration_rule = 1,
	.ps_conf1_val = CM3628_PS_DR_1_320 | CM3628_PS_IT_1T,
	.ps_thd_no_cal = 0xF1,
	.ps_thd_with_cal = 0x3,
	.ps_adc_offset = 0x3,
};
#endif
#ifdef CONFIG_INPUT_CAPELLA_CM36282
static struct cm3629_platform_data cm36282_pdata = {
	.model = CAPELLA_CM36282,
	.ps_select = CM3629_PS1_ONLY,
	.intr = FIT_PS_VOUT,
	.levels = { 0x1, 0x3, 0x5, 0x4f, 0x9d, 0x8B6,
			0xEF7, 0x115D, 0x13C4, 0xFFFF},
	.golden_adc = 0xA9C,
	.power = NULL,
	.cm3629_slave_address = 0xC0>>1,
	.ps1_thd_set = 0x07,
	.ps1_thd_no_cal = 0xF1,
	.ps1_thd_with_cal = 0x07,
	.ps_calibration_rule = 1,
	.ps_conf1_val = CM3629_PS_DR_1_80 | CM3629_PS_IT_1_6T |
			CM3629_PS1_PERS_1,
	.ps_conf2_val = CM3629_PS_ITB_1 | CM3629_PS_ITR_1 |
			CM3629_PS2_INT_DIS | CM3629_PS1_INT_DIS,
	.ps_conf3_val = CM3629_PS2_PROL_32,
};
#endif

static struct i2c_board_info __initdata fit_i2c0_devices[] = {
	{
		I2C_BOARD_INFO(BMA250_I2C_NAME_REMOVE_ECOMPASS, \
				0x30 >> 1),
		.platform_data = &gsensor_platform_data,
		.irq = GPIO_TO_IRQ(FIT_GPIO_GSENSOR_INT),
	},
	#ifdef CONFIG_INPUT_CAPELLA_CM3628
	{
		I2C_BOARD_INFO(CM3628_I2C_NAME, 0xC0 >> 1),
		.platform_data = &cm3628_pdata,
		.irq = GPIO_TO_IRQ(FIT_PS_VOUT),
	},
	#endif
	#ifdef CONFIG_INPUT_CAPELLA_CM36282
	{
		I2C_BOARD_INFO(CM3629_I2C_NAME, 0xC0 >> 1),
		.platform_data = &cm36282_pdata,
		.irq = GPIO_TO_IRQ(FIT_PS_VOUT),
	},
	#endif
};

#define NUM_PRE_V60_I2C0_DEVICES 1

static struct i2c_board_info __initdata	fit_i2c1_devices[]= {
#ifdef	CONFIG_TOUCHSCREEN_ATMEL
	{
		I2C_BOARD_INFO(ATMEL_QT602240_NAME, 0x94>>1), 
		.platform_data	=	&atmel_qt6x_data, 
		.irq			=	NOMADIK_GPIO_TO_IRQ(FIT_TS_GPIO_IRQ), 
	}, 
#endif
#ifdef CONFIG_TOUCHSCREEN_HIMAX
	{
		I2C_BOARD_INFO(HIMAX8526A_NAME, 0x90 >> 1),
		.platform_data 	= &evm_ts_himax_data,
		.irq 			= GPIO_TO_IRQ(FIT_TS_GPIO_IRQ)
	}
#endif

};

static struct i2c_board_info __initdata fit_i2c2_devices[] = {
};

#define NUM_SSP_CLIENTS 10

#ifdef CONFIG_SPI_AIC3254
static struct pl022_ssp_controller fit_ssp1_data = { /* TODO: name change */
	.bus_id		= SSP_1_CONTROLLER,
	.num_chipselect	= NUM_SSP_CLIENTS,
	.enable_dma	= 0
};
#endif

#define U8500_I2C_CONTROLLER(id, _slsu, _tft, _rft, clk, t_out, _sm)	\
static struct nmk_i2c_controller u8500_i2c##id##_data = { \
	/*				\
	 * slave data setup time, which is	\
	 * 250 ns,100ns,10ns which is 14,6,2	\
	 * respectively for a 48 Mhz	\
	 * i2c clock			\
	 */				\
	.slsu		= _slsu,	\
	/* Tx FIFO threshold */		\
	.tft		= _tft,		\
	/* Rx FIFO threshold */		\
	.rft		= _rft,		\
	/* std. mode operation */	\
	.clk_freq	= clk,		\
	/* Slave response timeout(ms) */\
	.timeout	= t_out,	\
	.sm		= _sm,		\
}

/*
 * The board uses 4 i2c controllers, initialize all of
 * them with slave data setup time of 250 ns,
 * Tx & Rx FIFO threshold values as 1 and standard
 * mode of operation
 */
U8500_I2C_CONTROLLER(0, 0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);
U8500_I2C_CONTROLLER(1, 0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);
U8500_I2C_CONTROLLER(2,	0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);
U8500_I2C_CONTROLLER(3,	0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);

#ifdef CONFIG_SPI_AIC3254
static void aic3254_spi_cs_control(u32 command)
{
	/* set the FRM signal, which is CS  - TODO */
}

struct pl022_config_chip aic3254_chip_info = {
	.com_mode = INTERRUPT_TRANSFER,
	.iface = SSP_INTERFACE_MOTOROLA_SPI,
	/* We can only act as master but SSP_SLAVE is possible in theory */
	.hierarchy = SSP_MASTER,
	/* 0 = drive TX even as slave, 1 = do not drive TX as slave */
	.slave_tx_disable = 0,
	.rx_lev_trig = SSP_RX_1_OR_MORE_ELEM,
	.tx_lev_trig = SSP_TX_1_OR_MORE_EMPTY_LOC,
	.ctrl_len = SSP_BITS_8,
	.clk_freq = {
		/* 3 MHz prescale */
		.cpsdvsr = 4,
		.scr = 1,
	},
	.wait_state = SSP_MWIRE_WAIT_ZERO,
	.duplex = SSP_MICROWIRE_CHANNEL_FULL_DUPLEX,
	.cs_control = aic3254_spi_cs_control,
};
#endif

static void __init fit_i2c_init(void)
{
	db8500_add_i2c0(&u8500_i2c0_data);
	db8500_add_i2c1(&u8500_i2c1_data);
	db8500_add_i2c2(&u8500_i2c2_data);
	db8500_add_i2c3(&u8500_i2c3_data);

	i2c_register_board_info(0, fit_i2c0_devices, ARRAY_SIZE(fit_i2c0_devices));
	i2c_register_board_info(1, fit_i2c1_devices, ARRAY_SIZE(fit_i2c1_devices));
	//i2c_register_board_info(2, fit_i2c2_devices, ARRAY_SIZE(fit_i2c2_devices));
}

#ifdef CONFIG_USB_G_ANDROID
static struct android_usb_platform_data android_usb_data = {
	.vendor_id	= 0xbb4,
	.product_id	= 0xcd3,
	.usb_id_pin_gpio	= 221,

	.product_name   = "Android Phone",
	.manufacturer_name = "HTC",
	.serial_number  = "0123456789ABCDEF0123456789ABCDE",

	.rndisVendorDescr = "HTC",
	.rndisVendorID = 0xbb4,
	.rndisEthaddr = {0x01, 0x11, 0x22, 0x33, 0x44, 0x55},

	.ecmVendorDescr = "HTC",
	.ecmVendorID = 0xbb4,
	.ecmEthaddr = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55},
};

static struct platform_device android_usb_device = {
	.name	= "android_usb",
	.id	= -1,
	.dev	= {
		.platform_data	= &android_usb_data,
	},
};
#endif
static struct spi_board_info fit_spi_devices[] = {
#ifdef CONFIG_SPI_AIC3254
	{
		.modalias		= "spi_aic3254",
		.controller_data	= &aic3254_chip_info,
		.max_speed_hz		= 10000000,
		.bus_num		= SSP_1_CONTROLLER,
		.chip_select		= 0,
		.mode			= SPI_MODE_1,
		.irq			= IRQ_DB8500_SSP1,
	},
#endif
};

#ifdef CONFIG_LEDS_PWM
static struct led_pwm pwm_leds_data[] = {
	[0] = {
		.name = "lcd-backlight",
		.pwm_id = 1,
		.max_brightness = 255,
		.lth_brightness = 90,
		.pwm_period_ns = 1023,
		.dutycycle_steps = 16,
		.period_steps = 4,
	},
	[1] = {
		.name = "sec-lcd-backlight",
		.pwm_id = 2,
		.max_brightness = 255,
		.lth_brightness = 90,
		.pwm_period_ns = 1023,
	},
};

static struct led_pwm_platform_data u8500_leds_data = {
	.num_leds = 1,
	.leds = pwm_leds_data,
};

static struct platform_device ux500_leds_device = {
	.name = "leds_pwm",
	.dev = {
		.platform_data = &u8500_leds_data,
	},
};
#endif

#ifdef CONFIG_BACKLIGHT_PWM
static struct platform_pwm_backlight_data u8500_backlight_data[] = {
	[0] = {
	.pwm_id = 1,
	.max_brightness = 255,
	.dft_brightness = 200,
	.lth_brightness = 90,
	.pwm_period_ns = 1023,
	},
	[1] = {
	.pwm_id = 2,
	.max_brightness = 255,
	.dft_brightness = 200,
	.lth_brightness = 90,
	.pwm_period_ns = 1023,
	},
};

static struct platform_device ux500_backlight_device[] = {
	[0] = {
		.name = "pwm-backlight",
		.id = 0,
		.dev = {
			.platform_data = &u8500_backlight_data[0],
		},
	},
	[1] = {
		.name = "pwm-backlight",
		.id = 1,
		.dev = {
			.platform_data = &u8500_backlight_data[1],
		},
	},
};
#endif

#ifdef CONFIG_HSI
static struct hsi_board_info __initdata u8500_hsi_devices[] = {
	{
		.name = "hsi_char",
		.hsi_id = 0,
		.port = 0,
		.tx_cfg = {
			.mode = HSI_MODE_FRAME,
			.channels = 1,
			.speed = 200000,
			.ch_prio = {},
			{.arb_mode = HSI_ARB_RR},
		},
		.rx_cfg = {
			.mode = HSI_MODE_FRAME,
			.channels = 1,
			.speed = 200000,
			.ch_prio = {},
			{.flow = HSI_FLOW_SYNC},
		},
	},
	{
		.name = "hsi_test",
		.hsi_id = 0,
		.port = 0,
		.tx_cfg = {
			.mode = HSI_MODE_FRAME,
			.channels = 2,
			.speed = 100000,
			.ch_prio = {},
			{.arb_mode = HSI_ARB_RR},
		},
		.rx_cfg = {
			.mode = HSI_MODE_FRAME,
			.channels = 2,
			.speed = 200000,
			.ch_prio = {},
			{.flow = HSI_FLOW_SYNC},
		},
	},
	{
		.name = "cfhsi_v3_driver",
		.hsi_id = 0,
		.port = 0,
		.tx_cfg = {
			.mode = HSI_MODE_STREAM,
			.channels = 2,
			.speed = 20000,
			.ch_prio = {},
			{.arb_mode = HSI_ARB_RR},
		},
		.rx_cfg = {
			.mode = HSI_MODE_STREAM,
			.channels = 2,
			.speed = 200000,
			.ch_prio = {},
			{.flow = HSI_FLOW_SYNC},
		},
	},
};
#endif

#ifdef CONFIG_U8500_SIM_DETECT
static struct sim_detect_platform_data sim_detect_pdata = {
	.irq_num		= MOP500_AB8500_VIR_GPIO_IRQ(6),
};
struct platform_device u8500_sim_detect_device = {
	.name	= "sim-detect",
	.id	= 0,
	.dev	= {
			.platform_data          = &sim_detect_pdata,
	},
};
#endif

static struct cryp_platform_data u8500_cryp1_platform_data = {
	.mem_to_engine = {
		.dir = STEDMA40_MEM_TO_PERIPH,
		.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
		.dst_dev_type = DB8500_DMA_DEV48_CAC1_TX,
		.src_info.data_width = STEDMA40_WORD_WIDTH,
		.dst_info.data_width = STEDMA40_WORD_WIDTH,
		.mode = STEDMA40_MODE_LOGICAL,
		.src_info.psize = STEDMA40_PSIZE_LOG_4,
		.dst_info.psize = STEDMA40_PSIZE_LOG_4,
	},
	.engine_to_mem = {
		.dir = STEDMA40_PERIPH_TO_MEM,
		.src_dev_type = DB8500_DMA_DEV48_CAC1_RX,
		.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
		.src_info.data_width = STEDMA40_WORD_WIDTH,
		.dst_info.data_width = STEDMA40_WORD_WIDTH,
		.mode = STEDMA40_MODE_LOGICAL,
		.src_info.psize = STEDMA40_PSIZE_LOG_4,
		.dst_info.psize = STEDMA40_PSIZE_LOG_4,
	}
};

static struct stedma40_chan_cfg u8500_hash_dma_cfg_tx = {
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV50_HAC1_TX,
	.src_info.data_width = STEDMA40_WORD_WIDTH,
	.dst_info.data_width = STEDMA40_WORD_WIDTH,
	.mode = STEDMA40_MODE_LOGICAL,
	.src_info.psize = STEDMA40_PSIZE_LOG_16,
	.dst_info.psize = STEDMA40_PSIZE_LOG_16,
};

static struct hash_platform_data u8500_hash1_platform_data = {
	.mem_to_engine = &u8500_hash_dma_cfg_tx,
	.dma_filter = stedma40_filter,
};

#ifdef CONFIG_CABLE_DETECT_ACCESSORY
#define FIT_GPIO_USB_ID_PIN	221
#define GPIO_221		PIN_CFG(FIT_GPIO_USB_ID_PIN, GPIO)

void config_fit_usb_id_gpios(bool output)
{
	if (output) {
		nmk_config_pin(GPIO_221 | PIN_DIR_OUTPUT, false);
		gpio_set_value(FIT_GPIO_USB_ID_PIN, 1);
		pr_info("[CABLE] %s %d output high\n",
			__func__, FIT_GPIO_USB_ID_PIN);
	} else {
		nmk_config_pin(GPIO_221 | PIN_INPUT_NOPULL, false);
		pr_info("[CABLE] %s %d input none pull\n",
			__func__, FIT_GPIO_USB_ID_PIN);
	}
}

static struct cable_detect_platform_data cable_detect_pdata = {
	.detect_type            = CABLE_TYPE_AB8500,
	.usb_id_pin_gpio        = FIT_GPIO_USB_ID_PIN,
	.config_usb_id_gpios    = config_fit_usb_id_gpios,
};

static struct platform_device cable_detect_device = {
	.name   = "cable_detect",
	.id     = -1,
	.dev    = {
		.platform_data = &cable_detect_pdata,
	},
};
#endif
/* add any platform devices here - TODO */
static struct platform_device *fit_platform_devs[] __initdata = {
	&timed_gpios,
	&htc_headset_mgr,
#ifdef CONFIG_HTC_FLASHLIGHT
	&flashlight_device,
#endif
#ifdef CONFIG_U8500_SIM_DETECT
	&u8500_sim_detect_device,
#endif
	&u8500_shrm_device,
#ifdef CONFIG_U8500_MMIO
	&ux500_mmio_device,
#endif
	&ux500_hwmem_device,
	&ux500_mcde_device,
#ifdef CONFIG_MCDE_DISPLAY_DSI
	&u8500_dsilink_device[0],
	&u8500_dsilink_device[1],
	&u8500_dsilink_device[2],
#endif
	&ux500_b2r2_device,
	&ux500_b2r2_blt_device,
#ifdef CONFIG_STE_TRACE_MODEM
	&u8500_trace_modem,
#endif
#ifdef CONFIG_LEDS_PWM
	&ux500_leds_device,
#endif
#ifdef CONFIG_BACKLIGHT_PWM
	&ux500_backlight_device[0],
	&ux500_backlight_device[1],
#endif
#ifdef CONFIG_DB8500_MLOADER
	&mloader_fw_device,
#endif
#ifdef CONFIG_HSI
	&u8500_hsi_device,
#endif
#ifdef CONFIG_MODEM_U8500
	&u8500_modem_dev,
#endif
#ifdef CONFIG_USB_G_ANDROID
	&android_usb_device,
#endif
};

/*
 * MSP-SPI
 */

#define NUM_MSP_CLIENTS 10

static struct stm_msp_controller fit_msp2_spi_data = {
	.id		= 2,
	.num_chipselect	= NUM_MSP_CLIENTS,
	.base_addr	= U8500_MSP2_BASE,
	.device_name	= "msp2",
};

/*
 * SSP
 */

#define NUM_SSP_CLIENTS 10

#ifdef CONFIG_STE_DMA40
static struct stedma40_chan_cfg ssp0_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV8_SSP0_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};

static struct stedma40_chan_cfg ssp0_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV8_SSP0_TX,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};
#endif

static struct pl022_ssp_controller ssp0_platform_data = {
	.bus_id = 4,
#ifdef CONFIG_STE_DMA40
	.enable_dma = 1,
	.dma_filter = stedma40_filter,
	.dma_rx_param = &ssp0_dma_cfg_rx,
	.dma_tx_param = &ssp0_dma_cfg_tx,
#endif
	/* on this platform, gpio 31,142,144,214 &
	 * 224 are connected as chip selects
	 */
	.num_chipselect = NUM_SSP_CLIENTS,
};

static void __init fit_spi_init(void)
{
	db8500_add_ssp0(&ssp0_platform_data);
#ifdef CONFIG_SPI_AIC3254
	printk(KERN_INFO "AIC3254 spi init");
	db8500_add_ssp1(&fit_ssp1_data);
#endif
	//if (!machine_is_snowball())
	//	db8500_add_msp2_spi(&fit_msp2_spi_data);
}

#ifdef CONFIG_STE_DMA40_REMOVE
static struct stedma40_chan_cfg uart0_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV13_UART0_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};

static struct stedma40_chan_cfg uart0_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV13_UART0_TX,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};

static struct stedma40_chan_cfg uart1_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV12_UART1_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};

static struct stedma40_chan_cfg uart1_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV12_UART1_TX,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};

static struct stedma40_chan_cfg uart2_dma_cfg_rx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_PERIPH_TO_MEM,
	.src_dev_type =  DB8500_DMA_DEV11_UART2_RX,
	.dst_dev_type = STEDMA40_DEV_DST_MEMORY,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};

static struct stedma40_chan_cfg uart2_dma_cfg_tx = {
	.mode = STEDMA40_MODE_LOGICAL,
	.dir = STEDMA40_MEM_TO_PERIPH,
	.src_dev_type = STEDMA40_DEV_SRC_MEMORY,
	.dst_dev_type = DB8500_DMA_DEV11_UART2_TX,
	.src_info.data_width = STEDMA40_BYTE_WIDTH,
	.dst_info.data_width = STEDMA40_BYTE_WIDTH,
};
#endif


static pin_cfg_t fit_pins_uart0[] = {
	GPIO0_U0_CTSn   | PIN_INPUT_PULLUP,
	GPIO1_U0_RTSn   | PIN_OUTPUT_HIGH,
	GPIO2_U0_RXD    | PIN_INPUT_PULLUP,
	GPIO3_U0_TXD    | PIN_OUTPUT_HIGH,
};

#define PRCC_K_SOFTRST_SET      0x18
#define PRCC_K_SOFTRST_CLEAR    0x1C
/* pl011 reset */
static void ux500_uart0_reset(void)
{
	void __iomem *prcc_rst_set, *prcc_rst_clr;

	prcc_rst_set = (void __iomem *)IO_ADDRESS(U8500_CLKRST1_BASE +
			PRCC_K_SOFTRST_SET);
	prcc_rst_clr = (void __iomem *)IO_ADDRESS(U8500_CLKRST1_BASE +
			PRCC_K_SOFTRST_CLEAR);

	/* Activate soft reset PRCC_K_SOFTRST_CLEAR */
	writel((readl(prcc_rst_clr) | 0x1), prcc_rst_clr);
	udelay(1);

	/* Release soft reset PRCC_K_SOFTRST_SET */
	writel((readl(prcc_rst_set) | 0x1), prcc_rst_set);
	udelay(1);
}

static void ux500_uart0_init(void)
{
	int ret;

	ret = nmk_config_pins(fit_pins_uart0,
			ARRAY_SIZE(fit_pins_uart0));
	if (ret < 0)
		pr_err("pl011: uart pins_enable failed\n");
}

static void ux500_uart0_exit(void)
{
	int ret;

	ret = nmk_config_pins_sleep(fit_pins_uart0,
			ARRAY_SIZE(fit_pins_uart0));
	if (ret < 0)
		pr_err("pl011: uart pins_disable failed\n");
}



static struct amba_pl011_data uart0_plat = {
#ifdef CONFIG_STE_DMA40_REMOVE
	.dma_filter = stedma40_filter,
	.dma_rx_param = &uart0_dma_cfg_rx,
	.dma_tx_param = &uart0_dma_cfg_tx,
#endif
	.init = ux500_uart0_init,
	.exit = ux500_uart0_exit,
	.reset = ux500_uart0_reset,
};

static struct amba_pl011_data uart1_plat = {
#ifdef CONFIG_STE_DMA40_REMOVE
	.dma_filter = stedma40_filter,
	.dma_rx_param = &uart1_dma_cfg_rx,
	.dma_tx_param = &uart1_dma_cfg_tx,
#endif
};

static struct amba_pl011_data uart2_plat = {
#ifdef CONFIG_STE_DMA40_REMOVE
	.dma_filter = stedma40_filter,
	.dma_rx_param = &uart2_dma_cfg_rx,
	.dma_tx_param = &uart2_dma_cfg_tx,
#endif
};

static void __init fit_uart_init(void)
{
	db8500_add_uart0(&uart0_plat);
	db8500_add_uart1(&uart1_plat);
	db8500_add_uart2(&uart2_plat);
}

#ifdef CONFIG_SPI_AIC3254
static __init void fit_reset_3254(void)
{
	gpio_set_value(AUD_A3254_RST, 0);
	msleep(1);
	gpio_set_value(AUD_A3254_RST, 1);
}
#endif

static __init void fit_audio_init(void)
{
#ifdef CONFIG_SPI_AIC3254
	fit_reset_3254();
#endif
}

static void __init u8500_cryp1_hash1_init(void)
{
	db8500_add_cryp1(&u8500_cryp1_platform_data);
	db8500_add_hash1(&u8500_hash1_platform_data);
}

/*
 *  On boards hrefpv60 and later, the accessory insertion/removal,
 *  button press/release are inverted.
*/
static void accessory_detect_config(void)
{
#ifdef CONFIG_INPUT_AB8500_ACCDET
	if (machine_is_hrefv60() || machine_is_u9540())
		ab8500_accdet_pdata.is_detection_inverted = true;
	else
		ab8500_accdet_pdata.is_detection_inverted = false;
#endif
}

#ifdef CONFIG_USB_G_ANDROID
static void fetch_usb_serial_no()
{
	android_usb_data.serial_number = board_serialno();
}
#endif

static void __init fit_init_machine(void)
{
	struct proc_dir_entry *entry = NULL; /* HTC_KER_ADD robin_peng Sync from QCT- Create /proc/dying_processes to get latest 10 records of killed processes. */

	accessory_detect_config();

#ifdef CONFIG_USB_G_ANDROID
	fetch_usb_serial_no();
#endif
	u8500_init_devices();
	platform_device_register(&db8500_prcmu_device);
	platform_device_register(&u8500_usecase_gov_device);

	fit_pins_init();

	fit_regulator_init();

	u8500_cryp1_hash1_init();

#ifdef CONFIG_HSI
	hsi_register_board_info(u8500_hsi_devices,
				ARRAY_SIZE(u8500_hsi_devices));
#endif

	//if (machine_is_snowball()) {
	//	platform_add_devices(snowball_platform_devs,
	//				ARRAY_SIZE(snowball_platform_devs));
	//} else {
		platform_add_devices(fit_platform_devs,
					ARRAY_SIZE(fit_platform_devs));
	//}

	platform_device_register(&db8500_cpuidle_device);

	platform_device_register(&ram_console_device);

	/* register spi devices */
	spi_register_board_info(fit_spi_devices,
	ARRAY_SIZE(fit_spi_devices));

	fit_i2c_init();
	fit_sdi_init();
	fit_msp_init();
	fit_spi_init();
	fit_uart_init();
//HTC_KER_MARK 	fit_wlan_init();
	add_gpio_keys();
	fit_audio_init();

	/* HTC_PROC_EMMC_START */
	if (board_emmc_boot()) {
		/* rmt_storage_add_ramfs(); */
		create_proc_read_entry("emmc", 0, NULL, emmc_partition_read_proc, NULL);
	} else {
		printk(KERN_INFO "!board_emmc_boot(), do not read proc/emmc\n");
	}
	/* HTC_PROC_EMMC_END */

	/* HTC_KER_START robin_peng Sync from QCT- Create /proc/dying_processes to get latest 10 records of killed processes. */
	entry = create_proc_read_entry("dying_processes", 0, NULL, dying_processors_read_proc, NULL);
	if (!entry)
		printk(KERN_ERR"Create /proc/dying_processes FAILED!\n");
	/* HTC_KER_END robin_peng Sync from QCT- Create /proc/dying_processes to get latest 10 records of killed processes. */

//HTC_KER_MARK #ifdef CONFIG_ANDROID_STE_TIMED_VIBRA
//HTC_KER_MARK 	fit_vibra_init();
//HTC_KER_MARK #endif

	platform_device_register(&ab8500_device);

	init_virtual_keys();

	/* This board has full regulator constraints */
	regulator_has_full_constraints();
}

MACHINE_START(FIT, "fit")
	/* Maintainer: Srinidhi Kasagar <srinidhi.kasagar@stericsson.com> */
	.boot_params	= 0x100,
	.map_io		= u8500_map_io,
	.init_irq	= ux500_init_irq,
	/* we re-use nomadik timer here */
	.timer		= &ux500_timer,
	.init_machine	= fit_init_machine,
MACHINE_END
