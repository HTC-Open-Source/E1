/*
 * arch/arm/mach-ux500/htc_flashlight.c - The flashlight driver
 * Copyright (C) 2009  HTC Corporation
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#define DEBUG
#define pr_fmt(fmt) "[FLT] " fmt

#include <asm/gpio.h>
#include <linux/delay.h>
#include <linux/earlysuspend.h>
#include <linux/platform_device.h>
#include <mach/htc_flashlight.h>
#include <asm/io.h>
#include <linux/leds.h>
#include <linux/hrtimer.h>
#include <linux/wakelock.h>
#include <linux/slab.h>
#include <linux/gpio.h>
#include <plat/gpio-nomadik.h>
#include <plat/pincfg.h>

struct flash_driver {
	struct led_classdev fl_lcdev;
#ifdef CONFIG_HAS_EARLYSUSPEND
	struct early_suspend early_suspend;
#endif
	struct hrtimer timer;
	struct wake_lock wake_lock;
	spinlock_t spin_lock;
	unsigned long spinlock_flags;

	uint32_t gpio_torch;
	uint32_t gpio_flash;
	uint32_t torch_set1;
	uint32_t torch_set2;
	uint32_t flash_duration;
	enum flashlight_mode mode;
	int (*chip_control) (struct flash_driver *, int);
	uint8_t chip;
	uint8_t led_count;
};

static struct flash_driver *fl_drvdata;

static void turn_off_flashlight(struct flash_driver *fl_data)
{
	if (fl_data->mode == FL_MODE_OFF)
		return;

	spin_lock(&fl_data->spin_lock);

	if (fl_data->gpio_flash) {
		/*
		 * Camera needs FLASH_EN pin to be configured as
		 * ALT_A (IP_GPIO) function, but we here configure
		 * it to GPIO function to make sure that we could
		 * pull the pin low even Camera blocks the IP_GPIO.
		 * And change it back to IP_GPIO for Camere.
		 */
		nmk_config_pin(PIN_CFG(fl_data->gpio_flash, GPIO)
					| PIN_OUTPUT_LOW, false);
		gpio_direction_output(fl_data->gpio_flash, 0);
		nmk_config_pin(PIN_CFG(fl_data->gpio_flash, ALT_A)
					| PIN_OUTPUT_LOW, false);
	}
	if (fl_data->gpio_torch)
		gpio_direction_output(fl_data->gpio_torch, 0);
	fl_data->mode = FL_MODE_OFF;
	fl_data->fl_lcdev.brightness = LED_OFF;

	spin_unlock(&fl_data->spin_lock);
}

static void aat1277_write(struct flash_driver *fl_data, int fset, int mset)
{
	gpio_direction_output(fl_data->gpio_torch, 0);
	gpio_set_value(fl_data->torch_set1, !!fset);
	gpio_set_value(fl_data->torch_set2, !!mset);
	gpio_direction_output(fl_data->gpio_torch, 1);
}

static int aat1277_control(struct flash_driver *fl_data, int mode)
{
	switch (mode) {
	case FL_MODE_OFF:
		turn_off_flashlight(fl_data);
		break;

	case FL_MODE_TORCH:
	case FL_MODE_PRE_FLASH:
		aat1277_write(fl_data, 1, 1);
		break;

	case FL_MODE_FLASH:
		gpio_direction_output(fl_data->gpio_flash, 1);
		hrtimer_start(&fl_data->timer,
				ktime_set(fl_data->flash_duration / 1000,
					(fl_data->flash_duration % 1000) *
					NSEC_PER_MSEC),
				HRTIMER_MODE_REL);
		break;

	case FL_MODE_TORCH_LEVEL_1:
		aat1277_write(fl_data, 0, 0);
		break;

	case FL_MODE_TORCH_LEVEL_2:
		aat1277_write(fl_data, 0, 1);
		break;

	default:
		pr_err("unknown flashlight mode: %d\n", mode);
		return -EINVAL;
	}

	return 0;
}

static void aat3177_write(struct flash_driver *fl_data, uint8_t data)
{
	while (data--) {
		gpio_direction_output(fl_data->gpio_flash, 0);
		ndelay(50);
		gpio_direction_output(fl_data->gpio_flash, 1);
		ndelay(50);
	}
	udelay(500);
}

