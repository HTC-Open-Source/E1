/*
 * Bluetooth rfkill power control
 *
 * Copyright (C) 2009 Google, Inc.
 * Copyright (C) 2010 HTC Corporation.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/gpio.h>
#include <linux/rfkill.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
/* GPIO mode change headers*/
#include <plat/pincfg.h>
#include <pins-db8500.h>
#include <plat/gpio-nomadik.h>

#include "board-prototd.h"
#include <linux/interrupt.h>
#include <linux/irq.h>

/* TODO: should we move GPIO defines to board-prototd.h ?  */
/* BT */
#define PROTOTD_GPIO_BT_UART0_RX         (4)
#define PROTOTD_GPIO_BT_UART0_TX         (5)
#define PROTOTD_GPIO_BT_UART0_CTS        (6)
#define PROTOTD_GPIO_BT_UART0_RTS        (7)
#define PROTOTD_GPIO_BT_RESET            (82)
#define PROTOTD_GPIO_BT_EN               (92)
#define PROTOTD_GPIO_BT_WAKE             (151)
#define PROTOTD_GPIO_BT_HOST_WAKE        (201)

static struct rfkill *bt_rfk;
static const char bt_name[] = "bcm4330";

/* BCM4330 control pins */
static pin_cfg_t prototd_bt_chip_init_pins[] = {
	GPIO82_GPIO    | PIN_OUTPUT_LOW,  /* BT_RESET */
	GPIO92_GPIO    | PIN_OUTPUT_LOW,  /* BT_EN */
	GPIO151_GPIO   | PIN_OUTPUT_LOW,  /* BT_WAKE */
	GPIO201_GPIO   | PIN_INPUT_PULLUP,/* BT_HOST_WAKE */
};

#if 0
/* BT On Uart1 settings */
static pin_cfg_t prototd_bt_on_pins[] = {
	GPIO4_U1_RXD   | PIN_INPUT_PULLUP,
	GPIO5_U1_TXD   | PIN_OUTPUT_HIGH,
	GPIO6_U1_CTSn  | PIN_INPUT_PULLUP,
	GPIO7_U1_RTSn  | PIN_OUTPUT_HIGH,
};

/* BT Off Uart1 settings */
static pin_cfg_t prototd_bt_off_pins[] = {
	GPIO4_GPIO   | PIN_INPUT_PULLUP,
	GPIO5_GPIO   | PIN_OUTPUT_HIGH,
	GPIO6_GPIO   | PIN_INPUT_PULLUP,
	GPIO7_GPIO   | PIN_OUTPUT_HIGH,
};
#endif

static void prototd_config_bt_on(void)
{
	int ret;
	printk(KERN_INFO "[BT]-- PWR ON --\n");

/*
	Don't config UART pin in rfkill driver
	This will make UART tx/rx abnormal
	All pins should config in UART driver
*/
#if 0
	/* Config UART1 pins*/
	nmk_gpio_clocks_enable();
	ret = nmk_config_pins(prototd_bt_on_pins,
			ARRAY_SIZE(prototd_bt_on_pins));
	nmk_gpio_clocks_disable();
	if (ret < 0)
		printk(KERN_ERR "[BT]uart pins_enable failed\n");

	mdelay(10);
#endif
	/* Power up BCM4330 */
	gpio_set_value(PROTOTD_GPIO_BT_EN, 0);
	gpio_set_value(PROTOTD_GPIO_BT_RESET, 0);
	mdelay(10);
	gpio_set_value(PROTOTD_GPIO_BT_EN, 1);
	gpio_set_value(PROTOTD_GPIO_BT_RESET, 1);

	mdelay(2);
	enable_irq_wake(GPIO_TO_IRQ(PROTOTD_GPIO_BT_HOST_WAKE));
}

static void prototd_config_bt_off(void)
{
	int ret;
	printk(KERN_INFO "[BT]-- PWR OFF --\n");

	/* Power off BCM4330 */
	gpio_set_value(PROTOTD_GPIO_BT_EN, 0);
	gpio_set_value(PROTOTD_GPIO_BT_RESET, 0);
	gpio_set_value(PROTOTD_GPIO_BT_WAKE, 1);

	disable_irq_wake(GPIO_TO_IRQ(PROTOTD_GPIO_BT_HOST_WAKE));

#if 0
	mdelay(2);

	/* Config UART1 pins*/
	nmk_gpio_clocks_enable();
	ret = nmk_config_pins(prototd_bt_off_pins,
			ARRAY_SIZE(prototd_bt_off_pins));
	nmk_gpio_clocks_disable();
	if (ret < 0)
		printk(KERN_ERR "[BT]uart pins config failed\n");
#endif
}

static int bluetooth_set_power(void *data, bool state)
{
	if (!state)
		prototd_config_bt_on();
	else
		prototd_config_bt_off();

	return 0;
}

static struct rfkill_ops prototd_rfkill_ops = {
	.set_block = bluetooth_set_power,
};

static int prototd_rfkill_probe(struct platform_device *pdev)
{
	int rc = 0;
	int ret;
	bool default_state = true;  /* off */

    printk(KERN_INFO "[BT]-- prototd_rfkill_probe --\n");

#if 0
	struct wl127x_rfkill_platform_data *pdata = pdev->dev.platform_data;
	rc = gpio_request(pdata->nshutdown_gpio, "wl127x_nshutdown_gpio");
	if (unlikely(rc))
		return rc;

	rc = gpio_direction_output(pdata->nshutdown_gpio, 0);
	if (unlikely(rc))
		return rc;
#endif
	/* Init BT pins */
	nmk_gpio_clocks_enable();
	ret = nmk_config_pins(prototd_bt_chip_init_pins,
			ARRAY_SIZE(prototd_bt_chip_init_pins));
	nmk_gpio_clocks_disable();
	if (ret < 0)
		printk(KERN_ERR "[BT]BT pins config failed\n");

	bt_rfk = rfkill_alloc(bt_name, &pdev->dev, RFKILL_TYPE_BLUETOOTH,
						 &prototd_rfkill_ops, NULL);
	if (!bt_rfk)
		return -ENOMEM;

	rfkill_set_states(bt_rfk, default_state, false);

	/* userspace cannot take exclusive control */
	rc = rfkill_register(bt_rfk);

	if (rc) {
		rfkill_destroy(bt_rfk);
		return rc;
	}
	return 0;
}

static int prototd_rfkill_remove(struct platform_device *pdev)
{
	rfkill_unregister(bt_rfk);
	rfkill_destroy(bt_rfk);
	return 0;
}

static struct platform_driver prototd_rfkill_platform_driver = {
	.probe = prototd_rfkill_probe,
	.remove = prototd_rfkill_remove,
	.driver = {
		   .name = "prototd_rfkill",
		   .owner = THIS_MODULE,
		   },
};

static int __init prototd_rfkill_init(void)
{
	return platform_driver_register(&prototd_rfkill_platform_driver);
}

static void __exit prototd_rfkill_exit(void)
{
	platform_driver_unregister(&prototd_rfkill_platform_driver);
}

module_init(prototd_rfkill_init);
module_exit(prototd_rfkill_exit);

MODULE_ALIAS("platform:prototd");
MODULE_DESCRIPTION("prototd_rfkill");
MODULE_AUTHOR("Htc");
MODULE_LICENSE("GPL");
