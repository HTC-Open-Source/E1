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
#ifdef CONFIG_LEDS_LP5521
#include <linux/leds-lp5521.h>
#endif
#ifdef CONFIG_LEDS_LP5521_HTC
#include <linux/leds-lp5521_htc.h>
#endif

#ifdef CONFIG_AMP_RT5501
#include <mach/rt5501.h>
#endif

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
#include <linux/mfd/abx500/ab8500-gpadc.h>
#ifdef CONFIG_CABLE_DETECT_ACCESSORY
#include <mach/cable_detect.h>
#endif
#include <linux/input/abx500-accdet.h>
#include <linux/cpuidle-dbx500.h>
#include <linux/usb/android_board.h>
#include <linux/akm8963.h>
#include <linux/bma250.h>
#include <mach/perflock.h>	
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
#include <linux/pn544.h>
#include <video/av8100.h>


#include "pins.h"
#include "pins-db8500.h"
#include "devices-db8500.h"
#include "board-csndug.h"
#include "board-csndug-regulators.h"
#include "board-csndug-bm.h"
#include "board-ux500-usb.h"

#ifdef CONFIG_INPUT_CAPELLA_CM3628
#include <linux/cm3628.h>
#endif
#ifdef CONFIG_INPUT_CAPELLA_CM36282
#include <linux/cm36282.h>
#endif

#define PRCM_DEBUG_NOPWRDOWN_VAL	0x194
#define ARM_DEBUG_NOPOWER_DOWN_REQ	1

#define CONFIG_RAWCHIP_USE_SPI 1
#if CONFIG_RAWCHIP_USE_SPI
#define RAWCHIP_SPI_NAME "rawchip_spi"
#define RAWCHIP_SPI_BUS_ID SPI023_2_CONTROLLER
#include <linux/Yushan_API.h>
#endif

#include <mach/board.h>
#include <mach/board_htc.h>
#include <linux/proc_fs.h>

#ifdef CONFIG_SPI_AIC3254
#define AUD_A3254_RST 219
#endif

#include <mach/htc_headset_mgr.h>
#include <mach/htc_headset_gpio.h>
#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
#include <mach/htc_headset_one_wire.h>
#endif
#include <linux/leds.h>

#ifdef CONFIG_PERFLOCK_HTC
#include <mach/perflock.h>
#endif 

#ifdef CONFIG_BT
#include <mach/htc_bdaddress.h>
#define DUG_GPIO_BT_WAKE        151
#define DUG_GPIO_BT_HOST_WAKE   201
#define DUG_BT_UART_PORT        1
#endif

#ifdef CONFIG_FLASHLIGHT_TPS61310
#include <linux/htc_flashlight.h>
#ifdef CONFIG_MSM_CAMERA_FLASH
static int flashlight_control(int mode)
{
	return tps61310_flashlight_control(mode);
}
#endif
static void config_flashlight_gpios(void);
static struct TPS61310_flashlight_platform_data csndug_flashlight_data = {
	.gpio_init = config_flashlight_gpios,
	.tps61310_strb0 = 150,
	.tps61310_strb1 = 152,
	.flash_duration_ms = 600,
	.led_count = 1,
	.mode_pin_suspend_state_low = 1,
	
};

static void config_flashlight_gpios(void){
	static pin_cfg_t flashlight_gpio_table[] = {
		
		GPIO150_IP_GPIO1 | PIN_OUTPUT_LOW, 
		
		GPIO152_GPIO | PIN_OUTPUT_LOW, 
	};

	nmk_config_pins(flashlight_gpio_table, ARRAY_SIZE(flashlight_gpio_table));
}

#endif
#ifdef CONFIG_AMP_RT5501
struct rt5501_platform_data rt5501_data={
         .gpio_rt5501_spk_en = (145),
};
#endif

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

#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
static struct htc_headset_1wire_platform_data htc_headset_1wire_data = {
	.tx_level_shift_en	= CSNDUG_AUD_UART_OEz,
	.uart_sw			= CSNDUG_AUD_UART_SEL,
	.remote_press	    	= 0,
	.one_wire_remote    	={0x7E, 0x7F, 0x7D, 0x7F, 0x7B, 0x7F},
	.onewire_tty_dev	= "/dev/ttyAMA0",
};