static int aat3177_control(struct flash_driver *fl_data, int mode)
{
	switch (mode) {
	case FL_MODE_OFF:
		turn_off_flashlight(fl_data);
		break;

	case FL_MODE_TORCH:
		aat3177_write(fl_data, 11);
		break;

	case FL_MODE_TORCH_LEVEL_1:
		aat3177_write(fl_data, 15);
		break;

	case FL_MODE_TORCH_LEVEL_2:
		aat3177_write(fl_data, 13);
		break;

	case FL_MODE_PRE_FLASH:
		aat3177_write(fl_data, 15);
		break;

	case FL_MODE_FLASH:
		aat3177_write(fl_data, 1);
		hrtimer_start(&fl_data->timer,
				ktime_set(fl_data->flash_duration / 1000,
					(fl_data->flash_duration % 1000) *
					NSEC_PER_MSEC),
				HRTIMER_MODE_REL);
		break;

	default:
		pr_err("unknown flashlight mode: %d\n", mode);
		return -EINVAL;
	}

	return 0;
}

static int aat1271_write(struct flash_driver *fl_data,
				uint8_t addr, uint8_t data)
{
	int i, value;

	for (i = 0; i < 2; i++) {
		value = i ? data : (addr + 17);
		spin_lock_irqsave(&fl_data->spin_lock, fl_data->spinlock_flags);
		while (value-- > 0) {
			gpio_direction_output(fl_data->gpio_torch, 0);
			udelay(2);
			gpio_direction_output(fl_data->gpio_torch, 1);
			udelay(2);
		}
		spin_unlock_irqrestore(&fl_data->spin_lock,
					fl_data->spinlock_flags);
		udelay(500);
	}

	return 0;
}

static int aat1271_control(struct flash_driver *fl_data, int mode)
{
	int retval = 0;

	switch (mode) {
	case FL_MODE_OFF:
		turn_off_flashlight(fl_data);
		break;

	case FL_MODE_TORCH:
		if (fl_data->led_count)
			aat1271_write(fl_data, 3, 5);
		else
			aat1271_write(fl_data, 3, 3);
		aat1271_write(fl_data, 0, 2);
		aat1271_write(fl_data, 2, 4);
		break;

	case FL_MODE_TORCH_LED_A:
		aat1271_write(fl_data, 3, 1);
		aat1271_write(fl_data, 0, 15);
		aat1271_write(fl_data, 2, 2);
		break;

	case FL_MODE_TORCH_LED_B:
		aat1271_write(fl_data, 3, 1);
		aat1271_write(fl_data, 0, 15);
		aat1271_write(fl_data, 2, 3);
		break;

	case FL_MODE_FLASH:
		if (fl_data->gpio_flash) {
			nmk_config_pin(PIN_CFG(fl_data->gpio_flash, GPIO)
					| PIN_OUTPUT_LOW, false);
			gpio_direction_output(fl_data->gpio_flash, 1);

			hrtimer_start(&fl_data->timer,
				ktime_set(fl_data->flash_duration / 1000,
					(fl_data->flash_duration % 1000) *
					NSEC_PER_MSEC),
				HRTIMER_MODE_REL);
		} else {
			retval = -EINVAL;
		}
		break;

	case FL_MODE_PRE_FLASH:
		aat1271_write(fl_data, 3, 5);
		aat1271_write(fl_data, 0, 2);
		aat1271_write(fl_data, 2, 4);
		break;

	case FL_MODE_TORCH_LEVEL_1:
		if (fl_data->led_count)
			aat1271_write(fl_data, 3, 9);
		else
			aat1271_write(fl_data, 3, 3);
		aat1271_write(fl_data, 0, 7);
		aat1271_write(fl_data, 2, 4);
		break;

	case FL_MODE_TORCH_LEVEL_2:
		if (fl_data->led_count)
			aat1271_write(fl_data, 3, 9);
		else
			aat1271_write(fl_data, 3, 3);
		aat1271_write(fl_data, 0, 1);
		aat1271_write(fl_data, 2, 4);
		break;

	default:
		pr_err("unknown flashlight mode: %d\n", mode);
		return -EINVAL;
	}

	return retval;
}

