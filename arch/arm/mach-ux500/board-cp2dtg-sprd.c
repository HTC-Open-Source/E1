#include <linux/resource.h>
#include <linux/platform_device.h>
#include <linux/miscdevice.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/err.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/usb.h>
#include <linux/wakelock.h>
#include <asm/mach-types.h>
#include <asm/mach/arch.h>
#include <plat/pincfg.h>
#include <plat/gpio-nomadik.h>
#include <linux/mfd/abx500/ab8500-gpio.h>
#include <mach/hardware.h>
#include <mach/suspend.h>
#include <mach/board_htc.h>

#include <mach/gpio.h>
#include "pins-db8500.h"
#include "pins.h"
#include "board-pins-sleep-force.h"

#define SPRD_LOG_TAG "[MDM_SPRD]"

#define SPRD_ERR(fmt, args...) \
	printk(KERN_ERR SPRD_LOG_TAG fmt, ## args)
#define SPRD_WARN(fmt, args...) \
	printk(KERN_WARNING SPRD_LOG_TAG fmt, ## args)
#define SPRD_INFO(fmt, args...) \
	printk(KERN_INFO SPRD_LOG_TAG fmt, ## args)

#define SPRD_SIM_DETECT 1

#define CP2_AP_RTS           74
#define CP2_AP_RDY           67
#define CP2_AP_RESEND        31
#define CP2_MDM_RTS          66
#define CP2_MDM_RDY          65
#define CP2_MDM_RESEND       32
#define CP2_SPI_CLK          141
#define CP2_SPI_MISO         139
#define CP2_SPI_MOSI         140
#define CP2_SPI_CS           142
#define CP2_UART_CTS         31
#define CP2_UART_RTS         32
#define CP2_UART_RX          29
#define CP2_UART_TX          30
#define CP2_SD_D0            222
#define CP2_SD_D1            223
#define CP2_SD_D2            224
#define CP2_SD_D3            225
#define CP2_SD_CMD           221
#define CP2_SD_CLK           219
#define CP2_MDM_NBOOT        84
#define CP2_AP_TO_MDM1       64
#define CP2_AP_TO_MDM2       72
#define CP2_MDM_TO_AP1       73
#define CP2_MDM_TO_AP2       71
#define CP2_MDM_ALIVE        70
#define CP2_BB_VDD_EN        83
#define CP2_SIM_DETECT       209

#define SPRD_IRQ_TYPE	(IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING)

#define SPRD_STATUS_IDLE 		0x00
#define SPRD_STATUS_POWER_SET		0x01

#define SPRD_MODEM_POWER_OFF_TIME_OUT 6000
#define SPRD_MODEM_POWER_ON_TIME_OUT 10000

#define SPRD_MODEM_POWER_OFF     0
#define SPRD_MODEM_POWER_ON      1
#define SPRD_MODEM_POWER_OFF_ONGOING     2
#define SPRD_MODEM_POWER_ON_ONGOING      3

static int set_modem_power(int value);
#ifdef CONFIG_SDIO_TTY_SP8803COM
extern void modem_detect(bool,unsigned int);
#endif

static struct sprd_notify_info {
	struct kobject *sprd_notify_kobj;
	unsigned int modem_alive_irq;
	unsigned int modem_to_ap_irq;
	unsigned int sim_detect_irq;
	unsigned char cpoff;
	unsigned int power_status;
	unsigned int  state;
	wait_queue_head_t wait_power_off_wq;
	wait_queue_head_t wait_power_on_wq;
	struct workqueue_struct *sprd_notify_wq;
} sprd_notify_info;

static pin_cfg_t sprd_pin_init[] = {
	/*spi handshaking*/
	GPIO74_GPIO  | PIN_OUTPUT_LOW,
	GPIO67_GPIO  | PIN_OUTPUT_HIGH,
	GPIO31_GPIO  | PIN_OUTPUT_LOW,
	GPIO66_GPIO  | PIN_INPUT_PULLUP,
	GPIO65_GPIO  | PIN_INPUT_PULLUP,
	GPIO32_GPIO  | PIN_INPUT_PULLDOWN,
	/*spi pin */
	GPIO139_SSP1_RXD,
	GPIO140_SSP1_TXD,
	GPIO141_SSP1_CLK,
	GPIO142_SSP1_FRM,
	/*uart pin */
	GPIO29_U2_RXD | PIN_INPUT_PULLUP,
	GPIO30_U2_TXD,
	//GPIO31_U2_CTSn,
	//GPIO32_U2_RTSn,
	/* sdio pin */
	GPIO219_MC3_CLK| PIN_INPUT_PULLUP,
	GPIO220_GPIO 	| PIN_OUTPUT_LOW,
	GPIO221_MC3_CMD| PIN_INPUT_PULLUP,
	GPIO222_MC3_DAT0| PIN_INPUT_PULLUP,
	GPIO223_MC3_DAT1| PIN_INPUT_PULLUP,
	GPIO224_MC3_DAT2| PIN_INPUT_PULLUP,
	GPIO225_MC3_DAT3| PIN_INPUT_PULLUP,
	/*power and mode pin*/

	GPIO84_GPIO | PIN_OUTPUT_HIGH,
	GPIO64_GPIO | PIN_OUTPUT_HIGH,
	GPIO72_GPIO | PIN_OUTPUT_HIGH,
	GPIO73_GPIO | PIN_INPUT_PULLDOWN,
	GPIO70_GPIO | PIN_INPUT_PULLDOWN,
	GPIO71_GPIO | PIN_INPUT_NOPULL,
	GPIO81_GPIO | PIN_INPUT_NOPULL,
	GPIO153_GPIO | PIN_OUTPUT_LOW, /* BOOST_3V5_MODE, HW need to set this O(L) all the time */

#ifdef SPRD_SIM_DETECT
	/* SIM detection pin */
	GPIO209_GPIO | PIN_INPUT_PULLUP,
#endif
};

static pin_cfg_t sprd_pin_input_set[] = {
	/*spi handshaking*/
	GPIO74_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO67_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO31_GPIO  | PIN_INPUT_PULLDOWN,

	/*uart pin */
	GPIO29_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO30_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO31_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO32_GPIO  | PIN_INPUT_PULLDOWN,

	/*power and mode pin*/
	GPIO84_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO64_GPIO  | PIN_INPUT_PULLDOWN,
	GPIO72_GPIO  | PIN_INPUT_PULLDOWN,
};

static pin_cfg_t sprd_suspend_pin_cfg[] = {
	/* uart pin */
	GPIO29_GPIO | PIN_INPUT_PULLUP,
	GPIO30_GPIO | PIN_OUTPUT_HIGH,
	//GPIO31_GPIO | PIN_INPUT_PULLUP,
	//GPIO32_GPIO | PIN_OUTPUT_HIGH,
};

static pin_cfg_t sprd_resume_pin_cfg[] = {
	/*uart pin */
	GPIO29_U2_RXD | PIN_INPUT_PULLUP,
	GPIO30_U2_TXD,
	//GPIO31_U2_CTSn,
	//GPIO32_U2_RTSn,
};

static pin_cfg_t sprd_pin_flymode_cfg[] = {
	/* uart pin */
	GPIO29_GPIO | PIN_INPUT_PULLDOWN,
	GPIO30_GPIO | PIN_OUTPUT_LOW,
	GPIO31_GPIO | PIN_INPUT_PULLDOWN,
	GPIO32_GPIO | PIN_OUTPUT_LOW,
	/* spi handshaking */
	GPIO65_GPIO | PIN_OUTPUT_LOW,
	GPIO66_GPIO | PIN_OUTPUT_LOW,
	GPIO67_GPIO | PIN_OUTPUT_LOW,
	GPIO74_GPIO | PIN_OUTPUT_LOW,
	GPIO80_GPIO | PIN_OUTPUT_LOW,
	GPIO81_GPIO | PIN_OUTPUT_LOW,
	/* power and mode pin */
	GPIO64_GPIO | PIN_OUTPUT_LOW,
	GPIO70_GPIO | PIN_OUTPUT_LOW,
	GPIO71_GPIO | PIN_OUTPUT_LOW,
	GPIO81_GPIO | PIN_OUTPUT_LOW,
	GPIO72_GPIO | PIN_OUTPUT_LOW,
	GPIO73_GPIO | PIN_OUTPUT_LOW,
	GPIO83_GPIO | PIN_OUTPUT_LOW,
	GPIO84_GPIO | PIN_OUTPUT_LOW,
	GPIO153_GPIO | PIN_OUTPUT_LOW, /* BOOST_3V5_MODE, HW need to set this O(L) all the time */
	/* spi pin */
	GPIO139_GPIO | PIN_OUTPUT_LOW,
	GPIO140_GPIO | PIN_OUTPUT_LOW,
	GPIO141_GPIO | PIN_OUTPUT_LOW,
	GPIO142_GPIO | PIN_OUTPUT_LOW,
	/* sdio pin */
	GPIO219_GPIO | PIN_OUTPUT_LOW,
	GPIO220_GPIO | PIN_OUTPUT_LOW,
	GPIO221_GPIO | PIN_OUTPUT_LOW,
	GPIO222_GPIO | PIN_OUTPUT_LOW,
	GPIO223_GPIO | PIN_OUTPUT_LOW,
	GPIO224_GPIO | PIN_OUTPUT_LOW,
	GPIO225_GPIO | PIN_OUTPUT_LOW,
#ifdef SPRD_SIM_DETECT
	/* SIM detection pin */
	GPIO209_GPIO | PIN_INPUT_PULLUP,
#endif
};

static pin_cfg_t sprd_uart_init_cfg[] = {
	GPIO29_U2_RXD | PIN_INPUT_PULLUP,
	GPIO30_U2_TXD,
	GPIO31_U2_CTSn,
	GPIO32_U2_RTSn,
};

static pin_cfg_t sprd_uart_deinit_cfg[] = {
	GPIO29_U2_RXD | PIN_INPUT_PULLUP,
	GPIO30_U2_TXD,
	GPIO31_GPIO  | PIN_OUTPUT_LOW,
	GPIO32_GPIO  | PIN_INPUT_PULLDOWN,
};

static int init_variables(void)
{
	sprd_notify_info.power_status = SPRD_MODEM_POWER_OFF;
	sprd_notify_info.state = SPRD_STATUS_IDLE;
	sprd_notify_info.cpoff = 0;
	return 0;
}

static int sprd_input_pin_config(void)
{
	int rc = 0;

	SPRD_INFO("%s\n", __func__);

	rc = nmk_config_pins(sprd_pin_input_set,
		ARRAY_SIZE(sprd_pin_input_set));

	if (rc < 0) {
		SPRD_WARN("%s: rc =%d\n", __func__, rc);
	}
	return rc;
}

extern int sp8803com_tty_close_double_check(void);
static int sprd_flymode_pin_config(void)
{
	int ret = 0;

	SPRD_INFO("%s\n", __func__);

	sp8803com_tty_close_double_check();

	ret = nmk_config_pins(sprd_pin_flymode_cfg,
		ARRAY_SIZE(sprd_pin_flymode_cfg));

	if (ret < 0) {
		SPRD_WARN("%s:pin cfg ret =%d\n", __func__, ret);
	}

	return ret;
}

static int sprd_init_pin_config(void)
{
	int rc = 0;
	int radio_flag = get_radio_flag();
	int board_rev = cp2_get_board_revision();

	SPRD_INFO("%s, radio_flag: 0x%x, board rev: %d\n", __func__, radio_flag, board_rev);


	rc = nmk_config_pins(sprd_pin_init,
		ARRAY_SIZE(sprd_pin_init));

	if (rc < 0) {
		SPRD_WARN("%s: rc =%d\n", __func__, rc);
	}

	gpio_set_value(CP2_MDM_NBOOT, 1);
	gpio_set_value(CP2_AP_TO_MDM1, 0);
	if ((radio_flag & 0x400) || (radio_flag & 0x800)) {
		gpio_set_value(CP2_AP_TO_MDM2, 1);
	} else {
		gpio_set_value(CP2_AP_TO_MDM2, 0);
	}

	/* inform modem about PCB version */
	if (board_rev >= BOARD_EVT_XC)
		nmk_config_pin(GPIO71_GPIO | PIN_OUTPUT_HIGH, false);
	else
		nmk_config_pin(GPIO71_GPIO | PIN_OUTPUT_LOW, false);

	return rc;
}

static int sprd_set_modem_power(int is_on)
{
	gpio_set_value(CP2_BB_VDD_EN, is_on);

	return 0;
}

static ssize_t modem_state_power_get(struct device *dev,
					 struct device_attribute *attr, char *buf)
{
	int power;
	int ctl_pin = 0;

	ctl_pin = gpio_get_value(CP2_BB_VDD_EN);
	power = sprd_notify_info.power_status;

	if (power != ctl_pin) {
		SPRD_WARN("%s: please check modem power control pin\n", __func__);
	}
	if (power == 1) {
		SPRD_INFO("%s: modem power on\n", __func__);
	} else {
		SPRD_INFO("%s: modem power off\n", __func__);
	}
	return sprintf(buf, "%d\n", power);
}

static ssize_t modem_state_power_set(struct device *dev,
					 struct device_attribute *attr,
					 const char *buf, size_t count)
{
	int ret = count;

	if (sprd_notify_info.state != SPRD_STATUS_IDLE) {
		SPRD_INFO("%s: is setting modem power!\n", __func__);
		return 0;
	}

	if (count > 0) {
		switch (buf[0]) {
		case '0':
			set_modem_power(0);
			msleep(100);/*in order to make sure modem really power off */
			SPRD_INFO("%s: modem power off successful!\n", __func__);
			break;
		case '1':
			if (set_modem_power(1) == 0) {
			SPRD_INFO("%s: modem power on fail!\n", __func__);
			return 0;
			}
			SPRD_INFO("%s: modem power on successful!\n", __func__);
			break;
		default:
			break;
		}
	}
	return ret;
}

static DEVICE_ATTR(modempower, S_IRUSR | S_IWUSR,
		modem_state_power_get, modem_state_power_set);


static ssize_t cpoff_set(struct device *dev,
					 struct device_attribute *attr,
					 const char *buf, size_t count)
{
	int ret = count;
	if (count > 0) {
		switch (buf[0]) {
			case '1':
				sprd_notify_info.cpoff = 1;
				SPRD_INFO("%s: CP off is set\n", __func__);
				break;
			default:
				break;
		}
	}
	return ret;
}
static DEVICE_ATTR(cpoff, S_IRUSR | S_IWUSR, NULL, cpoff_set);

#ifdef CONFIG_SDIO_TTY_SP8803COM
static ssize_t sdio_detect(struct device *dev,
					 struct device_attribute *attr,
					 const char *buf, size_t count)
{
	int ret = count;
	if (count > 0) {
		switch (buf[0]) {
			case '0':
				modem_detect(0,500);
				SPRD_INFO("%s: SDIO_detect off\n", __func__);
				break;

			case '1':
				modem_detect(1,500);
				SPRD_INFO("%s: SDIO_detect on\n", __func__);
				break;

			default:
				break;
		}
	}
	return ret;
}
static DEVICE_ATTR(sdio_detect, S_IRUSR | S_IWUSR, NULL, sdio_detect);
#endif

#ifdef SPRD_SIM_DETECT
static ssize_t sim_detect_get(struct device *dev,
					 struct device_attribute *attr, char *buf)
{
	int value;

	value = gpio_get_value(CP2_SIM_DETECT);
	return sprintf(buf, "%d\n", !value);
}
static DEVICE_ATTR(sim_detect, S_IRUSR, sim_detect_get, NULL);
#endif

static ssize_t uart_enable_set(struct device *dev,
					 struct device_attribute *attr,
					 const char *buf, size_t count)
{
	int rc, value;

	sscanf(buf, "%d", &value);
	if (count > 0) {
		SPRD_INFO("%s: %d\n", __func__, value);
		if (value)
			rc = nmk_config_pins(sprd_uart_init_cfg, ARRAY_SIZE(sprd_uart_init_cfg));
		else
			rc = nmk_config_pins(sprd_uart_deinit_cfg, ARRAY_SIZE(sprd_uart_deinit_cfg));
		if (rc)
			SPRD_WARN("pin config fail, rc=%d\n", rc);
	}
	return count;
}
static DEVICE_ATTR(uart_enable, S_IRUSR | S_IWUSR, NULL, uart_enable_set);

/* modempower write handler */
/* Write '0' to /sys/devices/platform/mdm_sprd/modempower to turn modem off */
/* Write '1' to /sys/devices/platform/mdm_sprd/modempower to turn modem on */
#define SDIO_ENABLE_BITS (0x400 | 0x800)
static int set_modem_power(int value)
{
	int get_status = 0;

	sprd_notify_info.state = SPRD_STATUS_POWER_SET;

	SPRD_INFO("%s:MODEM POWER set state, value = %d\n", __func__, value);

	if (1 == value) {
		if (SPRD_MODEM_POWER_ON == sprd_notify_info.power_status) {
			SPRD_WARN("%s:MODEM POWER on state error, please check! \n", __func__);
		}
		sprd_notify_info.power_status = SPRD_MODEM_POWER_ON_ONGOING;
		sprd_init_pin_config();
		sprd_set_modem_power(1);
		/* SPRD modem fully power on need about 7s.
		 * alive pin may go high as soon as powered on,
		 * so sleep 1s here to avoid alive pin jitter */
		msleep(1000);
		enable_irq(sprd_notify_info.modem_alive_irq);
		if (wait_event_interruptible_timeout(sprd_notify_info.wait_power_on_wq,
			 (sprd_notify_info.power_status == SPRD_MODEM_POWER_ON),
					 msecs_to_jiffies(SPRD_MODEM_POWER_ON_TIME_OUT)) == 0) {
				SPRD_INFO("power status = %d\n", sprd_notify_info.power_status);
				init_variables();
				SPRD_ERR("%s: modem power up timeout!\n", __func__);
				return 0;
		}
		/* restore GPIO71 to input when modem boot over */
		nmk_config_pin(GPIO71_GPIO | PIN_INPUT_NOPULL, false);
#ifdef CONFIG_SDIO_TTY_SP8803COM
		if (SDIO_ENABLE_BITS & get_radio_flag())
			modem_detect(1,10000);
#endif
	} else {
		if (sprd_notify_info.power_status != SPRD_MODEM_POWER_OFF) {
			sprd_notify_info.power_status = SPRD_MODEM_POWER_OFF_ONGOING;

			/*set some pin input(NP)*/
			sprd_input_pin_config();

			if (sprd_notify_info.cpoff == 1) {
				if (wait_event_interruptible_timeout(sprd_notify_info.wait_power_off_wq,
					 (sprd_notify_info.power_status == SPRD_MODEM_POWER_OFF), msecs_to_jiffies(SPRD_MODEM_POWER_OFF_TIME_OUT))==0) {
					get_status = gpio_get_value(CP2_MDM_TO_AP1);
					SPRD_INFO("%s: wait modem power off timeout, force power off\n", __func__);
					SPRD_INFO("%s: gpio_get_value PRIMOTD_MDM_TO_AP=[%d]\n", __func__, get_status);
				}
			}
		} else {
			/*set some pin input(NP)*/
			sprd_input_pin_config();
		}

		sprd_set_modem_power(0);
#ifdef CONFIG_SDIO_TTY_SP8803COM
		if (SDIO_ENABLE_BITS & get_radio_flag())
			modem_detect(0,3500);
#endif
		sprd_flymode_pin_config();
		disable_irq(sprd_notify_info.modem_alive_irq);
	}
	sprd_notify_info.state = SPRD_STATUS_IDLE;
	sprd_notify_info.cpoff = 0 ;
	return 1;
}

#ifdef SPRD_MDM_POWER_ON_UEVENT
static void mdm_power_on_uevent(struct work_struct *work)
{
	char *envp[] = { "MDM_POWER_ON", NULL };

	SPRD_INFO(" MDM_POWER_ON: kobject_uevent_env\n");

	kobject_uevent_env(sprd_notify_info.sprd_notify_kobj, KOBJ_CHANGE, envp);
}
#endif

#ifdef SPRD_SIM_DETECT
static int sim_status;
static void mdm_sim_detect_uevent(struct work_struct *work)
{
	char *envp_sim_on[] = { "SIM_PLUG_IN", NULL };
	char *envp_sim_off[] = { "SIM_PLUG_OUT", NULL };
	int value = gpio_get_value(CP2_SIM_DETECT);

	if (sim_status != value) {
		sim_status = value;
	} else {
		SPRD_WARN("%s:find same status %d, filter it\n", __func__, value);
		return;
	}
	if (value == 1) {
		SPRD_INFO("uevent: SIM_PLUG_OUT\n");
		kobject_uevent_env(sprd_notify_info.sprd_notify_kobj, KOBJ_CHANGE, envp_sim_off);
	} else {
		SPRD_INFO("uevent: SIM_PLUG_IN\n");
		kobject_uevent_env(sprd_notify_info.sprd_notify_kobj, KOBJ_CHANGE, envp_sim_on);
	}
}

static DECLARE_DELAYED_WORK(mdm_sim_detect_uevent_work, mdm_sim_detect_uevent);
#endif
static void mdm_assert_uevent(struct work_struct *work)
{
	char *envp[] = { "MDM_ASSERT", NULL };

	SPRD_INFO(" MDM_ASSERT: kobject_uevent_env\n");

	kobject_uevent_env(sprd_notify_info.sprd_notify_kobj, KOBJ_CHANGE, envp);
	/* Radio L1 request to dump gpio when modem assert */
	nmk_gpio_dbg_show_suspend();

#if 0 // now we use UART for modem ramdump
#ifdef CONFIG_SDIO_TTY_SP8803COM
	if (get_radio_flag() & 0x8) {
		modem_detect(1,8000);
	}
#endif
#endif
}

static DECLARE_DELAYED_WORK(mdm_assert_uevent_work, mdm_assert_uevent);

static irqreturn_t sprd_mdm_alive_irq_handler(int irq, void *dev)
{
	unsigned int value;

	struct sprd_notify_info *info = (struct sprd_notify_info*) dev;

	value = gpio_get_value(CP2_MDM_ALIVE);
	if (SPRD_MODEM_POWER_ON_ONGOING == info->power_status) {
		if (value == 1) {
			SPRD_INFO("alive pin is high\n");
			info->power_status = SPRD_MODEM_POWER_ON;
			if (list_empty(&(info->wait_power_on_wq.task_list))) {
				return IRQ_HANDLED;
			}
			wake_up_interruptible(&(info->wait_power_on_wq));
			return IRQ_HANDLED;
		} else {
			SPRD_INFO("alive pin is low\n");
		}
	} else if (SPRD_MODEM_POWER_ON == info->power_status) {
		/* report MDM_ASSERT */
		if ((value == 0) && (sprd_notify_info.cpoff == 0)) {
			SPRD_INFO(" assert, alive pin = %d\n", value);
		queue_delayed_work(sprd_notify_info.sprd_notify_wq,
					&mdm_assert_uevent_work, 0);
		} else {
			SPRD_INFO(" others, alive pin = %d\n", value);
		}
	} else {
		SPRD_INFO(" power off alive pin = %d\n", value);
	}
	return IRQ_HANDLED;
}

static irqreturn_t sprd_mdm_to_ap_irq_handler(int irq, void *dev)
{
	unsigned int value;
	struct sprd_notify_info *info = (struct sprd_notify_info*) dev;

	value = gpio_get_value(CP2_MDM_TO_AP1);
	if ((SPRD_MODEM_POWER_OFF_ONGOING == info->power_status) || (sprd_notify_info.cpoff == 1)) {
		if (value == 0) {
			info->power_status = SPRD_MODEM_POWER_OFF;
			sprd_set_modem_power(0); /* avoid modem reboot */
			SPRD_INFO("mdm_to_ap pin is low\n");
			if (list_empty(&(info->wait_power_off_wq.task_list))) {
			return IRQ_HANDLED;
			}
			wake_up_interruptible(&(info->wait_power_off_wq));
				return IRQ_HANDLED;
		} else {
			SPRD_INFO("mdm_to_ap pin is high\n");
		}
	} else {
			SPRD_INFO("Others mdm_to_ap pin = %d\n", value);
	}

	return IRQ_HANDLED;
}


#ifdef SPRD_SIM_DETECT
static irqreturn_t sprd_sim_detect_irq_handler(int irq, void *dev)
{
	unsigned int value;

	value = gpio_get_value(CP2_SIM_DETECT);
	SPRD_INFO("sim detect pin = %d\n", value);
	queue_delayed_work(sprd_notify_info.sprd_notify_wq,
					&mdm_sim_detect_uevent_work, msecs_to_jiffies(500));

	return IRQ_HANDLED;
}
#endif

static int sprd_gpio_free_irq(unsigned int *irq, void *arg)
{
	free_irq(*irq, arg);
	return 0;
}

static int sprd_notify_driver_probe(struct platform_device *pdev)
{
	int ret = 0;

	ret = sysfs_create_file(&pdev->dev.kobj, &dev_attr_modempower.attr);
	if (ret) {
		SPRD_ERR("%s: modempower sysfs create fail!\n", __func__);
		goto err_file_modempower;
	}

	ret = sysfs_create_file(&pdev->dev.kobj, &dev_attr_cpoff.attr);
	if (ret) {
		SPRD_ERR("%s: cpoff sysfs create fail!\n", __func__);
		goto err_file_dev_attr_cpoff;
	}
#ifdef CONFIG_SDIO_TTY_SP8803COM
	ret = sysfs_create_file(&pdev->dev.kobj, &dev_attr_sdio_detect.attr);
	if (ret) {
		SPRD_ERR("%s: sdio_detect sysfs create fail!\n", __func__);
		goto err_file_dev_attr_sdio_detect;
	}
#endif
	sprd_notify_info.sprd_notify_kobj = &pdev->dev.kobj;
	sprd_notify_info.sprd_notify_wq = create_workqueue("sprd_notify");

	if (sprd_notify_info.sprd_notify_wq == NULL) {
		ret = -ENOMEM;
		SPRD_ERR("%s: Failed to create ap bp notify workqueue\n", __func__);
		goto err_create_notify_work;
	}

	sprd_notify_info.modem_alive_irq = gpio_to_irq(CP2_MDM_ALIVE);
	ret = request_irq(sprd_notify_info.modem_alive_irq, sprd_mdm_alive_irq_handler,
				 IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING,
				 "alive irq", &sprd_notify_info);

	if (ret) {
		SPRD_ERR("%s: Failed to config MDM_ALVE\n", __func__);
		goto err_mdm_alive_request_irq;
	}
	disable_irq(sprd_notify_info.modem_alive_irq);

	/* set mdm_to_ap1 */
	sprd_notify_info.modem_to_ap_irq = gpio_to_irq(CP2_MDM_TO_AP1);
	ret = request_irq(sprd_notify_info.modem_to_ap_irq, sprd_mdm_to_ap_irq_handler,
				 IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING,
				 "mdm to ap irq", &sprd_notify_info);

	if (ret) {
		SPRD_ERR("%s: Failed to request MDM_AP IRQ(0x%08X)\n", __func__, ret);
		goto err_mdm_ap1_request_irq;
	}
#ifdef SPRD_SIM_DETECT
	/* sim_detect_irq */
	sprd_notify_info.sim_detect_irq = gpio_to_irq(CP2_SIM_DETECT);
	ret = request_irq(sprd_notify_info.sim_detect_irq, sprd_sim_detect_irq_handler,
				 IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING,
				 "sim_detect_irq", &sprd_notify_info);

	if (ret) {
		SPRD_ERR("%s: Failed to request sim_detect_irq(0x%08X)\n", __func__, ret);
		goto err_sim_detect_request_irq;
	}

	ret = sysfs_create_file(&pdev->dev.kobj, &dev_attr_sim_detect.attr);
	if (ret) {
		SPRD_ERR("%s: sim_detect sysfs create fail!\n", __func__);
		goto err_file_dev_attr_sim_detect;
	}
	sim_status = gpio_get_value(CP2_SIM_DETECT);
#endif
	ret = sysfs_create_file(&pdev->dev.kobj, &dev_attr_uart_enable.attr);
	if (ret) {
		SPRD_ERR("%s: uart enable sysfs create fail!\n", __func__);
		goto err_file_dev_attr_uart_enable;
	}

	init_waitqueue_head(&sprd_notify_info.wait_power_off_wq);
	init_waitqueue_head(&sprd_notify_info.wait_power_on_wq);

	goto out_ok;

err_file_dev_attr_uart_enable:
#ifdef SPRD_SIM_DETECT
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_sim_detect.attr);
err_file_dev_attr_sim_detect:
	sprd_gpio_free_irq(&(sprd_notify_info.sim_detect_irq), NULL);
err_sim_detect_request_irq:
	sprd_gpio_free_irq(&(sprd_notify_info.modem_to_ap_irq), NULL);
#endif

err_mdm_ap1_request_irq:

	sprd_gpio_free_irq(&(sprd_notify_info.modem_alive_irq), NULL);

err_mdm_alive_request_irq:

	destroy_workqueue(sprd_notify_info.sprd_notify_wq);

err_create_notify_work:
#ifdef CONFIG_SDIO_TTY_SP8803COM
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_sdio_detect.attr);
err_file_dev_attr_sdio_detect:
#endif
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_cpoff.attr);

err_file_dev_attr_cpoff:
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_modempower.attr);