static struct platform_device htc_headset_one_wire = {
	.name	= "HTC_HEADSET_1WIRE",
	.id	= -1,
	.dev	= {
		.platform_data	= &htc_headset_1wire_data,
	},
};
#endif
static struct htc_headset_gpio_platform_data htc_headset_gpio_data = {
	.hpin_gpio			= CSNDUG_AUD_HP_INz,
	.key_gpio			= CSNDUG_AUD_REMO_PRESz,
	.key_enable_gpio	= 0,
	.mic_select_gpio	= 0,
	.adc_remote			= {0, 34, 35, 115, 116, 282},
};
static struct headset_adc_config htc_headset_mgr_config[] = {
	{
		.type = HEADSET_MIC,
		.adc_max = 1112,
		.adc_min = 905,
	},
	{
		.type = HEADSET_BEATS,
		.adc_max = 904,
		.adc_min = 697,
	},
	{
		.type = HEADSET_BEATS_SOLO,
		.adc_max = 696,
		.adc_min = 412,
	},
	{
		.type = HEADSET_NO_MIC, 
		.adc_max = 2048,
		.adc_min = 2048,
	},
	{
		.type = HEADSET_NO_MIC,
		.adc_max = 411,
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

#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
static pin_cfg_t csndug_headset_tx_pins_gpo_h[] = {
	GPIO3_GPIO    | PIN_OUTPUT_HIGH,
};
static pin_cfg_t csndug_headset_tx_pins_gpo_l[] = {
	GPIO3_GPIO    | PIN_OUTPUT_LOW,
};
static pin_cfg_t csndug_headset_tx_pins_uart[] = {
	GPIO3_U0_TXD    | PIN_OUTPUT_HIGH,
};

static void uart_tx_gpo(int mode)
{
	int ret;

	switch (mode) {
		case 0:
			ret = nmk_config_pins(csndug_headset_tx_pins_gpo_l,ARRAY_SIZE(csndug_headset_tx_pins_gpo_l));
			if (ret < 0)
				pr_err("[HS_BOARD]UART TX GPO pins_enable failed\n");
			pr_info("[HS_BOARD]UART TX GPO 0\n");
			break;
		case 1:
			ret = nmk_config_pins(csndug_headset_tx_pins_gpo_h,ARRAY_SIZE(csndug_headset_tx_pins_gpo_h));
			if (ret < 0)
				pr_err("[HS_BOARD]UART TX GPO pins_enable failed\n");
			pr_info("[HS_BOARD]UART TX GPO 1\n");
			break;
		case 2:
			ret = nmk_config_pins(csndug_headset_tx_pins_uart,ARRAY_SIZE(csndug_headset_tx_pins_uart));
			if (ret < 0)
				pr_err("[HS_BOARD]UART TX alternativ failed\n");
			pr_info("[HS_BOARD]UART TX alternative\n");
			break;
	}
}

static void uart_lv_shift_en(int enable)
{
	gpio_set_value_cansleep(CSNDUG_AUD_UART_OEz, enable);
	pr_info("[HS_BOARD]level shift %d\n", enable);
}
#endif
static void headset_power(int hs_enable)
{
#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
	gpio_direction_output(CSNDUG_AUD_UART_OEz, 1);
#endif
	gpio_direction_output(CSNDUG_AUD_2V85_EN, hs_enable);
}

static void headset_init(void)
{
	int ret;
#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
	pr_info("Headset 1-wire init");
	ret = gpio_request(CSNDUG_AUD_UART_OEz, "HS_LVL_SHF");
	if (ret < 0) {
			pr_err("[HS] %s: ERROR: Unable to get H6SDB GPIO %d \n",
					__func__, CSNDUG_AUD_UART_OEz);
		}

	ret = gpio_request(CSNDUG_AUD_2V85_EN, "HS_MIC_BIAS_SW");
	if (ret < 0) {
			pr_err("[HS] %s: ERROR: Unable to get H6SAB GPIO %d \n",
					__func__, CSNDUG_AUD_2V85_EN);
		}

	ret = gpio_request(CSNDUG_AUD_UART_SEL, "UART_SWI");
	if (ret < 0) {
			pr_err("[HS] %s: ERROR: Unable to get H6SDB GPIO %d \n",
					__func__, CSNDUG_AUD_UART_SEL);
		}

	gpio_direction_output(CSNDUG_AUD_UART_OEz, 1); 
	gpio_direction_output(CSNDUG_AUD_2V85_EN, 0);
	gpio_direction_output(CSNDUG_AUD_UART_SEL, 0);
#else
	ret = gpio_request(192, "HS_LVL_SHF");
	ret = gpio_direction_output(192, 1);
#endif
}
static struct platform_device *headset_devices[] = {
	&htc_headset_gpio,
	#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
	&htc_headset_one_wire,
	#endif
	
};

static struct htc_headset_mgr_platform_data htc_headset_mgr_data = {
	.driver_flag			= DRIVER_HS_MGR_FLOAT_DET,
	.headset_devices_num	= ARRAY_SIZE(headset_devices),
	.headset_devices		= headset_devices,
	.headset_config_num		= ARRAY_SIZE(htc_headset_mgr_config),
	.headset_config			= htc_headset_mgr_config,
	.headset_power			= headset_power,
	.headset_init			= headset_init,
#ifdef CONFIG_HTC_HEADSET_ONE_WIRE
	.uart_tx_gpo			= uart_tx_gpo,
	.uart_lv_shift_en		= uart_lv_shift_en,
#endif
};
static struct platform_device htc_headset_mgr = {
	.name	= "HTC_HEADSET_MGR",
	.id		= -1,
	.dev	= 	{
					.platform_data	= &htc_headset_mgr_data,
				},
};

#ifdef CONFIG_LEDS_LP5521
static struct lp5521_led_config lp5521_pri_led[] = {
	[0] = {
		.chan_nr = 0,
		.led_current = 0x28,
		.max_current = 0x28,
		.name="amber",
	},
	[1] = {
		.chan_nr = 1,
		.led_current = 0x28,
		.max_current = 0x28,
		.name = "green",
	},
	[2] = {
		.chan_nr = 2,
		.led_current = 0x1,
		.max_current = 0x1,
		.name = "button-backlight",
	},
};
void lp5521_enble(bool state){
	int ret;

	ret = gpio_request(88, "LED_DRV_EN");
	

	ret = gpio_direction_output(88, state);
	

}

static struct lp5521_platform_data __initdata lp5521_pri_data = {
	.label		= "lp5521_pri",
	.led_config	= &lp5521_pri_led[0],
	.num_channels	= 3,
	.clock_mode	= LP5521_CLOCK_EXT,
	.enable=lp5521_enble,
};
#endif

#ifdef CONFIG_LEDS_LP5521_HTC
static struct led_i2c_config lp5521_led_config[] = {
	{
		.name = "amber",
		.led_cur = 20,
		.led_lux = 100,
	},
	{
		.name = "green",
		.led_cur = 40,
		.led_lux = 100,
	},
	{
		.name = "button-backlight",
		.led_cur = 2,
		.led_lux = 50,
	},
};
static struct led_i2c_platform_data led_data = {
	.num_leds	= ARRAY_SIZE(lp5521_led_config),
	.led_config	= lp5521_led_config,
	.ena_gpio = 88,
};
#endif

#ifdef	CONFIG_TOUCHSCREEN_ATMEL
	#include <linux/atmel_qt602240.h>
#endif

#ifdef CONFIG_TOUCHSCREEN_SYNAPTICS_3K
#include <linux/synaptics_i2c_rmi.h>
#endif

struct csndug_ts_extra {
	struct ux500_pins *pins;
	struct regulator *regulator_1v8;
	struct regulator *regulator_3v3;
	int power_enabled;
};

static struct gpio_keys_button gpio_keys[] = {
	{
		.gpio		= 160,
		.code		= KEY_POWER,
		.desc		= "Power",
		.active_low	= 1,
		
		.wakeup		= 1,
		.debounce_interval = 20, 
	},
	{
		.gpio		= 166,
		.code		= KEY_VOLUMEUP,
		.desc		= "VolUp",
		.active_low	= 1,
		.debounce_interval = 20, 
	},
	{
		.gpio		= 168,
		.code		= KEY_VOLUMEDOWN,
		.desc		= "VolDown",
		.active_low	= 1,
		.debounce_interval = 20, 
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

#ifdef CONFIG_INPUT_KEYRESET
#include <linux/keyreset.h>
static struct keyreset_platform_data reset_keys_pdata = {
	.keys_down = {
		KEY_POWER,
		KEY_VOLUMEDOWN,
		KEY_VOLUMEUP,
		0
	},
};

static struct platform_device reset_keys_device = {
	.name = KEYRESET_NAME,
	.dev.platform_data = &reset_keys_pdata,
};

int __init add_reset_keys(void)
{
	if (platform_device_register(&reset_keys_device))
		printk(KERN_WARNING "%s: register reset key fail\n", __func__);
	return 0;
}
#endif

#ifdef CONFIG_AB8500_DENC
static struct ab8500_denc_platform_data ab8500_denc_pdata = {
	.ddr_enable = true,
	.ddr_little_endian = false,
};
#endif

static struct ab8500_gpio_platform_data ab8505_gpio_pdata = {
	.gpio_base		= AB8500_PIN_GPIO(1),
	.irq_base		= MOP500_AB8500_VIR_GPIO_IRQ_BASE,
	.config_reg     =    {0x07, 0x36, 0x01, 0x00, 0x00, 0x00, 0x1A},

	.config_direction  = {0x00, 0x20, 0x00, 0x02, 0x00, 0x00, 0x00},

	.config_pullups    = {0xE0, 0x11, 0x00, 0x00, 0x00, 0x00, 0x06},
};

static struct ab8500_sysctrl_platform_data ab8500_sysctrl_pdata = {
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

static int phy_init_seq[] = {
       0x12,0x05,0xcf,
       0x12,0x06,0x0,
       0x12,0x07,0xf8,
       -1
};

static struct ab8500_platform_data ab8505_platdata = {
	.irq_base	= MOP500_AB8500_IRQ_BASE,
	.regulator	= &ab8505_regulator_plat_data,
#ifdef CONFIG_AB8500_DENC
	.denc		= &ab8500_denc_pdata,
#endif
	.battery	= &ab8505_bm_data,
	.charger	= &ab8500_charger_plat_data,
	.btemp		= &ab8500_btemp_plat_data,
	.fg		= &ab8500_fg_plat_data,
	.chargalg	= &ab8500_chargalg_plat_data,
	.gpio		= &ab8505_gpio_pdata,
	.usb		= &abx500_usbgpio_plat_data,
	.sysctrl	= &ab8500_sysctrl_pdata,
	.pwmled		= &ab8500_pwmled_plat_data,
#ifdef CONFIG_INPUT_AB8500_ACCDET
	.accdet = &ab8500_accdet_pdata,
#endif
#ifdef CONFIG_PM
	.pm_power_off = true,
#endif
	.thermal_time_out = 20, 
#ifdef CONFIG_INPUT_AB8505_MICRO_USB_DETECT
	.iddet = &iddet_adc_val_list,
#endif
	.func = &ab8500_func_plat_data, 
	.phy_init_seq = phy_init_seq,

};

static struct resource ab8500_resources[] = {
	[0] = {
		.start	= IRQ_DB8500_AB8500,
		.end	= IRQ_DB8500_AB8500,
		.flags	= IORESOURCE_IRQ
	}
};

struct platform_device ab8505_device = {
	.name = "ab8505-i2c",
	.id = 0,
	.dev = {
		.platform_data = &ab8505_platdata,
	},
	.num_resources = 1,
	.resource = ab8500_resources,
};

#ifdef	CONFIG_TOUCHSCREEN_ATMEL

#define CSNDUG_TS_GPIO_IRQ 202
#define CSNDUG_TS_GPIO_RESET 204

static int csndug_ts_atmel_init(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	int err = 0;
	struct csndug_ts_extra *extra;

	dev_dbg(dev, "%s() Enter\n", __func__);

	
	extra = kzalloc(sizeof(struct csndug_ts_extra), GFP_KERNEL);
	if (!extra) {
		dev_err(dev, "ERROR: Memory alloc failed\n");
		err = -ENOMEM;
		goto err_alloc;
	}
	
	pdata->extra = extra;

	
	extra->pins = ux500_pins_get(ATMEL_QT602240_NAME);


	if (!extra->pins) {
		dev_err(dev, "ERROR: Couldn't get gpio config \n");
		err = -ENOENT;
		goto err_pins_cfg;
	}

	err = gpio_request(CSNDUG_TS_GPIO_IRQ, ATMEL_QT602240_NAME " irq");

	if (err) {
		dev_err(dev, "ERROR: Could not request irq gpio %d.\n",
			CSNDUG_TS_GPIO_IRQ);
		goto err_irq_pin;
	}

	err = gpio_request(CSNDUG_TS_GPIO_RESET,
	ATMEL_QT602240_NAME " reset");

	if (err) {
		dev_err(dev, "ERROR: Could not request reset gpio %d.\n",
			CSNDUG_TS_GPIO_RESET);
		goto err_reset_pin;
	}

	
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
err_reset_pin:
	gpio_free(CSNDUG_TS_GPIO_RESET);
err_irq_pin:
	gpio_free(CSNDUG_TS_GPIO_IRQ);
err_pins_cfg:
	ux500_pins_put(extra->pins);
err_alloc:
	kfree(extra);
	pdata->extra = NULL;
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static int csndug_ts_atmel_enable(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	int err = 0;
	struct csndug_ts_extra *extra = pdata->extra;

	dev_dbg(dev, "%s() Enter\n", __func__);

	err = ux500_pins_enable(extra->pins);
	if (err) {
		dev_err(dev, "ERROR: Couldn't enable pins config.\n");
		goto err_pins_cfg;
	}

	if (extra->power_enabled) {
		dev_dbg(dev, "Power is already enabled.\n");
		goto out;
	}

	
	gpio_set_value(CSNDUG_TS_GPIO_RESET, 0); 

	
	err = regulator_enable(extra->regulator_3v3);
	if (err) {
		dev_err(dev, "ERROR: Can't enable 3.3v regulator.\n");
		goto err_regu_3v3;
	}

	
	gpio_set_value(CSNDUG_TS_GPIO_RESET, 1);

	msleep(50);

	
	extra->power_enabled = true;

err_pins_cfg:
err_regu_3v3:
out:
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static int csndug_ts_atmel_disable(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	int err = 0;
	struct csndug_ts_extra *extra = pdata->extra;
	dev_dbg(dev, "%s() Enter\n", __func__);

	if (pdata->power_keep_on) {
		dev_dbg(dev, "Configured to keep power enabled. "
			"Skipping power disable.\n");
		goto out;
	}

	
	gpio_set_value(CSNDUG_TS_GPIO_RESET, 0); 

	
	err = regulator_disable(extra->regulator_3v3);
	if (err) {
		dev_err(dev, "ERROR: Can't disable 3.3v regulator.\n");
		goto err_regu_3v3;
	}

	
	extra->power_enabled = false;

	

err_regu_3v3:
out:
	dev_dbg(dev, "%s() Leave err=%d\n", __func__, err);
	return err;
}

static void csndug_ts_atmel_exit(struct device *dev,
	struct atmel_i2c_platform_data *pdata)
{
	struct csndug_ts_extra *extra = pdata->extra;
	dev_dbg(dev, "%s() Enter\n", __func__);

	if (extra->power_enabled) {
		(void) regulator_disable(extra->regulator_1v8);
		(void) regulator_disable(extra->regulator_3v3);
	}
	regulator_put(extra->regulator_3v3);
	regulator_put(extra->regulator_1v8);

	gpio_free(CSNDUG_TS_GPIO_RESET);
	gpio_free(CSNDUG_TS_GPIO_IRQ);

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
		.gpio_irq = CSNDUG_TS_GPIO_IRQ,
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

		.init = csndug_ts_atmel_init,
		.enable = csndug_ts_atmel_enable,
		.disable = csndug_ts_atmel_disable,
		.exit = __devexit_p(csndug_ts_atmel_exit),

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
		.gpio_irq = CSNDUG_TS_GPIO_IRQ,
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

		.init = csndug_ts_atmel_init,
		.enable = csndug_ts_atmel_enable,
		.disable = csndug_ts_atmel_disable,
		.exit = __devexit_p(csndug_ts_atmel_exit),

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
		.gpio_irq = CSNDUG_TS_GPIO_IRQ,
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

		.init = csndug_ts_atmel_init,
		.enable = csndug_ts_atmel_enable,
		.disable = csndug_ts_atmel_disable,
		.exit = __devexit_p(csndug_ts_atmel_exit),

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

		.gpio_irq = CSNDUG_TS_GPIO_IRQ,

		.init = csndug_ts_atmel_init,
		.enable = csndug_ts_atmel_enable,
		.disable = csndug_ts_atmel_disable,
		.exit = __devexit_p(csndug_ts_atmel_exit),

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

#ifdef CONFIG_TOUCHSCREEN_SYNAPTICS_3K
static ssize_t syn_vkeys_show(struct kobject *kobj,
			struct kobj_attribute *attr, char *buf)
{
	return snprintf(buf, 200,
	__stringify(EV_KEY) ":" __stringify(KEY_BACK) ":80:880:100:100"
	":" __stringify(EV_KEY) ":" __stringify(KEY_HOME) ":240:880:100:100"
	":" __stringify(EV_KEY) ":" __stringify(KEY_APP_SWITCH) ":390:880:90:100"
	"\n");
}

static struct kobj_attribute syn_vkeys_attr = {
	.attr = {
		.name = "virtualkeys.synaptics-rmi-touchscreen",
		.mode = S_IRUGO,
	},
	.show = &syn_vkeys_show,
};

static struct attribute *syn_properties_attrs[] = {
	&syn_vkeys_attr.attr,
	NULL
};

static struct attribute_group syn_properties_attr_group = {
	.attrs = syn_properties_attrs,
};

static void syn_init_vkeys(void)
{
	int rc;
	static struct kobject *syn_properties_kobj;

	syn_properties_kobj = kobject_create_and_add("board_properties", NULL);
	if (syn_properties_kobj)
		rc = sysfs_create_group(syn_properties_kobj, &syn_properties_attr_group);
	if (!syn_properties_kobj || rc)
		pr_err("%s: failed to create board_properties\n", __func__);

	return;
}

static struct synaptics_i2c_rmi_platform_data syn_ts_3k_data[] = {
	{
		.packrat_number  = 1293984,						
		.abs_x_min       = 0,
		.abs_x_max       = 720,
		.abs_y_min       = 0,
		.abs_y_max       = 1100,
		.display_width   = 480,
		.display_height  = 800,
		.gpio_irq        = MSM_TP_ATTz,
		.gpio_reset      = MSM_TP_RSTz,
		.default_config  = 1,
		.tw_pin_mask     = 0x0080,
		.sensor_id = 0x00 | SENSOR_ID_CHECKING_EN,
		.report_type     = SYN_AND_REPORT_TYPE_B,
		.psensor_detection = 1,
		.reduce_report_level = {65, 65, 50, 0, 0},
		.default_config = 1,
		.config = {
			0x43, 0x41, 0x30, 0x35, 0x00, 0x7F, 0x03, 0x1E,
			0x05, 0x09, 0x00, 0x01, 0x01, 0x00, 0x10, 0xD0,
			0x02, 0xB0, 0x04, 0x02, 0x14, 0x1E, 0x05, 0x50,
			0xE5, 0x11, 0x07, 0x01, 0x01, 0x3C, 0x16, 0x03,
			0x18, 0x03, 0x0A, 0x57, 0x00, 0x54, 0xCD, 0xBB,
			0x4F, 0xBB, 0x00, 0xE0, 0x00, 0x00, 0x00, 0x00,
			0x09, 0x04, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x19, 0x01, 0x00, 0x0A, 0x0B, 0x13, 0x0A,
			0x00, 0x14, 0x0A, 0x40, 0x64, 0x07, 0xF4, 0x96,
			0xD2, 0x43, 0x2A, 0x05, 0x00, 0x00, 0x00, 0x00,
			0x4C, 0x6C, 0x74, 0x3C, 0x32, 0x00, 0x00, 0x00,
			0x4C, 0x6C, 0x74, 0x1E, 0x05, 0x00, 0x02, 0x5E,
			0x01, 0x80, 0x03, 0x0E, 0x1F, 0x12, 0x36, 0x00,
			0x13, 0x04, 0x1B, 0x00, 0x10, 0xC8, 0x60, 0x68,
			0x60, 0x68, 0x60, 0x68, 0x60, 0x68, 0x32, 0x31,
			0x30, 0x2F, 0x2E, 0x2D, 0x2C, 0x2B, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x88,
			0x13, 0x00, 0x64, 0x00, 0xC8, 0x00, 0x80, 0x0A,
			0x80, 0xB8, 0x0B, 0x00, 0xC0, 0x80, 0x02, 0x02,
			0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x20, 0x20,
			0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x56, 0x59,
			0x5B, 0x5D, 0x5F, 0x61, 0x63, 0x66, 0x00, 0x8C,
			0x00, 0x64, 0xC8, 0x00, 0x00, 0x00, 0x02, 0x04,
			0x06, 0x08, 0x0A, 0x0C, 0x0D, 0x00, 0x31, 0x04,
			0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x51, 0x51, 0x51,
			0x51, 0x51, 0x51, 0x51, 0x51, 0xCD, 0x0D, 0x04,
			0x01, 0x17, 0x15, 0x18, 0x16, 0x19, 0x13, 0x1B,
			0x12, 0x1A, 0x14, 0x11, 0xFF, 0xFF, 0xFF, 0x09,
			0x0F, 0x08, 0x0A, 0x0D, 0x11, 0x13, 0x10, 0x01,
			0x0C, 0x04, 0x05, 0x12, 0x0B, 0x0E, 0x07, 0x06,
			0x02, 0x03, 0xFF, 0x00, 0x10, 0x00, 0x10, 0x00,
			0x10, 0x00, 0x10, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x00, 0x0A, 0x00,
			0x4C, 0x53,
		},
	},
	{
		.packrat_number  = 1293984,						
		.abs_x_min       = 0,
		.abs_x_max       = 720,
		.abs_y_min       = 0,
		.abs_y_max       = 1100,
		.display_width   = 480,
		.display_height  = 800,
		.gpio_irq        = MSM_TP_ATTz,
		.gpio_reset      = MSM_TP_RSTz,
		.default_config  = 1,
		.tw_pin_mask     = 0x0080,
		.sensor_id = 0x80 | SENSOR_ID_CHECKING_EN,
		.report_type     = SYN_AND_REPORT_TYPE_B,
		.psensor_detection = 1,
		.reduce_report_level = {65, 65, 50, 0, 0},
		.default_config = 1,
		.config = {
			0x43, 0x57, 0x30, 0x30, 0x00, 0x7F, 0x03, 0x1E,
			0x05, 0x09, 0x00, 0x01, 0x01, 0x00, 0x10, 0xD0,
			0x02, 0xB0, 0x04, 0x02, 0x14, 0x1E, 0x05, 0x50,
			0xE5, 0x11, 0x07, 0x01, 0x01, 0x3C, 0x16, 0x03,
			0x18, 0x03, 0x0A, 0x57, 0x00, 0x54, 0xCD, 0xBB,
			0x4F, 0xBB, 0x00, 0xE0, 0x00, 0x00, 0x00, 0x00,
			0x09, 0x04, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x19, 0x01, 0x00, 0x0A, 0x0B, 0x13, 0x0A,
			0x00, 0x14, 0x0A, 0x40, 0x64, 0x07, 0xF4, 0x96,
			0xD2, 0x43, 0x2A, 0x05, 0x00, 0x00, 0x00, 0x00,
			0x4C, 0x6C, 0x74, 0x3C, 0x32, 0x00, 0x00, 0x00,
			0x4C, 0x6C, 0x74, 0x1E, 0x05, 0x00, 0x02, 0x5E,
			0x01, 0x80, 0x03, 0x0E, 0x1F, 0x10, 0x36, 0x00,
			0x13, 0x04, 0x1B, 0x00, 0x10, 0xC8, 0x60, 0x68,
			0x60, 0x68, 0x60, 0x68, 0x60, 0x68, 0x32, 0x31,
			0x30, 0x2F, 0x2E, 0x2D, 0x2C, 0x2B, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x88,
			0x13, 0x00, 0x64, 0x00, 0xC8, 0x00, 0x80, 0x0A,
			0x80, 0xB8, 0x0B, 0x00, 0xC0, 0x80, 0x02, 0x02,
			0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x20, 0x20,
			0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x56, 0x59,
			0x5B, 0x5D, 0x5F, 0x61, 0x63, 0x66, 0x00, 0x8C,
			0x00, 0x64, 0xC8, 0x00, 0x00, 0x00, 0x02, 0x04,
			0x06, 0x08, 0x0A, 0x0C, 0x0D, 0x00, 0x31, 0x04,
			0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x51, 0x51, 0x51,
			0x51, 0x51, 0x51, 0x51, 0x51, 0xCD, 0x0D, 0x04,
			0x01, 0x17, 0x15, 0x18, 0x16, 0x19, 0x13, 0x1B,
			0x12, 0x1A, 0x14, 0x11, 0xFF, 0xFF, 0xFF, 0x09,
			0x0F, 0x08, 0x0A, 0x0D, 0x11, 0x13, 0x10, 0x01,
			0x0C, 0x04, 0x05, 0x12, 0x0B, 0x0E, 0x07, 0x06,
			0x02, 0x03, 0xFF, 0x00, 0x10, 0x00, 0x10, 0x00,
			0x10, 0x00, 0x10, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x00, 0x0A, 0x00,
			0x4C, 0x53,
		},
	},
	{
		.packrat_number  = 1248555,
		.abs_x_min       = 0,
		.abs_x_max       = 1100,
		.abs_y_min       = 0,
		.abs_y_max       = 1740,
		.display_width   = 480,
		.display_height  = 800,
		.gpio_irq        = MSM_TP_ATTz,
		.gpio_reset      = MSM_TP_RSTz,
		.default_config  = 1,
		.large_obj_check = 1,
		.tw_pin_mask     = 0x0080,
		.report_type     = SYN_AND_REPORT_TYPE_B,
		.multitouch_calibration = 1,
		.reduce_report_level = {65, 65, 50, 0, 0},
		.psensor_detection = 1,
		.config = {
			0x33, 0x30, 0x00, 0x03, 0x00, 0x7F, 0x03, 0x1E,
			0x05, 0x09, 0x00, 0x01, 0x01, 0x00, 0x10, 0x4C,
			0x04, 0x6C, 0x07, 0x02, 0x14, 0x1E, 0x05, 0x3F,
			0x10, 0x1E, 0x64, 0x01, 0x01, 0x3C, 0x25, 0x02,
			0x21, 0x03, 0xE1, 0x56, 0x00, 0x54, 0x80, 0xBB,
			0x80, 0xBB, 0x00, 0xE0, 0x00, 0x00, 0x00, 0x00,
			0x09, 0x04, 0xAE, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x19, 0x01, 0x00, 0x0A, 0x0B, 0x13, 0x0A,
			0x00, 0x14, 0x0A, 0x40, 0x64, 0x07, 0xF4, 0x96,
			0xD2, 0x43, 0x2A, 0x05, 0x00, 0x00, 0x00, 0x00,
			0x4C, 0x6C, 0x74, 0x3C, 0x32, 0x00, 0x00, 0x00,
			0x4C, 0x6C, 0x74, 0x1E, 0x05, 0x00, 0x02, 0x7C,
			0x01, 0x80, 0x03, 0x0E, 0x1F, 0x12, 0x36, 0x00,
			0x13, 0x04, 0x1B, 0x00, 0x10, 0x00, 0xC0, 0xA0,
			0xA0, 0xA8, 0xA0, 0xA8, 0xA0, 0xA8, 0x47, 0x45,
			0x44, 0x42, 0x41, 0x40, 0x3E, 0x3D, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x88,
			0x13, 0x00, 0x64, 0x00, 0xC8, 0x00, 0x80, 0x0A,
			0x80, 0xB8, 0x0B, 0x00, 0xC0, 0x80, 0x02, 0x02,
			0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x20, 0x20,
			0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x56, 0x59,
			0x5B, 0x5D, 0x5F, 0x61, 0x63, 0x66, 0x00, 0x8C,
			0x00, 0x10, 0x28, 0x00, 0x00, 0x00, 0x02, 0x04,
			0x06, 0x08, 0x0A, 0x0C, 0x0D, 0x04, 0x31, 0x04,
			0x1A, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x51, 0x51, 0x51,
			0x51, 0x51, 0x51, 0x51, 0x51, 0xCD, 0x0D, 0x04,
			0x01, 0x17, 0x15, 0x18, 0x16, 0x19, 0x13, 0x1B,
			0x12, 0x1A, 0x14, 0x11, 0xFF, 0xFF, 0xFF, 0x09,
			0x0F, 0x08, 0x0A, 0x0D, 0x11, 0x13, 0x10, 0x01,
			0x0C, 0x04, 0x05, 0x12, 0x0B, 0x0E, 0x07, 0x06,
			0x02, 0x03, 0xFF, 0x00, 0x10, 0x00, 0x10, 0x00,
			0x10, 0x00, 0x10, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x00, 0x0A, 0x00,
			0x00,
		},
	},
	{
		.packrat_number  = 974353,
		.abs_x_min       = 0,
		.abs_x_max       = 1100,
		.abs_y_min       = 0,
		.abs_y_max       = 1740,
		.display_width   = 480,
		.display_height  = 800,
		.flags           = SYNAPTICS_FLIP_X,
		.gpio_irq        = MSM_TP_ATTz,
		.gpio_reset      = MSM_TP_RSTz,
		.default_config  = 2,
		.large_obj_check = 1,
		.tw_pin_mask     = 0x0080,
		.report_type     = SYN_AND_REPORT_TYPE_B,
		.segmentation_bef_unlock = 0x50,
		.multitouch_calibration = 1,
		.psensor_detection = 1,
		.config = {
			0x32, 0x30, 0x30, 0x31, 0x04, 0x0F, 0x03, 0x1E,
			0x05, 0x20, 0xB1, 0x00, 0x0B, 0x19, 0x19, 0x00,
			0x00, 0x4C, 0x04, 0x6C, 0x07, 0x1E, 0x05, 0x28,
			0xF5, 0x28, 0x1E, 0x05, 0x01, 0x30, 0x00, 0x30,
			0x00, 0x00, 0x48, 0x00, 0x48, 0x44, 0xA0, 0xD3,
			0xA1, 0x00, 0x70, 0x00, 0x00, 0x00, 0x00, 0x0A,
			0x04, 0xC0, 0x00, 0x02, 0xA1, 0x01, 0x80, 0x02,
			0x0D, 0x1E, 0x00, 0x8C, 0x00, 0x19, 0x04, 0x1E,
			0x00, 0x10, 0x0A, 0x01, 0x11, 0x14, 0x1A, 0x12,
			0x1B, 0x13, 0x19, 0x16, 0x18, 0x15, 0x17, 0xFF,
			0xFF, 0xFF, 0x09, 0x0F, 0x08, 0x0A, 0x0D, 0x11,
			0x13, 0x10, 0x01, 0x0C, 0x04, 0x05, 0x12, 0x0B,
			0x0E, 0x07, 0x06, 0x02, 0x03, 0xFF, 0x40, 0x40,
			0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x24, 0x23,
			0x21, 0x20, 0x1F, 0x1D, 0x1C, 0x1A, 0x00, 0x07,
			0x0F, 0x18, 0x21, 0x2B, 0x37, 0x43, 0x00, 0xFF,
			0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
			0x00, 0xFF, 0xFF, 0x00, 0xC0, 0x80, 0x00, 0x10,
			0x00, 0x10, 0x00, 0x10, 0x00, 0x10, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80,
			0x80, 0x80, 0x02, 0x02, 0x02, 0x07, 0x02, 0x03,
			0x09, 0x03, 0x10, 0x10, 0x10, 0x40, 0x10, 0x10,
			0x40, 0x10, 0x59, 0x5D, 0x61, 0x74, 0x6A, 0x4A,
			0x68, 0x52, 0x30, 0x30, 0x00, 0x1E, 0x19, 0x05,
			0x00, 0x00, 0x3D, 0x08,
		}
	},
	{
		.packrat_number = 7788,
		.abs_x_min = 0,
		.abs_x_max = 1100,
		.abs_y_min = 0,
		.abs_y_max = 1770,
		.display_width   = 480,
		.display_height  = 800,
		.flags = SYNAPTICS_FLIP_X,
		.gpio_irq = MSM_TP_ATTz,
		.default_config = 2,
		.large_obj_check = 1,
		.tw_pin_mask = 0x0080,
		.report_type = SYN_AND_REPORT_TYPE_B,
		.segmentation_bef_unlock = 0x50,
	},
};

#endif


static struct akm8963_platform_data compass_platform_data = {
       .layout = 1,
       .outbit = 1,
       .gpio_DRDY = CSNDUG_GPIO_COMPASS_INT,
       .gpio_RST = CSNDUG_GPIO_COMPASS_RST,
};
static struct bma250_platform_data gsensor_bma250_platform_data = {
	.intr = CSNDUG_GPIO_GSENSOR_INT,
	.chip_layout = 1,
	.axis_map_x = 0,
	.axis_map_y = 1,
	.axis_map_z = 2,
	.negate_x = 0,
	.negate_y = 1,
	.negate_z = 1,
};

#ifdef CONFIG_INPUT_CAPELLA_CM3628
static struct cm3628_platform_data cm3628_pdata = {
	.intr = CSNDUG_PS_VOUT,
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
static int capella_cm36282_power(int pwr_device, uint8_t enable)
{
	return 0;
}

static struct cm3629_platform_data cm36282_pdata = {
	.model = CAPELLA_CM36282,
	.ps_select = CM3629_PS1_ONLY,
	.intr = CSNDUG_PS_VOUT,
	.levels = { 3, 5, 18, 170, 735, 2219,
			3033, 4332, 6894, 65535},
	.golden_adc = 0x8AC,
	.power = capella_cm36282_power,
	.cm3629_slave_address = 0xC0>>1,
	.ps1_thd_set = 0x07,
	.ps1_thd_no_cal = 0xF1,
	.ps1_thd_with_cal = 0x07,
	.ps_calibration_rule = 1,
	.ps_conf1_val = CM3629_PS_DR_1_320 | CM3629_PS_IT_1_6T |
			CM3629_PS1_PERS_1,
	.ps_conf2_val = CM3629_PS_ITB_1 | CM3629_PS_ITR_1 |
			CM3629_PS2_INT_DIS | CM3629_PS1_INT_DIS,
	.ps_conf3_val = CM3629_PS2_PROL_32,
};
#endif

static struct pn544_i2c_platform_data nfc_platform_data = {
	.irq_gpio = CSNDUG_GPIO_NFC_IRQ,
	.ven_gpio = CSNDUG_GPIO_NFC_VEN,
	.firm_gpio = CSNDUG_GPIO_NFC_DL_MODE,
	.ven_isinvert = 1,
};


static struct i2c_board_info __initdata csndug_evm_i2c0_devices[] = {
	{
		I2C_BOARD_INFO(BMA250_I2C_NAME, 0x30 >> 1),
		.platform_data = &gsensor_bma250_platform_data,
		.irq = GPIO_TO_IRQ(CSNDUG_GPIO_GSENSOR_INT),
	},
	{
		I2C_BOARD_INFO(AKM8963_I2C_NAME, 0x1A >> 1),
		.platform_data = &compass_platform_data,
		.irq = GPIO_TO_IRQ(CSNDUG_GPIO_COMPASS_INT),
	},
	#ifdef CONFIG_INPUT_CAPELLA_CM3628
	{
		I2C_BOARD_INFO(CM3628_I2C_NAME, 0xC0 >> 1),
		.platform_data = &cm3628_pdata,
		.irq = GPIO_TO_IRQ(CSNDUG_PS_VOUT),
	},
	#endif
	#ifdef CONFIG_INPUT_CAPELLA_CM36282
	{
		I2C_BOARD_INFO(CM3629_I2C_NAME, 0xC0 >> 1),
		.platform_data = &cm36282_pdata,
		.irq = GPIO_TO_IRQ(CSNDUG_PS_VOUT),
	},
	#endif
#ifdef CONFIG_FLASHLIGHT_TPS61310
	{
		I2C_BOARD_INFO("TPS61310_FLASHLIGHT", 0x66 >> 1),
		.platform_data = &csndug_flashlight_data,
	},
#endif
#ifdef CONFIG_LEDS_LP5521
		{
			
			I2C_BOARD_INFO("lp5521", 0x32),
			.platform_data = &lp5521_pri_data,
		},
#endif
#ifdef CONFIG_LEDS_LP5521_HTC
	{
		
		I2C_BOARD_INFO(LED_I2C_NAME, 0x32),
		.platform_data = &led_data,
	},
#endif
#ifdef CONFIG_AMP_RT5501
	{
		I2C_BOARD_INFO("rt5501", 0xF0 >> 1),
		.platform_data= &rt5501_data,
	},
#endif
};
static struct i2c_board_info __initdata csndug_evt_i2c0_devices[] = {
	{
		I2C_BOARD_INFO(BMA250_I2C_NAME, 0x30 >> 1),
		.platform_data = &gsensor_bma250_platform_data,
		.irq = GPIO_TO_IRQ(CSNDUG_GPIO_GSENSOR_INT),
	},
	{
		I2C_BOARD_INFO(AKM8963_I2C_NAME, 0x1A >> 1),
		.platform_data = &compass_platform_data,
		.irq = GPIO_TO_IRQ(CSNDUG_GPIO_COMPASS_INT),
	},
#ifdef CONFIG_INPUT_CAPELLA_CM36282
	{
		I2C_BOARD_INFO(CM3629_I2C_NAME, 0xC0 >> 1),
		.platform_data = &cm36282_pdata,
		.irq = GPIO_TO_IRQ(CSNDUG_PS_VOUT),
	},
#endif
#ifdef CONFIG_AMP_RT5501
	{
		I2C_BOARD_INFO("rt5501", 0xF0 >> 1),
		.platform_data= &rt5501_data,
	},
#endif
#ifdef CONFIG_FLASHLIGHT_TPS61310
	{
		I2C_BOARD_INFO("TPS61310_FLASHLIGHT", 0x66 >> 1),
		.platform_data = &csndug_flashlight_data,
	},
#endif
#ifdef CONFIG_LEDS_LP5521
		{
			
			I2C_BOARD_INFO("lp5521", 0x32),
			.platform_data = &lp5521_pri_data,
		},

#endif
#ifdef CONFIG_LEDS_LP5521_HTC
	{
		
		I2C_BOARD_INFO(LED_I2C_NAME, 0x32),
		.platform_data = &led_data,
	},
#endif
};

#define NUM_PRE_V60_I2C0_DEVICES 1

static struct i2c_board_info __initdata	csndug_i2c1_devices[]= {
#ifdef CONFIG_TOUCHSCREEN_SYNAPTICS_3K
	{
		I2C_BOARD_INFO(SYNAPTICS_3200_NAME, 0x40 >> 1),
		.platform_data = &syn_ts_3k_data,
		.irq = NOMADIK_GPIO_TO_IRQ(MSM_TP_ATTz),
	},
#endif
#ifdef	CONFIG_TOUCHSCREEN_ATMEL
	{
		I2C_BOARD_INFO(ATMEL_QT602240_NAME, 0x94>>1),
		.platform_data	=	&atmel_qt6x_data,
		.irq			=	NOMADIK_GPIO_TO_IRQ(CSNDUG_TS_GPIO_IRQ),
	},
#endif
};
static struct i2c_board_info __initdata csndug_i2c2_devices[] = {
};

static struct i2c_board_info __initdata csndug_i2c3_devices[] = {
	{
		I2C_BOARD_INFO(PN544_I2C_NAME, 0x50 >> 1),
		.platform_data = &nfc_platform_data,
		.irq = GPIO_TO_IRQ(CSNDUG_GPIO_NFC_IRQ),
	},
};


#define NUM_SSP_CLIENTS 10

#ifdef CONFIG_SPI_AIC3254
static struct pl022_ssp_controller csndug_ssp1_data = { 
	.bus_id		= SSP_1_CONTROLLER,
	.num_chipselect	= NUM_SSP_CLIENTS,
	.enable_dma	= 0
};
#endif

#if CONFIG_RAWCHIP_USE_SPI
static pin_cfg_t RawChip_CS_GPIO_LOW[] = {
	GPIO216_GPIO | PIN_OUTPUT_LOW,
};

static pin_cfg_t RawChip_CS_GPIO_HIGH[] = {
	GPIO216_GPIO | PIN_OUTPUT_HIGH,
};

static rawchip_spi_cs_control(u32 command)
{
	if (command == 0)
		nmk_config_pins(RawChip_CS_GPIO_LOW, ARRAY_SIZE(RawChip_CS_GPIO_LOW));
	else
		nmk_config_pins(RawChip_CS_GPIO_HIGH, ARRAY_SIZE(RawChip_CS_GPIO_HIGH));
}

static struct pl022_config_chip rawchip_info = {
	.com_mode = INTERRUPT_TRANSFER,
	.iface = SSP_INTERFACE_MOTOROLA_SPI,
	.hierarchy = SSP_MASTER,
	.slave_tx_disable = 0,
	.rx_lev_trig = SSP_RX_1_OR_MORE_ELEM,
	.tx_lev_trig = SSP_TX_1_OR_MORE_EMPTY_LOC,
	.ctrl_len = SSP_BITS_8,
	.clk_freq = {
		.cpsdvsr = 16,
		.scr = 1,
	},
	.wait_state = SSP_MWIRE_WAIT_ZERO,
	.clkdelay = SSP_FEEDBACK_CLK_DELAY_1T,
	.duplex = SSP_MICROWIRE_CHANNEL_FULL_DUPLEX,
	.cs_control = rawchip_spi_cs_control,
};

static struct pl022_ssp_controller rawchip_spi2_data = {
	
	.bus_id = SPI023_2_CONTROLLER,
	.num_chipselect = 10,
	.enable_dma = 0
};
#endif
#ifdef CONFIG_I2C_DEBUG
#include <linux/i2c/i2c_debug.h>
static pin_cfg_t csndug_i2c_bus_pins_gpio_cfg[] = {
	
	GPIO147_GPIO,
	GPIO148_GPIO,

	
	GPIO16_GPIO,
	GPIO17_GPIO,

	
	GPIO10_GPIO,
	GPIO11_GPIO,

	
	GPIO229_GPIO,
        GPIO230_GPIO,
};

static pin_cfg_t csndug_i2c_bus_pins_normal_cfg[] = {
	
	GPIO147_I2C0_SCL,
	GPIO148_I2C0_SDA,

	
	GPIO16_I2C1_SCL,
	GPIO17_I2C1_SDA,

	
	GPIO10_I2C2_SDA,
	GPIO11_I2C2_SCL,

	
	GPIO229_I2C3_SDA,
	GPIO230_I2C3_SCL,
};

static void setupI2CPlatformData(int adap_id, struct nmk_i2c_controller *pdata)
{
	struct i2c_debug_platform_data *htc_data = 0;
	printk(KERN_INFO "[NMK].%d: setting up hTC I2C debug tools....\n", adap_id);

	htc_data = kzalloc(sizeof(struct i2c_debug_platform_data), GFP_KERNEL);
	if (!htc_data) {
		goto err_alloc_htc_data_failed;
	}
	pdata->htc_pdata = htc_data;

	htc_data->recoverSetting = &csndug_i2c_bus_pins_gpio_cfg[adap_id*2];

	htc_data->operatingSetting = &csndug_i2c_bus_pins_normal_cfg[adap_id*2];

	switch (adap_id) {
	case 0:
		htc_data->gpio_clk = CSNDUG_GPIO_I2C0_SCL;
		htc_data->gpio_data = CSNDUG_GPIO_I2C0_SDA;
		break;
	case 1:
		htc_data->gpio_clk = CSNDUG_GPIO_I2C1_SCL;
		htc_data->gpio_data = CSNDUG_GPIO_I2C1_SDA;
		break;
	case 2:
		htc_data->gpio_clk = CSNDUG_GPIO_I2C2_SCL;
		htc_data->gpio_data = CSNDUG_GPIO_I2C2_SDA;
		break;
	case 3:
		htc_data->gpio_clk = CSNDUG_GPIO_I2C3_SCL;
		htc_data->gpio_data = CSNDUG_GPIO_I2C3_SDA;
		break;
	}

	htc_data->allocDone = 1;
	printk(KERN_INFO "[NMK].%d: set gpio_clk:%d, gpio_data:%d\n", adap_id, htc_data->gpio_clk, htc_data->gpio_data);

	return;

err_alloc_htc_data_failed:
	printk(KERN_INFO "[NMK].%d: failed to set up hTC I2C debug tools....\n", adap_id);
	return;
}

void freeI2CPlatformData(struct nmk_i2c_controller *pdata)
{
	if (pdata)
		if (pdata->htc_pdata)
			kfree(pdata->htc_pdata);
}

#define U8500_I2C_CONTROLLER(id, _slsu, _tft, _rft, clk, t_out, _sm)	\
static struct nmk_i2c_controller u8500_i2c##id##_data = { \
				\
	.slsu		= _slsu,	\
			\
	.tft		= _tft,		\
			\
	.rft		= _rft,		\
		\
	.clk_freq	= clk,		\
	\
	.timeout	= t_out,	\
	.sm		= _sm,		\
	.setupI2CPlatformData = setupI2CPlatformData, \
	.freeI2CPlatformData = freeI2CPlatformData, \
}
#else
#define U8500_I2C_CONTROLLER(id, _slsu, _tft, _rft, clk, t_out, _sm)	\
static struct nmk_i2c_controller u8500_i2c##id##_data = { \
				\
	.slsu		= _slsu,	\
			\
	.tft		= _tft,		\
			\
	.rft		= _rft,		\
		\
	.clk_freq	= clk,		\
	\
	.timeout	= t_out,	\
	.sm		= _sm,		\
}
#endif


U8500_I2C_CONTROLLER(0, 0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);
U8500_I2C_CONTROLLER(1, 0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);
U8500_I2C_CONTROLLER(2,	0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);
U8500_I2C_CONTROLLER(3,	0xe, 1, 8, 400000, 200, I2C_FREQ_MODE_FAST);

#ifdef CONFIG_SPI_AIC3254
static void aic3254_spi_cs_control(u32 command)
{
	
}

struct pl022_config_chip aic3254_chip_info = {
	.com_mode = INTERRUPT_TRANSFER,
	.iface = SSP_INTERFACE_MOTOROLA_SPI,
	
	.hierarchy = SSP_MASTER,
	
	.slave_tx_disable = 0,
	.rx_lev_trig = SSP_RX_1_OR_MORE_ELEM,
	.tx_lev_trig = SSP_TX_1_OR_MORE_EMPTY_LOC,
	.ctrl_len = SSP_BITS_8,
	.clk_freq = {
		
		.cpsdvsr = 4,
		.scr = 1,
	},
	.wait_state = SSP_MWIRE_WAIT_ZERO,
	.duplex = SSP_MICROWIRE_CHANNEL_FULL_DUPLEX,
	.cs_control = aic3254_spi_cs_control,
};
#endif

static void __init csndug_i2c_init(void)
{
	db8500_add_i2c0(&u8500_i2c0_data);
	db8500_add_i2c1(&u8500_i2c1_data);
	db8500_add_i2c2(&u8500_i2c2_data);
	db8500_add_i2c3(&u8500_i2c3_data);

	if (cp2_get_board_revision() >= BOARD_EVT_XA) {
		printk(KERN_DEBUG "EVT I2C devices!\n");
		i2c_register_board_info(0, csndug_evt_i2c0_devices, ARRAY_SIZE(csndug_evt_i2c0_devices));
	} else {
		printk(KERN_DEBUG "EVM I2C devices!\n");
		i2c_register_board_info(0, csndug_evm_i2c0_devices, ARRAY_SIZE(csndug_evm_i2c0_devices));
	}
	i2c_register_board_info(1, csndug_i2c1_devices, ARRAY_SIZE(csndug_i2c1_devices));
	
	i2c_register_board_info(3, csndug_i2c3_devices, ARRAY_SIZE(csndug_i2c3_devices));
}

#ifdef CONFIG_USB_G_ANDROID
static struct android_usb_platform_data android_usb_data = {
	.vendor_id	= 0xbb4,
	.product_id	= 0xde3,
	.usb_id_pin_gpio	= 163,

	.product_name   = "Android Phone",
	.manufacturer_name = "HTC",
	.serial_number  = "0123456789ABCDEF0123456789ABCDE",

	.rndisVendorDescr = "HTC",
	.rndisVendorID = 0xbb4,
	.rndisEthaddr = {0x01, 0x11, 0x22, 0x33, 0x44, 0x55},

	.ecmVendorDescr = "HTC",
	.ecmVendorID = 0xbb4,
	.ecmEthaddr = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55},
	.fserial_init_string = "tty:modem,tty:serial,tty:serial,tty:serial",
};

static struct platform_device android_usb_device = {
	.name	= "android_usb",
	.id	= -1,
	.dev	= {
		.platform_data	= &android_usb_data,
	},
};
#endif
static struct spi_board_info csndug_spi_devices[] = {
#if CONFIG_RAWCHIP_USE_SPI
	{
		.modalias	= "spi_rawchip",
		.controller_data = &rawchip_info,
		.mode           = SPI_MODE_0,
		.bus_num        = SPI023_2_CONTROLLER,
		.chip_select    = 0,
		.max_speed_hz   = 10800000,	
	},
#endif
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
	.irq_num		= GPIO_TO_IRQ(CSNDUG_GPIO_SIM1_DETECT_INT),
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
#define CSNDUG_GPIO_USB_ID_PIN	163
#define GPIO_163		PIN_CFG(CSNDUG_GPIO_USB_ID_PIN, GPIO)

void config_csndug_usb_id_gpios(bool output)
{
	if (output) {
		nmk_config_pin(GPIO_163 | PIN_DIR_OUTPUT, false);
		gpio_set_value(CSNDUG_GPIO_USB_ID_PIN, 1);
		pr_info("[CABLE] %s %d output high\n",
			__func__, CSNDUG_GPIO_USB_ID_PIN);
	} else {
		nmk_config_pin(GPIO_163 | PIN_INPUT_NOPULL, false);
		pr_info("[CABLE] %s %d input none pull\n",
			__func__, CSNDUG_GPIO_USB_ID_PIN);
	}
}

#define CSNDUG_GPIO_USB_HOST_ENABLE_PIN        222
#define GPIO_222               PIN_CFG(CSNDUG_GPIO_USB_HOST_ENABLE_PIN, GPIO)

void csndug_enable_host_mode(bool enable)
{
       if (enable) {
               nmk_config_pin(GPIO_222 | PIN_DIR_OUTPUT, false);
               gpio_set_value(CSNDUG_GPIO_USB_HOST_ENABLE_PIN, 1);
               pr_info("[CABLE] %s %d output high\n",
                       __func__, CSNDUG_GPIO_USB_HOST_ENABLE_PIN);
       } else {
               nmk_config_pin(GPIO_222 | PIN_DIR_OUTPUT, false);
               gpio_set_value(CSNDUG_GPIO_USB_HOST_ENABLE_PIN, 0);
               pr_info("[CABLE] %s %d output low\n",
                       __func__, CSNDUG_GPIO_USB_HOST_ENABLE_PIN);
       }
}


static int64_t csndug_get_usbid_adc(void)
{
	static struct ab8500_gpadc *gpadc = NULL;
	if (!gpadc)
		gpadc = ab8500_gpadc_get();
	return ab8500_gpadc_convert(gpadc, ACC_DETECT1);
}

static struct cable_detect_platform_data cable_detect_pdata = {
	.detect_type            = CABLE_TYPE_AB8500,
	.usb_id_pin_gpio        = CSNDUG_GPIO_USB_ID_PIN,
	.config_usb_id_gpios    = config_csndug_usb_id_gpios,
	.get_adc_cb             = csndug_get_usbid_adc,
	.enable_host_mode	= csndug_enable_host_mode,
};

static struct platform_device cable_detect_device = {
	.name   = "cable_detect",
	.id     = -1,
	.dev    = {
		.platform_data = &cable_detect_pdata,
	},
};
#endif

#ifdef CONFIG_BT
static struct platform_device csndug_rfkill = {
	.name = "csndug_rfkill",
	.id = -1,
};
#endif

static struct platform_device *csndug_platform_devs[] __initdata = {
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
#ifdef CONFIG_BT
	&csndug_rfkill,
#endif
	&msm_rawchip_device,
#ifdef CONFIG_CABLE_DETECT_ACCESSORY
	&cable_detect_device,
#endif
   &db8500_mali_gpu_device
};


#define NUM_MSP_CLIENTS 10

static struct stm_msp_controller csndug_msp2_spi_data = {
	.id		= 2,
	.num_chipselect	= NUM_MSP_CLIENTS,
	.base_addr	= U8500_MSP2_BASE,
	.device_name	= "msp2",
};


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
	.num_chipselect = NUM_SSP_CLIENTS,
};

static void __init csndug_spi_init(void)
{
	db8500_add_ssp0(&ssp0_platform_data);
#ifdef CONFIG_SPI_AIC3254
	printk(KERN_INFO "AIC3254 spi init");
	db8500_add_ssp1(&csndug_ssp1_data);
#endif
	db8500_add_spi2(&rawchip_spi2_data);
	prcmu_enable_spi2();

	
	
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

#endif 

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

static pin_cfg_t csndug_pins_uart0[] = {
	GPIO0_U0_CTSn   | PIN_INPUT_PULLUP,
	GPIO1_U0_RTSn   | PIN_OUTPUT_HIGH,
	GPIO2_U0_RXD    | PIN_INPUT_PULLUP,
	GPIO3_U0_TXD    | PIN_OUTPUT_HIGH,
};

#ifdef CONFIG_BT
static pin_cfg_t csndug_bt_pins_uart1[] = {
	GPIO4_U1_RXD    | PIN_INPUT_PULLUP,
	GPIO5_U1_TXD    | PIN_OUTPUT_HIGH,
	GPIO6_U1_CTSn   | PIN_INPUT_PULLUP,
	GPIO7_U1_RTSn   | PIN_OUTPUT_HIGH,
};
#endif

static pin_cfg_t csndug_pins_uart2[] = {
	GPIO31_U2_CTSn   | PIN_INPUT_PULLUP,
	GPIO32_U2_RTSn   | PIN_OUTPUT_HIGH,
	GPIO29_U2_RXD    | PIN_INPUT_PULLUP,
	GPIO30_U2_TXD    | PIN_OUTPUT_HIGH,
};

static pin_cfg_t cam_pin_init[] = {
	GPIO74_GPIO | PIN_OUTPUT_LOW,  
};

void camera_pin_init(void)
{
	int ret=0;
	ret = nmk_config_pins(cam_pin_init,ARRAY_SIZE(cam_pin_init));
	if (ret < 0){
		printk("[CAM]unable to config cam_pin_init!\n");
	}
}

#define PRCC_K_SOFTRST_SET      0x18
#define PRCC_K_SOFTRST_CLEAR    0x1C
static void ux500_uart0_reset(void)
{
	void __iomem *prcc_rst_set, *prcc_rst_clr;

	prcc_rst_set = (void __iomem *)IO_ADDRESS(U8500_CLKRST1_BASE +
			PRCC_K_SOFTRST_SET);
	prcc_rst_clr = (void __iomem *)IO_ADDRESS(U8500_CLKRST1_BASE +
			PRCC_K_SOFTRST_CLEAR);

	
	writel((readl(prcc_rst_clr) | 0x1), prcc_rst_clr);
	udelay(1);

	
	writel((readl(prcc_rst_set) | 0x1), prcc_rst_set);
	udelay(1);
}

static void ux500_uart0_init(void)
{
	int ret;

	ret = nmk_config_pins(csndug_pins_uart0,
			ARRAY_SIZE(csndug_pins_uart0));
	if (ret < 0)
		pr_err("pl011: uart pins_enable failed\n");
}

static void ux500_uart0_exit(void)
{
	int ret;

	ret = nmk_config_pins_sleep(csndug_pins_uart0,
			ARRAY_SIZE(csndug_pins_uart0));
	if (ret < 0)
		pr_err("pl011: uart pins_disable failed\n");
}

#ifdef CONFIG_BT
static void ux500_bt_uart1_init(void)
{
	int ret;

	ret = nmk_config_pins(csndug_bt_pins_uart1,
			ARRAY_SIZE(csndug_bt_pins_uart1));
	if (ret < 0)
		pr_err("pl011: uart pins_enable failed\n");
}

static void ux500_bt_uart1_exit(void)
{
	int ret;

	ret = nmk_config_pins_sleep(csndug_bt_pins_uart1,
			ARRAY_SIZE(csndug_bt_pins_uart1));
	if (ret < 0)
		pr_err("pl011: uart pins_disable failed\n");
}
#endif

static void ux500_uart2_init(void)
{
	int ret;

	ret = nmk_config_pins(csndug_pins_uart2,
			ARRAY_SIZE(csndug_pins_uart2));
	if (ret < 0)
		pr_err("pl011: uart2 pins_enable failed\n");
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
#ifdef CONFIG_BT
	.init = ux500_bt_uart1_init,
	.exit = ux500_bt_uart1_exit,
	.rx_wakeup_irq = GPIO_TO_IRQ(DUG_GPIO_BT_HOST_WAKE),
	.bt_uart_port = DUG_BT_UART_PORT,
	.bt_wake_pin = DUG_GPIO_BT_WAKE,
	.bt_host_wake_pin = DUG_GPIO_BT_HOST_WAKE,
#endif
};

static struct amba_pl011_data uart2_plat = {
	.dma_filter = stedma40_filter,
	.dma_rx_param = &uart2_dma_cfg_rx,
	.dma_tx_param = &uart2_dma_cfg_tx,
	.init = ux500_uart2_init,

};

#ifdef CONFIG_PERFLOCK_HTC
static unsigned csndug_perf_acpu_table[] = {
	400000000, 
	400000000, 
	800000000, 
	1150000000,
	1150000000,
};

static struct perflock_platform_data csndug_perflock_data = {
	.perf_acpu_table = csndug_perf_acpu_table,
	.table_size = ARRAY_SIZE(csndug_perf_acpu_table),
};

static struct perflock_platform_data csndug_cpufreq_ceiling_data = {
	.perf_acpu_table = csndug_perf_acpu_table,
	.table_size = ARRAY_SIZE(csndug_perf_acpu_table),
};
#endif 

static void __init csndug_uart_init(void)
{
	db8500_add_uart0(&uart0_plat);
	db8500_add_uart1(&uart1_plat);
	db8500_add_uart2(&uart2_plat);
}

#ifdef CONFIG_SPI_AIC3254
static __init void csndug_reset_3254(void)
{
	gpio_set_value(AUD_A3254_RST, 0);
	msleep(1);
	gpio_set_value(AUD_A3254_RST, 1);
}
#endif

static __init void csndug_audio_init(void)
{
#ifdef CONFIG_SPI_AIC3254
	csndug_reset_3254();
#endif
}

static void __init u8500_cryp1_hash1_init(void)
{
	db8500_add_cryp1(&u8500_cryp1_platform_data);
	db8500_add_hash1(&u8500_hash1_platform_data);
}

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
static void csndug_usb_init()
{
	
	if (board_mfg_mode() == 0) {
		android_usb_data.nluns = 1;
		android_usb_data.cdrom_lun = 0x1;
	}
}
#endif

static void __init csndug_init_machine(void)
{
	struct proc_dir_entry *entry = NULL; 

	accessory_detect_config();

#ifdef CONFIG_USB_G_ANDROID
	fetch_usb_serial_no();
	csndug_usb_init();
#endif
	u8500_init_devices();
	platform_device_register(&db8500_prcmu_device);
	platform_device_register(&u8500_usecase_gov_device);

	csndug_pins_init();

	csndug_regulator_init();

	u8500_cryp1_hash1_init();

#ifdef CONFIG_HSI
	hsi_register_board_info(u8500_hsi_devices,
				ARRAY_SIZE(u8500_hsi_devices));
#endif
	if ((htc_get_config(0) & 0xc)||(board_mfg_modem_mode() != 0)){
				htc_headset_mgr_data.headset_devices_num--;
				htc_headset_mgr_data.headset_devices[1] = NULL;
				}
	
	
	
	
		platform_add_devices(csndug_platform_devs,
					ARRAY_SIZE(csndug_platform_devs));
	

	platform_device_register(&db8500_cpuidle_device);

	platform_device_register(&ram_console_device);

#ifdef CONFIG_PERFLOCK_HTC
	perflock_init(&csndug_perflock_data);	
	cpufreq_ceiling_init(&csndug_cpufreq_ceiling_data);	
#endif 

	
	spi_register_board_info(csndug_spi_devices,
	ARRAY_SIZE(csndug_spi_devices));

	csndug_i2c_init();
	csndug_sdi_init();
	csndug_msp_init();
	csndug_spi_init();
	csndug_uart_init();
	csndug_wifi_init();       
	add_gpio_keys();
#ifdef CONFIG_INPUT_KEYRESET
	add_reset_keys();
#endif
	csndug_audio_init();

	
	if (board_emmc_boot()) {
		
		create_proc_read_entry("emmc", 0, NULL, emmc_partition_read_proc, NULL);
	} else {
		printk(KERN_INFO "!board_emmc_boot(), do not read proc/emmc\n");
	}
	

	
	entry = create_proc_read_entry("dying_processes", 0, NULL, dying_processors_read_proc, NULL);
	if (!entry)
		printk(KERN_ERR"Create /proc/dying_processes FAILED!\n");
	


	platform_device_register(&ab8505_device);

#ifdef CONFIG_BT
	bt_export_bd_address();
#endif
#ifdef CONFIG_TOUCHSCREEN_SYNAPTICS_3K
		syn_init_vkeys();
#endif
	
	regulator_has_full_constraints();

	
	csndug_debug_info_init();
	
	camera_pin_init();
}

#ifdef CONFIG_STE_HUNG_TRACE
#include <linux/memblock.h>

static void __init mop500_reserve(void)
{
        extern unsigned long ncpool_phys;

        memblock_remove(ncpool_phys, SZ_8M);
}


#include <linux/genalloc.h>

#endif

MACHINE_START(CSNDUG, "csndug")
	
	.boot_params	= 0x100,
	.map_io		= u8500_map_io,
	.init_irq	= ux500_init_irq,
	
	.timer		= &ux500_timer,
	.init_machine	= csndug_init_machine,
#ifdef CONFIG_STE_HUNG_TRACE
       .reserve        = mop500_reserve,
#endif
MACHINE_END
