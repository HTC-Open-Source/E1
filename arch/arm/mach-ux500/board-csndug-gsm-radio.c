/*
 * Copyright (C) 2009 Google, Inc.
 * Copyright (C) 2009 HTC Corporation.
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

#include <linux/miscdevice.h>
#include <linux/platform_device.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <asm/mach-types.h>
#include <linux/io.h>
#include <linux/regulator/consumer.h>
#include <linux/tty.h>
#include "board-csndug.h"

extern void  config_gsm_radio_table(int on);


#define MODULE_NAME "[GSM_RADIO]" 

struct class *gsm_class;
static struct miscdevice gsm_radio_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "htc-gsm_radio",
};

struct regulator	*regulator_v_rfsw_2v8;


u8 radio_state = 0;
u8 modem_fatal = 0;
unsigned int radio_online_log_flag = 0;
int fatal_irq_ret = -1;
unsigned int fatal_irq;

void radio_online_log(void);

static int oldStatus=-1, newStatus=-1;

static struct work_struct send_uevt_wq;
static struct workqueue_struct *workqueue;

struct htc_simhotswap_info {
	struct kobject simhotswap_kobj;
	struct delayed_work hotswap_work;
	struct workqueue_struct *hotswap_wq;
	struct mutex lock;
};

static struct htc_simhotswap_info htc_hotswap_info;
static struct kset *htc_hotswap_kset;

static void htc_simhotswap_kobject_release(struct kobject *kobj)
{
	printk(KERN_ERR "htc_hotswap_kobject_release.\n");
	return;
}

static struct kobj_type htc_hotswap_ktype = {
	.release = htc_simhotswap_kobject_release,
};
static void send_uevent_work(struct work_struct *work)
{
	printk(KERN_INFO MODULE_NAME "%s+\n",__func__);

	if (gpio_get_value(CSNDUG_GPIO_XMM_AP_FATAL)) {
		msleep(10);
		if (gpio_get_value(CSNDUG_GPIO_XMM_AP_FATAL)) {
			msleep(10);
			if (gpio_get_value(CSNDUG_GPIO_XMM_AP_FATAL)) {
				modem_fatal = 1;
				disable_irq_nosync(fatal_irq);
				
				
				printk(KERN_INFO MODULE_NAME "%s send uevent\n",__func__);
				kobject_uevent(&gsm_radio_misc.this_device->kobj, KOBJ_CHANGE);
			}
		}
	}
}

static irqreturn_t imc_fatal_isr(int irq, void *dev)
{
	if (radio_state)
		queue_work(workqueue, &send_uevt_wq);

	return IRQ_HANDLED;
}

void radio_on(void)
{
	u16 retries = 0;
	int ret = 0;

	printk(KERN_INFO MODULE_NAME "radio_on+\n");

	ret = regulator_enable(regulator_v_rfsw_2v8);
	if(ret<0)
		printk(KERN_WARNING MODULE_NAME "Vaux1 Regulator enable fail!\n");

	radio_online_log();

	gpio_set_value(CSNDUG_GPIO_XMM_RESET, 0);
	gpio_set_value(CSNDUG_GPIO_XMM_PWR_EN, 1);

	msleep(27);

	gpio_set_value(CSNDUG_GPIO_XMM_RESET, 1);

    config_gsm_radio_table(1);

#ifdef CONFIG_IMC_UART_HANDSHAKE
    while(!gpio_get_value(CSNDUG_GPIO_XMM_AP_STATUS)){
		if (retries>=3000){
			printk(KERN_INFO MODULE_NAME "%s wait for BB_STATUS + timeout -30s\n",__FUNCTION__);
			return;
		}

		
		if (retries>350 && retries<353){
			gpio_set_value(CSNDUG_GPIO_XMM_RESET, 0);
			msleep(60);
			gpio_set_value(CSNDUG_GPIO_XMM_RESET, 1);
		}

		msleep(10);
		retries++;

		if (!(retries%100))
			printk(KERN_INFO MODULE_NAME "%s wait reset %d\n",__FUNCTION__, retries/100);
	}
	printk(KERN_INFO MODULE_NAME "BB_STATUS +\n");
#endif

	radio_state = 1;

	fatal_irq = gpio_to_irq(CSNDUG_GPIO_XMM_AP_FATAL);

	fatal_irq_ret = request_irq(fatal_irq, imc_fatal_isr, IRQF_TRIGGER_RISING, "imc_fatal", gsm_radio_misc.this_device);
	if (fatal_irq_ret<0)
		printk(KERN_INFO MODULE_NAME "devices request XMM_AP_FATAL irq failed!, err= %d", fatal_irq_ret);
	else
		irq_set_irq_wake(fatal_irq, 1);

	modem_fatal = 0;

	printk(KERN_INFO MODULE_NAME "radio_on-\n");

}

void radio_off(void)
{
	int ret = 0;

	printk(KERN_INFO MODULE_NAME "radio_off+\n");

	if (!fatal_irq_ret) {
		irq_set_irq_wake(fatal_irq, 0);
		free_irq(fatal_irq, gsm_radio_misc.this_device);
		fatal_irq_ret = -1;
	}

	gpio_set_value(CSNDUG_GPIO_XMM_PWR_EN, 0);
	gpio_set_value(CSNDUG_GPIO_XMM_RESET, 0);

	config_gsm_radio_table(0);

	gpio_set_value(CSNDUG_GPIO_AP_XMM_WAKE, 0);
	gpio_set_value(CSNDUG_GPIO_AP_XMM_STATUS, 0);
	gpio_set_value(CSNDUG_GPIO_AP_XMM_FATAL, 0);

	radio_state = 0;

	ret = regulator_disable(regulator_v_rfsw_2v8);
	if (ret<0)
		printk(KERN_WARNING MODULE_NAME "Vaux1 Regulator disable fail!\n");
	
	printk(KERN_INFO MODULE_NAME "radio_off-\n");
}

void radio_online_log(void)
{
	printk(KERN_INFO MODULE_NAME "radio_online_log_flag = %x\n", radio_online_log_flag);

	if (radio_online_log_flag)
		gpio_set_value(CSNDUG_GPIO_XMM_USB_SEL, 1);
}

static ssize_t htc_gsm_sim_status_show(struct device *dev, struct device_attribute *attr, char *buf)
{
        int ret = -EINVAL;
        int simStatus = 0 ;
        simStatus = gpio_get_value(CSNDUG_GPIO_GSM_SIM_DETECT);
        ret = sprintf(buf, "%d", simStatus);

        return ret;
}

static ssize_t htc_gsm_radio_show(struct device *dev, struct device_attribute *attr, char *buf)
{
        int ret = -EINVAL;
        ret = sprintf(buf, "%d", radio_state);

        return ret;
}

static ssize_t htc_gsm_radio_store(struct device *dev, struct device_attribute *attr, const char *buf, size_t size)
{
	int i;
	i = simple_strtoul(buf, NULL, 10);
	printk(KERN_INFO MODULE_NAME "%s input = %d\n",__func__, i);
	if (i == 1){
		radio_on();
	}
	else if (i == 0) {
		radio_off();
	}
	else if (i == 2) {
		printk("[GSM_RADIO] receive aT command!\n");
		printk("[GSM_RADIO] XMM status: %d\n", gpio_get_value(CSNDUG_GPIO_XMM_AP_STATUS));
		printk("[GSM_RADIO] AP status: %d\n", gpio_get_value(CSNDUG_GPIO_AP_XMM_STATUS));
		printk("[GSM_RADIO] XMM wakeup: %d\n", gpio_get_value(CSNDUG_GPIO_XMM_AP_WAKE));
		printk("[GSM_RADIO] AP wakeup: %d\n", gpio_get_value(CSNDUG_GPIO_AP_XMM_WAKE));

		gpio_set_value(CSNDUG_GPIO_AP_XMM_FATAL, 1);
	}

	return size;
}

static void hotswap_work_func(struct work_struct *work)
{
	int status;
	char message[20] = "SIMHOTSWAP=";
	char *envp[] = { message, NULL };

	printk(KERN_WARNING MODULE_NAME "SIM_DETECT To buffering get SIM_Detect 500ms\n");

	mutex_lock(&htc_hotswap_info.lock);
	status = gpio_get_value(CSNDUG_GPIO_GSM_SIM_DETECT);
	if (status) {
		strncat(message, "REMOVE", 6);
		printk(KERN_WARNING MODULE_NAME "SIM_DETECT REMOVE\n");
		newStatus=status;
	} else {
		strncat(message, "INSERT", 6);
		printk(KERN_WARNING MODULE_NAME "SIM_DETECT INSERT\n");
		newStatus=status;
	}
	pr_info("SIM_STATUS = %d oldStatus=%d --> newStatus=%d\n", status,oldStatus,newStatus);

	if(oldStatus!=newStatus){
		kobject_uevent_env(&htc_hotswap_info.simhotswap_kobj, KOBJ_CHANGE, envp);
		printk(KERN_WARNING MODULE_NAME "SIM_DETECT %s\n",status==1?"REMOVE":"INSERT");
		oldStatus=newStatus;
	}
	else{
		printk(KERN_WARNING MODULE_NAME "SIM_DETECT DONOT SEND UEVENT SIM_SWAP\n");
	}
	mutex_unlock(&htc_hotswap_info.lock);

	return;
}

static irqreturn_t sim_detect_irq(int irq, void *dev_id)
{
	schedule_delayed_work(&htc_hotswap_info.hotswap_work, msecs_to_jiffies(500));

	return IRQ_HANDLED;
}


static DEVICE_ATTR(set_radio, S_IRUGO | S_IWUSR, htc_gsm_radio_show, htc_gsm_radio_store);
static DEVICE_ATTR(sim_status, S_IRUGO, htc_gsm_sim_status_show, NULL);

static int __init imc_set_log(char *line)
{
	if (!strcmp("1", line))
		radio_online_log_flag = 1;
	return 1;
}

__setup("imc_online_log=", imc_set_log);

static int __init gsm_radio_init(void) {
	int ret = 0;
	unsigned int simdetect_irq;
	
	printk(KERN_INFO MODULE_NAME "gsm_radio_init()\n");

	radio_online_log();

	ret = misc_register(&gsm_radio_misc);
	if (ret < 0) {
		printk(KERN_WARNING MODULE_NAME "failed to register misc device!\n");
		goto err_misc_register;
	}

	gsm_class = class_create(THIS_MODULE, "gsm_radio");
	if (IS_ERR(gsm_class)) {
		ret = PTR_ERR(gsm_class);
		gsm_class = NULL;
		printk(KERN_WARNING MODULE_NAME "class_create failed!\n");
		goto err_class_create;
	}

	gsm_radio_misc.this_device = device_create(gsm_class, NULL, 0 , NULL, "pwr_ctl");
	if (IS_ERR(gsm_radio_misc.this_device)) {
		ret = PTR_ERR(gsm_radio_misc.this_device);
		gsm_radio_misc.this_device = NULL;
		printk(KERN_WARNING MODULE_NAME "device_create failed!\n");
		goto err_device_create;
	}

	ret = device_create_file(gsm_radio_misc.this_device, &dev_attr_set_radio);
	if (ret < 0) {
		printk(KERN_WARNING MODULE_NAME "devices_create_file failed!\n");
		goto err_device_create_file;
	}

	ret = device_create_file(gsm_radio_misc.this_device, &dev_attr_sim_status);
	if (ret < 0) {
		printk(KERN_WARNING MODULE_NAME "devices_create_file failed!\n");
		goto err_device_create_file;
	}

	regulator_v_rfsw_2v8 = regulator_get(gsm_radio_misc.this_device,"vaux2v8");
	if (IS_ERR(regulator_v_rfsw_2v8)) {
		printk(KERN_WARNING MODULE_NAME "could not get RF regulator\n");
		goto err_device_create_file;
	}

	ret = regulator_enable(regulator_v_rfsw_2v8);
	if(ret<0)
		printk(KERN_WARNING MODULE_NAME "Vaux1 Regulator enable fail as init!\n");
	else
		printk(KERN_INFO MODULE_NAME "Vaux1 Regulator is %d as init.!\n", regulator_is_enabled(regulator_v_rfsw_2v8));

	radio_off();

	workqueue = create_singlethread_workqueue("modem_fatal_workqueue");
	if (!workqueue) {
		pr_err("cannot create workqueue\n");
		goto err_device_create_file;
	}

	INIT_WORK(&send_uevt_wq, send_uevent_work);

	
	mutex_init(&htc_hotswap_info.lock);

	INIT_DELAYED_WORK(&htc_hotswap_info.hotswap_work, hotswap_work_func);
	htc_hotswap_info.hotswap_wq = create_singlethread_workqueue("htc_simhotswap");

	htc_hotswap_kset = kset_create_and_add("event", NULL,
			kobject_get(&gsm_radio_misc.this_device->kobj));
	if (!htc_hotswap_kset) {
		ret = -ENOMEM;
		goto err_device_create_file;
	}

	htc_hotswap_info.simhotswap_kobj.kset = htc_hotswap_kset;

	ret = kobject_init_and_add(&htc_hotswap_info.simhotswap_kobj,
			&htc_hotswap_ktype, NULL, "simhotswap");
	if (ret) {
		kobject_put(&htc_hotswap_info.simhotswap_kobj);
		goto err_device_create_file;
	}
	oldStatus = gpio_get_value(CSNDUG_GPIO_GSM_SIM_DETECT);
	printk(KERN_WARNING MODULE_NAME "htc_simhotswap_probe(): finish SIM init status=%d\n",oldStatus);

	simdetect_irq = gpio_to_irq(CSNDUG_GPIO_GSM_SIM_DETECT);
	ret = request_irq(simdetect_irq,
			sim_detect_irq,
			IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
			"sim_detect", NULL);
	if (ret) {
		printk(KERN_WARNING MODULE_NAME "%s:Failed to request irq, ret=%d\n", __func__, ret);
		goto err_device_create_file;
	}

	irq_set_irq_wake(simdetect_irq, 1);

	return 0;

err_device_create_file:
	device_destroy(gsm_class, 0);
err_device_create:
	class_destroy(gsm_class);
err_class_create:
	misc_deregister(&gsm_radio_misc);
err_misc_register:
	return ret;
}

static void __exit gsm_radio_exit(void) {
	int ret;

	device_remove_file(gsm_radio_misc.this_device, &dev_attr_set_radio);
	device_destroy(gsm_class, 0);
	class_destroy(gsm_class);

	ret = misc_deregister(&gsm_radio_misc);
	if (ret < 0)
		printk(KERN_ERR MODULE_NAME"failed to unregister misc device!\n");

	if (regulator_v_rfsw_2v8)
		regulator_put(regulator_v_rfsw_2v8);
}

late_initcall(gsm_radio_init);
module_exit(gsm_radio_exit);

MODULE_AUTHOR("Terry Huang <terry.cr_huang@htc.com>");
MODULE_DESCRIPTION("HTC GSM RADIO driver");
MODULE_LICENSE("GPL");

