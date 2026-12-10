/*
 * Copyright (C) ST-Ericsson SA 2011
 *
 * Author: BIBEK BASU <bibek.basu@stericsson.com>
 *
 * License terms: GNU General Public License (GPL) version 2
 */

#include <linux/kernel.h>
#include <linux/types.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/err.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/hrtimer.h>
#include <linux/workqueue.h>
#include <linux/uaccess.h>
#include <linux/modem/modem_client.h>
#include <mach/sim_detect.h>
#include <linux/regulator/consumer.h>
#include <mach/shrm_sim_client.h>

#define TIMER_DELAY	10
#define SIM_DEBOUNCE	500

struct sim_detect{
	struct work_struct	timer_expired;
	struct device	*dev;
	struct modem *modem;
	struct hrtimer timer;
	struct mutex lock;
	int voltage;
	
	int detect_pin_value;
	
	struct regulator *vinvsim_regulator;
	bool regulator_enabled;
	
	struct workqueue_struct *wq_sim_uevt;
	
	struct delayed_work send_sim_uevt_work;
	
	
};

static u8 wr_sim_msgto_shrm[10];

#if 1
static ssize_t show_detect_pin_status(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	struct sim_detect *data = dev_get_drvdata(dev);
	int ret, len;

	ret = mutex_lock_interruptible(&data->lock);
	if (ret < 0)
		return ret;

	len = sprintf(buf, "%i\n", data->detect_pin_value);

	mutex_unlock(&data->lock);

	return len;
}
#endif

static ssize_t show_voltage(struct device *dev,
			    struct device_attribute *attr, char *buf)
{
	struct sim_detect *data = dev_get_drvdata(dev);
	int ret, len;

	ret = mutex_lock_interruptible(&data->lock);
	if (ret < 0)
		return ret;

	len = sprintf(buf, "%i\n", data->voltage);

	mutex_unlock(&data->lock);

	return len;
}

static ssize_t write_voltage(struct device *dev, struct device_attribute *attr,
			     const char *buf, size_t count)
{
	struct sim_detect *sim_detect = dev_get_drvdata(dev);
	long val;
	int ret;

	
	if (strict_strtol(buf, 0, &val) != 0) {
		sim_dev_err(dev, "Invalid voltage class configured.\n");
		return -EINVAL;
	}

	switch (val) {
	case -1:
	case 0:
	case 1800000:
	case 3000000:
		break;
	default:
		sim_dev_err(dev, "Invalid voltage class configured.\n");
		return -EINVAL;
	}

	
	ret = mutex_lock_interruptible(&sim_detect->lock);
	if (ret < 0)
		return ret;

	
	sim_detect->voltage = val;

	
	switch (sim_detect->voltage) {
	case 0:
		
	case 3000000:
		
		if (!sim_detect->regulator_enabled) {
			ret = regulator_enable(sim_detect->vinvsim_regulator);
			if (ret) {
				sim_dev_err(dev, "Failed to enable regulator.\n");
				goto out_unlock;
			}
			sim_detect->regulator_enabled = true;
		}
		break;
	case 1800000:
	case -1:
		
		if (sim_detect->regulator_enabled) {
			regulator_disable(sim_detect->vinvsim_regulator);
			sim_detect->regulator_enabled = false;
		}
	}

out_unlock:
	
	mutex_unlock(&sim_detect->lock);

	return count;
}

#if 0 
static DEVICE_ATTR(voltage, S_IWUSR | S_IRUGO, show_voltage, write_voltage);
#endif 

#if 1
static DEVICE_ATTR(pin, S_IRUGO, show_detect_pin_status, NULL);
#endif

static struct attribute *sim_attributes[] = {
#if 0 
	&dev_attr_voltage.attr,
#endif 
#if 1
	&dev_attr_pin.attr,
#endif
	NULL
};

static const struct attribute_group sim_attr_group = {
	.attrs	= sim_attributes,
};

static void inform_modem_release(struct work_struct *work)
{
	struct sim_detect *sim_detect =
		container_of(work, struct sim_detect, timer_expired);

	
	modem_release(sim_detect->modem);
}

static enum hrtimer_restart timer_callback(struct hrtimer *timer)
{
	struct sim_detect *sim_detect =
		container_of(timer, struct sim_detect, timer);

	schedule_work(&sim_detect->timer_expired);
	return HRTIMER_NORESTART;
}

static void send_sim_uevt(struct work_struct *work)
{
	struct sim_detect *sim_detect =
		container_of(work, struct sim_detect, send_sim_uevt_work);
	char *envp_sim_insert[] = { "SIM_PLUG_IN", NULL };
	char *envp_sim_remove[] = { "SIM_PLUG_OUT", NULL };
	int value = gpio_get_value(GPIO_SIM1_DETECT_INT);
	
#ifdef CONFIG_MACH_DUMMY
	int switch_value = gpio_get_value(GPIO_SIM_SWITCH);

	if (switch_value==1) {
		sim_dev_info(sim_detect->dev, "%s : GSM modem connect to CDMA slot. Ignore this event. \n", __func__);
		return;
	}
#endif
	

	
	sim_dev_info(sim_detect->dev, "%s : %d = new value. %d = old value.\n", __func__, value, sim_detect->detect_pin_value);

	if (sim_detect->detect_pin_value != value) {
		sim_detect->detect_pin_value = value;
	} else {
		return;
	}
	

	if (value == 1) {
		
		
		
		wr_sim_msgto_shrm[1] = L2_SIM_REMOVED;
		send_shrm_sim_msg((void *)wr_sim_msgto_shrm, 2);
		
		
		kobject_uevent_env(&sim_detect->dev->kobj, KOBJ_CHANGE, envp_sim_remove);
	} else {
		
		
		
		
		kobject_uevent_env(&sim_detect->dev->kobj, KOBJ_CHANGE, envp_sim_insert);
	}
}