static const char *mode_desc[] = {
	"OFF", "TORCH", "FLASH", "PRE_FLASH",
	"LED_A", "LED_B", "LEVEL_1", "LEVEL_2",
};

static void flash_lcdev_brightness_set(struct led_classdev *led_cdev,
				    enum led_brightness brightness)
{
	struct flash_driver *fl_data;
	enum flashlight_mode mode;
	int ret;

	fl_data = container_of(led_cdev, struct flash_driver, fl_lcdev);

	/* (0, LED_HALF]           - Torch mode
	 * (LED_HALF, LED_FULL]    - Flash mode
	 * other brightness values - Off mode
	 */
	switch (brightness) {
	case 0:			mode = FL_MODE_OFF; break;
	case 1:			mode = FL_MODE_TORCH_LED_A; break;
	case 2:			mode = FL_MODE_TORCH_LED_B; break;
	case LED_HALF - 2:	mode = FL_MODE_TORCH_LEVEL_1; break;
	case LED_HALF - 1:	mode = FL_MODE_TORCH_LEVEL_2; break;
	case LED_HALF + 1:	mode = FL_MODE_PRE_FLASH; break;
	default:
		if (brightness > LED_HALF && brightness <= LED_FULL) {
			mode = FL_MODE_FLASH;
			brightness = LED_FULL;
		} else if (brightness > 0 && brightness <= LED_HALF) {
			mode = FL_MODE_TORCH;
			brightness = LED_HALF;
		} else {
			mode = FL_MODE_OFF;
			brightness = LED_OFF;
		}
	}

	if (fl_data->mode == mode) {
		fl_data->fl_lcdev.brightness = brightness;
		pr_debug("same brightness: %d [%s]\n",
				brightness, mode_desc[mode]);
		return;
	}

	if (fl_data->mode == FL_MODE_FLASH) {
		hrtimer_cancel(&fl_data->timer);
		turn_off_flashlight(fl_data);
	}
	ret = fl_data->chip_control(fl_data, mode);
	if (ret == 0) {
		fl_data->mode = mode;
		fl_data->fl_lcdev.brightness = brightness;
		pr_debug("current brightness: %d [%s]\n",
				brightness, mode_desc[mode]);
	}
}

static enum hrtimer_restart flash_hrtimer_func(struct hrtimer *timer)
{
	struct flash_driver *fl_data;

	fl_data = container_of(timer, struct flash_driver, timer);
	turn_off_flashlight(fl_data);

	return HRTIMER_NORESTART;
}

#ifdef CONFIG_HAS_EARLYSUSPEND
static void flash_early_suspend(struct early_suspend *handler)
{
	struct flash_driver *fl_data;

	fl_data = container_of(handler, struct flash_driver, early_suspend);
	if (fl_data && fl_data->mode) {
		if (fl_data->mode == FL_MODE_FLASH)
			hrtimer_cancel(&fl_data->timer);
		turn_off_flashlight(fl_data);
	}
}

static void flash_late_resume(struct early_suspend *handler)
{
}
#endif

static int flash_free_gpio(struct flash_driver *fl_data)
{
	if (fl_data->gpio_torch) {
		gpio_free(fl_data->gpio_torch);
		fl_data->gpio_torch = 0;
	}

	if (fl_data->gpio_flash) {
		gpio_free(fl_data->gpio_flash);
		fl_data->gpio_flash = 0;
	}

	if (fl_data->torch_set1) {
		gpio_free(fl_data->torch_set1);
		fl_data->torch_set1 = 0;
	}

	if (fl_data->torch_set2) {
		gpio_free(fl_data->torch_set2);
		fl_data->torch_set2 = 0;
	}

	return 0;
}