err_file_modempower:
out_ok:

	sprd_notify_info.power_status = SPRD_MODEM_POWER_OFF;
	sprd_notify_info.state = SPRD_STATUS_IDLE;
	sprd_notify_info.cpoff = 0;

	return ret;
}

#ifdef CONFIG_PM
static int sprd_notify_suspend(struct platform_device *pdev, pm_message_t state)
{
#ifdef SPRD_SIM_DETECT
	enable_irq_wake(gpio_to_irq(CP2_SIM_DETECT));
#endif
	if (sprd_notify_info.power_status == SPRD_MODEM_POWER_ON) {
		nmk_config_pins(sprd_suspend_pin_cfg, ARRAY_SIZE(sprd_suspend_pin_cfg));
		enable_irq_wake(gpio_to_irq(CP2_MDM_ALIVE));
	}
	return 0;
}
static int sprd_notify_resume(struct platform_device *pdev)
{
#ifdef SPRD_SIM_DETECT
	disable_irq_wake(gpio_to_irq(CP2_SIM_DETECT));
#endif
	if (sprd_notify_info.power_status == SPRD_MODEM_POWER_ON) {
		disable_irq_wake(gpio_to_irq(CP2_MDM_ALIVE));
		nmk_config_pins(sprd_resume_pin_cfg, ARRAY_SIZE(sprd_resume_pin_cfg));
	}
	return 0;
}
#else
static int sprd_notify_suspend(struct platform_device *pdev, pm_message_t state)
{
	return 0;
}