static irqreturn_t sim_activity_irq(int irq, void *dev)
{
	struct sim_detect *sim_detect = dev;
	
	int ret;
	

	
	
	
	

	
	
	ret = queue_delayed_work(sim_detect->wq_sim_uevt, &sim_detect->send_sim_uevt_work, msecs_to_jiffies(SIM_DEBOUNCE));
	sim_dev_info(sim_detect->dev, "%s : %d = ret.\n", __func__, ret);
	
	

	
	
	
	return IRQ_HANDLED;
}

#ifdef CONFIG_PM
int sim_detect_suspend(struct device *dev)
{
	struct platform_device *pdev = to_platform_device(dev);
	struct sim_detect *sim_detect = platform_get_drvdata(pdev);

	sim_dev_dbg(&pdev->dev, "%s called...\n", __func__);
	
	if (modem_get_usage(sim_detect->modem)
			|| work_pending(&sim_detect->timer_expired))
		return -EBUSY;
	else
		return 0;
}

static const struct dev_pm_ops sim_detect_dev_pm_ops = {
	.suspend = sim_detect_suspend,
};
#endif


static int __devinit sim_detect_probe(struct platform_device *pdev)
{
	struct sim_detect_platform_data *plat = dev_get_platdata(&pdev->dev);
	struct sim_detect *sim_detect;
	int ret;

	sim_detect = kzalloc(sizeof(struct sim_detect), GFP_KERNEL);
	if (sim_detect == NULL) {
		sim_dev_err(&pdev->dev, "failed to allocate memory\n");
		return -ENOMEM;
	}

	
	mutex_init(&sim_detect->lock);
	sim_detect->voltage = 0;
	
	sim_detect->detect_pin_value = gpio_get_value(GPIO_SIM1_DETECT_INT);
	

	
	wr_sim_msgto_shrm[0] = L2_SIM_STATUS;
	

	sim_detect->dev = &pdev->dev;
	INIT_WORK(&sim_detect->timer_expired, inform_modem_release);
	hrtimer_init(&sim_detect->timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	sim_detect->timer.function = timer_callback;

	
	
	INIT_DELAYED_WORK(&sim_detect->send_sim_uevt_work, send_sim_uevt);
	

	sim_detect->wq_sim_uevt = create_singlethread_workqueue("u8500_sim_uevent");
	if (sim_detect->wq_sim_uevt == NULL) {
		sim_dev_err(&pdev->dev, "failed to create SIM workqueue\n");
		goto out_free;
	}
	

	sim_detect->modem = modem_get(sim_detect->dev, "u8500-shrm-modem");
	if (IS_ERR(sim_detect->modem)) {
		ret = PTR_ERR(sim_detect->modem);
		sim_dev_err(sim_detect->dev, "Could not retrieve the modem\n");
		
		goto out_free_workqueue;
		
	}

	
	platform_set_drvdata(pdev, sim_detect);

	
	ret = request_threaded_irq(plat->irq_num,
		       NULL, sim_activity_irq,
		       IRQF_TRIGGER_FALLING |
		       IRQF_TRIGGER_RISING |
		       IRQF_NO_SUSPEND,
		       "sim activity", sim_detect);
	if (ret < 0)
		goto out_put_modem;

	
	enable_irq_wake(plat->irq_num);
	

	
	sim_detect->regulator_enabled = false;
	sim_detect->vinvsim_regulator = regulator_get(sim_detect->dev,
							 "vinvsim");
#if 0
	if (!IS_ERR(sim_detect->vinvsim_regulator)) {
#endif
		
		ret = sysfs_create_group(&pdev->dev.kobj, &sim_attr_group);
		if (ret != 0) {
			dev_err(&pdev->dev,
			"Failed to create attribute group: %d\n", ret);
			goto out_free_regulator;
		}
#if 0
	}
#endif
	return 0;

out_free_regulator:
	regulator_put(sim_detect->vinvsim_regulator);
out_free_irq:
	free_irq(plat->irq_num, sim_detect);
out_put_modem:
	modem_put(sim_detect->modem);
	platform_set_drvdata(pdev, NULL);
out_free_workqueue:
	destroy_workqueue(sim_detect->wq_sim_uevt);
out_free:
	kfree(sim_detect);
	return ret;
}

static int __devexit sim_detect_remove(struct platform_device *pdev)
{
	struct sim_detect *sim_detect = platform_get_drvdata(pdev);

	sysfs_remove_group(&pdev->dev.kobj, &sim_attr_group);
	regulator_put(sim_detect->vinvsim_regulator);
	modem_put(sim_detect->modem);
	platform_set_drvdata(pdev, NULL);
	
	destroy_workqueue(sim_detect->wq_sim_uevt);
	
	kfree(sim_detect);
	return 0;
}

static struct platform_driver sim_detect_driver = {
	.driver = {
		.name = "sim-detect",
		.owner = THIS_MODULE,
#ifdef CONFIG_PM
		.pm = &sim_detect_dev_pm_ops,
#endif
	},
	.probe = sim_detect_probe,
	.remove = __devexit_p(sim_detect_remove),
};

static int __init sim_detect_init(void)
{
	return platform_driver_register(&sim_detect_driver);
}
module_init(sim_detect_init);

static void __exit sim_detect_exit(void)
{
	platform_driver_unregister(&sim_detect_driver);
}
module_exit(sim_detect_exit);

MODULE_AUTHOR("BIBEK BASU <bibek.basu@stericsson.com>");
MODULE_DESCRIPTION("Detects SIM Hot Swap and wakes modem");
MODULE_ALIAS("platform:sim-detect");
MODULE_LICENSE("GPL v2");