static int flash_setup_gpio(struct flashlight_platform_data *pdata,
			struct flash_driver *fl_data)
{
	int ret;

#define GPIO_FN(gpio, label, gpio_set) do {	\
	if (gpio) {	\
		ret = gpio_request(gpio, label);	\
		if (ret)	\
			goto error;	\
		gpio_set = gpio;	\
	}	\
} while (0)

	if (pdata->gpio_init)
		pdata->gpio_init();

	GPIO_FN(pdata->torch, "flashlight torch", fl_data->gpio_torch);
	GPIO_FN(pdata->flash, "flashlight flash", fl_data->gpio_flash);
	GPIO_FN(pdata->torch_set1, "flashlight led 1", fl_data->torch_set1);
	GPIO_FN(pdata->torch_set2, "flashlight led 2", fl_data->torch_set2);

	if (fl_data->chip == AAT1271) {
		if (!fl_data->gpio_torch)
			goto error;
	} else if (fl_data->chip == AAT3177) {
		if (!fl_data->gpio_flash)
			goto error;
	} else if (fl_data->chip == AAT1277) {
		if (!(fl_data->gpio_torch & fl_data->gpio_flash &
		      fl_data->torch_set1 & fl_data->torch_set2))
			goto error;
	}

	if (pdata->flash_duration_ms)
		fl_data->flash_duration = pdata->flash_duration_ms;
	else /* load default value */
		fl_data->flash_duration = 600;
	return 0;
error:
	flash_free_gpio(fl_data);
	return ret;
}

static int flash_probe(struct platform_device *pdev)
{
	struct flashlight_platform_data *pdata = pdev->dev.platform_data;
	struct flash_driver *fl_data;
	int err = 0;

	fl_data = kzalloc(sizeof(struct flash_driver), GFP_KERNEL);
	if (!fl_data) {
		pr_err("kzalloc fail !!!\n");
		return -ENOMEM;
	}

	if (pdata->chip_model == AAT1271)
		fl_data->chip_control = aat1271_control;
	else if (pdata->chip_model == AAT3177)
		fl_data->chip_control = aat3177_control;
	else if (pdata->chip_model == AAT1277)
		fl_data->chip_control = aat1277_control;
	else {
		pr_err("unknow flashlight chipset\n");
		err = -ENXIO;
		goto device_error;
	}
	fl_data->chip = pdata->chip_model;

	err = flash_setup_gpio(pdata, fl_data);
	if (err < 0) {
		pr_err("setup GPIO fail !!!\n");
		goto setup_gpio_error;
	}

	fl_data->fl_lcdev.name = pdev->name;
	fl_data->fl_lcdev.brightness_set = flash_lcdev_brightness_set;
	fl_data->fl_lcdev.brightness = 0;
	err = led_classdev_register(&pdev->dev, &fl_data->fl_lcdev);
	if (err < 0) {
		pr_err("failed on led_classdev_register\n");
		goto to_free_gpio;
	}

#ifdef CONFIG_HAS_EARLYSUSPEND
	fl_data->early_suspend.suspend = flash_early_suspend;
	fl_data->early_suspend.resume = flash_late_resume;
	register_early_suspend(&fl_data->early_suspend);
#endif

	fl_data->led_count = pdata->led_count;
	spin_lock_init(&fl_data->spin_lock);
	hrtimer_init(&fl_data->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	fl_data->timer.function = flash_hrtimer_func;

	fl_drvdata = fl_data;
	pr_info("Flashlight driver is ready\n");

	return 0;

to_free_gpio:
	flash_free_gpio(fl_data);
setup_gpio_error:
device_error:
	kfree(fl_data);
	pr_err("The Flashlight driver is Failure\n");
	return err;
}

static int flash_remove(struct platform_device *pdev)
{
	turn_off_flashlight(fl_drvdata);
#ifdef CONFIG_HAS_EARLYSUSPEND
	unregister_early_suspend(&fl_drvdata->early_suspend);
#endif
	led_classdev_unregister(&fl_drvdata->fl_lcdev);
	flash_free_gpio(fl_drvdata);

	kfree(fl_drvdata);
	fl_drvdata = NULL;

	return 0;
}

static struct platform_driver flash_platform_driver = {
	.probe		= flash_probe,
	.remove		= flash_remove,
	.driver		= {
		.name		= FLASHLIGHT_NAME,
		.owner		= THIS_MODULE,
	},
};

static int __init flash_init(void)
{
	return platform_driver_register(&flash_platform_driver);
}

static void __exit flash_exit(void)
{
	platform_driver_unregister(&flash_platform_driver);
}

module_init(flash_init);
module_exit(flash_exit);

MODULE_DESCRIPTION("flash light driver");
MODULE_LICENSE("GPL");