static int sprd_notify_resume(struct platform_device *pdev)
{
	return 0;
}
#endif

static int sprd_notify_driver_remove(struct platform_device *pdev)
{
	sprd_gpio_free_irq(&sprd_notify_info.modem_alive_irq, NULL);
	sprd_gpio_free_irq(&sprd_notify_info.modem_to_ap_irq, NULL);
#ifdef SPRD_SIM_DETECT
	sprd_gpio_free_irq(&sprd_notify_info.sim_detect_irq, NULL);
#endif
	destroy_workqueue(sprd_notify_info.sprd_notify_wq);
#ifdef CONFIG_SDIO_TTY_SP8803COM
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_sdio_detect.attr);
#endif
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_cpoff.attr);
	sysfs_remove_file(&pdev->dev.kobj, &dev_attr_modempower.attr);
	return 0;
}

static struct platform_driver sprd_notify_driver = {
	.probe = sprd_notify_driver_probe,
	.remove = sprd_notify_driver_remove,
	.suspend = sprd_notify_suspend,
	.resume = sprd_notify_resume,
	.driver = {
		.name	= "mdm_sprd",
		.owner	= THIS_MODULE,
	},
};

static int __init sprd_notify_init(void)
{
	int ret;
	if (board_mfg_modem_mode() == 1) {
		/* MFG, radiorouter mode.
		 * power on SPRD modem directly.
		 */
		SPRD_INFO("MFG radiorouter mode\n");
		sprd_init_pin_config();
		sprd_set_modem_power(1);
	}
	ret = platform_driver_register(&sprd_notify_driver);
	return ret;
}

static void __exit sprd_notify_exit(void)
{
	platform_driver_unregister(&sprd_notify_driver);
}

module_init(sprd_notify_init);
module_exit(sprd_notify_exit);

MODULE_DESCRIPTION("sprd modem notify");
MODULE_LICENSE("GPL");
