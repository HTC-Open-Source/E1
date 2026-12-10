/*
 * drivers/usb/otg/ab8500_usb.c
 *
 * USB transceiver driver for AB8500 chip
 *
 * Copyright (C) 2010 ST-Ericsson AB
 * Mian Yousaf Kaukab <mian.yousaf.kaukab@stericsson.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 */

#include <linux/clk.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/usb/otg.h>
#include <linux/slab.h>
#include <linux/notifier.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/clk.h>
#include <linux/err.h>
#include <linux/mfd/abx500.h>
#include <linux/mfd/ab8500.h>
#include <linux/mfd/dbx500-prcmu.h>
#include <mach/usb.h>
#include <linux/kernel_stat.h>
#include <linux/pm_qos_params.h>
#include <linux/wakelock.h>
#include <linux/mfd/ab8500.h>
#include <mach/board.h>
#include <mach/board_htc.h> 
#ifdef CONFIG_ARCH_U8500
extern void cp2_pincfg_usb_suspend(void);
extern void cp2_pincfg_usb_resume(void);
#endif
static struct wake_lock ab8500_musb_wakelock;

#define AB8500_MAIN_WD_CTRL_REG 0x01
#define AB8500_USB_LINE_STAT_REG 0x80
#define AB8500_USB_LINE_CTRL2_REG      0x82
#define AB8500_USB_PHY_CTRL_REG 0x8A
#define AB8500_VBUS_CTRL_REG 0x82
#define AB8500_IT_SOURCE2_REG 0x01
#define AB8500_IT_SOURCE20_REG 0x13
#define AB8500_SRC_INT_USB_HOST 0x04
#define AB8500_SRC_INT_USB_DEVICE 0x80

#define AB8500_BIT_OTG_STAT_ID (1 << 0)
#define AB8500_BIT_PHY_CTRL_HOST_EN (1 << 0)
#define AB8500_BIT_PHY_CTRL_DEVICE_EN (1 << 1)
#define AB8500_BIT_WD_CTRL_ENABLE (1 << 0)
#define AB8500_BIT_WD_CTRL_KICK (1 << 1)
#define AB8500_BIT_VBUS_ENABLE (1 << 0)

#define AB8500_V1x_LINK_STAT_WAIT (HZ/10)
#define AB8500_WD_KICK_DELAY_US 100 
#define AB8500_WD_V11_DISABLE_DELAY_US 100 
#define AB8500_V20_31952_DISABLE_DELAY_US 100 
#define AB8500_WD_V10_DISABLE_DELAY_MS 100 

#define AB8500_BANK12_ACCESS	0x00

#define AB8500_USB_PHY_TUNE1	0x05
#define AB8500_USB_PHY_TUNE2	0x06
#define AB8500_USB_PHY_TUNE3	0x07

static struct pm_qos_request_list usb_pm_qos_latency;
static bool usb_pm_qos_is_latency_0;

#define USB_PROBE_DELAY 1000 
#define USB_LIMIT (200) 

#define PUBLIC_ID_BACKUPRAM1 (U8500_BACKUPRAM1_BASE + 0x0FC0)
#define MAX_USB_SERIAL_NUMBER_LEN 31
#define AB8505_USB_LINE_STAT_REG 0x94

#define AB8500_USB_CHARGER_DETECTION_ENABLE 0x1
#define AB8500_USB_CHARGER_DETECTION_DISABLE 0x0

#define AB8500_USBCHARGDETENA		0x01

int USB_disabled;

enum ab8500_usb_link_status {
	USB_LINK_NOT_CONFIGURED = 0,
	USB_LINK_STD_HOST_NC,
	USB_LINK_STD_HOST_C_NS,
	USB_LINK_STD_HOST_C_S,
	USB_LINK_HOST_CHG_NM,
	USB_LINK_HOST_CHG_HS,
	USB_LINK_HOST_CHG_HS_CHIRP,
	USB_LINK_DEDICATED_CHG,
	USB_LINK_ACA_RID_A,
	USB_LINK_ACA_RID_B,
	USB_LINK_ACA_RID_C_NM,
	USB_LINK_ACA_RID_C_HS,
	USB_LINK_ACA_RID_C_HS_CHIRP,
	USB_LINK_HM_IDGND,
	USB_LINK_RESERVED,
	USB_LINK_NOT_VALID_LINK
};


enum ab8505_usb_link_status {
	USB_LINK_NOT_CONFIGURED_8505 = 0,
	USB_LINK_STD_HOST_NC_8505,
	USB_LINK_STD_HOST_C_NS_8505,
	USB_LINK_STD_HOST_C_S_8505,
	USB_LINK_CDP_8505,
	USB_LINK_RESERVED0_8505,
	USB_LINK_RESERVED1_8505,
	USB_LINK_DEDICATED_CHG_8505,
	USB_LINK_ACA_RID_A_8505,
	USB_LINK_ACA_RID_B_8505,
	USB_LINK_ACA_RID_C_NM_8505,
	USB_LINK_RESERVED2_8505,
	USB_LINK_RESERVED3_8505,
	USB_LINK_HM_IDGND_8505,
	USB_LINK_CHARGERPORT_NOT_OK_8505,
	USB_LINK_CHARGER_DM_HIGH_8505,
	USB_LINK_PHYEN_NO_VBUS_NO_IDGND_8505,
	USB_LINK_STD_UPSTREAM_NO_IDGNG_NO_VBUS_8505,
	USB_LINK_STD_UPSTREAM_8505,
	USB_LINK_CHARGER_SE1_8505,
	USB_LINK_CARKIT_CHGR_1_8505,
	USB_LINK_CARKIT_CHGR_2_8505,
	USB_LINK_ACA_DOCK_CHGR_8505,
	USB_LINK_SAMSUNG_BOOT_CBL_PHY_EN_8505,
	USB_LINK_SAMSUNG_BOOT_CBL_PHY_DISB_8505,
	USB_LINK_SAMSUNG_UART_CBL_PHY_EN_8505,
	USB_LINK_SAMSUNG_UART_CBL_PHY_DISB_8505,
	USB_LINK_MOTOROLA_FACTORY_CBL_PHY_EN_8505,
};

enum ab8500_usb_mode {
	USB_IDLE = 0,
	USB_PERIPHERAL,
	USB_HOST,
	USB_DEDICATED_CHG
};

struct ab8500_usb {
	struct otg_transceiver otg;
	struct device *dev;
	struct ab8500 *ab8500;
	int irq_num_id_rise;
	int irq_num_id_fall;
	int irq_num_vbus_rise;
	int irq_num_vbus_fall;
	int irq_num_link_status;
	unsigned vbus_draw;
	struct delayed_work dwork;
	struct delayed_work checkwork;
	struct work_struct phy_dis_work;
	unsigned long link_status_wait;
	int rev;
	enum ab8500_usb_mode mode;
	struct clk *sysclk;
	struct regulator *v_ape;
	struct regulator *v_musb;
	struct regulator *v_ulpi;
	int saved_v_ulpi;
	struct abx500_usbgpio_platform_data *usb_gpio;
	struct delayed_work work_usb_workaround;
	bool sysfs_flag;
	struct kobject *serial_number_kobj;
	atomic_t check_flag;
	int power_clk_status;
	int *phy_init_seq;
	int detect_enable;
	bool charging_detection_done;
};
#define CHARGER_REDETECT_MAX_RETRY 5
struct ab8500_usb *gab;
static int charger_detect_retry;
static unsigned int musb_vbus_f_time;
static bool is_prepare = false; 


static enum ab8500_usb_link_status stm_usb_link_curr_state = USB_LINK_NOT_CONFIGURED;
static int wa_reboot_ac_flag = 0;
void musb_wa_for_reboot_with_dedicated_charger(void);

static inline struct ab8500_usb *xceiv_to_ab(struct otg_transceiver *x)
{
	return container_of(x, struct ab8500_usb, otg);
}

static void ab8500_usb_wd_workaround(struct ab8500_usb *ab)
{
	abx500_set_register_interruptible(ab->dev,
		AB8500_SYS_CTRL2_BLOCK,
		AB8500_MAIN_WD_CTRL_REG,
		AB8500_BIT_WD_CTRL_ENABLE);

	udelay(AB8500_WD_KICK_DELAY_US);

	abx500_set_register_interruptible(ab->dev,
		AB8500_SYS_CTRL2_BLOCK,
		AB8500_MAIN_WD_CTRL_REG,
		(AB8500_BIT_WD_CTRL_ENABLE
		| AB8500_BIT_WD_CTRL_KICK));

	if (!is_ab8500_1p0_or_earlier(ab->ab8500))
		udelay(AB8500_WD_V11_DISABLE_DELAY_US);

	abx500_set_register_interruptible(ab->dev,
		AB8500_SYS_CTRL2_BLOCK,
		AB8500_MAIN_WD_CTRL_REG,
		0);
}

static void ab8500_usb_load(struct work_struct *work)
{
	int cpu;
	unsigned int num_irqs = 0;
	static unsigned int old_num_irqs = UINT_MAX;
	struct delayed_work *work_usb_workaround = to_delayed_work(work);
	struct ab8500_usb *ab = container_of(work_usb_workaround,
				struct ab8500_usb, work_usb_workaround);

	for_each_online_cpu(cpu)
	num_irqs += kstat_irqs_cpu(IRQ_DB8500_USBOTG, cpu);

	if ((num_irqs > old_num_irqs) &&
		(num_irqs - old_num_irqs) > USB_LIMIT) {

		prcmu_qos_update_requirement(PRCMU_QOS_ARM_KHZ,
					     "usb", 1000000);
		if (!usb_pm_qos_is_latency_0) {

			pm_qos_add_request(&usb_pm_qos_latency,
						PM_QOS_CPU_DMA_LATENCY, 0);
			usb_pm_qos_is_latency_0 = true;
		}
	} else {

		if (usb_pm_qos_is_latency_0) {

				pm_qos_remove_request(&usb_pm_qos_latency);
				usb_pm_qos_is_latency_0 = false;
		}

		prcmu_qos_update_requirement(PRCMU_QOS_ARM_KHZ,
					     "usb", PRCMU_QOS_DEFAULT_VALUE);
	}
	old_num_irqs = num_irqs;

	schedule_delayed_work_on(0,
				&ab->work_usb_workaround,
				msecs_to_jiffies(USB_PROBE_DELAY));
}

static void ab8500_usb_regulator_ctrl(struct ab8500_usb *ab, bool sel_host,
					bool enable)
{
	int ret = 0, volt = 0;

	if (enable) {
		regulator_enable(ab->v_ape);
		if (!is_ab8500_2p0_or_earlier(ab->ab8500)) {
			ab->saved_v_ulpi = regulator_get_voltage(ab->v_ulpi);
			if (ab->saved_v_ulpi < 0)
				dev_err(ab->dev, "Failed to get v_ulpi voltage\n");

			ret = regulator_set_voltage(ab->v_ulpi,
						1300000, 1350000);
			if (ret < 0)
				dev_err(ab->dev, "Failed to set the Vintcore"
						" to 1.3V, ret=%d\n", ret);
			ret = regulator_set_optimum_mode(ab->v_ulpi,
								28000);
			if (ret < 0)
				dev_err(ab->dev, "Failed to set optimum mode"
						" (ret=%d)\n", ret);

		}
		regulator_enable(ab->v_ulpi);
		if (!is_ab8500_2p0_or_earlier(ab->ab8500)) {
			volt = regulator_get_voltage(ab->v_ulpi);
			if ((volt != 1300000) && (volt != 1350000))
					dev_err(ab->dev, "Vintcore is not"
							" set to 1.3V"
							" volt=%d\n", volt);
		}
		regulator_enable(ab->v_musb);

	} else {
		regulator_disable(ab->v_musb);
		regulator_disable(ab->v_ulpi);
		regulator_disable(ab->v_ape);
		
		if (!is_ab8500_2p0_or_earlier(ab->ab8500)) {
			if (ab->saved_v_ulpi > 0) {
				ret = regulator_set_voltage(ab->v_ulpi,
					ab->saved_v_ulpi, ab->saved_v_ulpi);
				if (ret < 0)
					dev_err(ab->dev,
					"Failed to set the Vintcore to %dV,"
					"ret=%d\n", ab->saved_v_ulpi, ret);
			}
			ret = regulator_set_optimum_mode(ab->v_ulpi, 0);
			if (ret < 0)
				dev_err(ab->dev, "Failed to set optimum mode"
					" (ret=%d)\n", ret);
		}
	}
}

static int usb_device_phy_tune(struct ab8500_usb *ab)
{
	u8 phytune1 = 0, phytune2 = 0, phytune3 = 0;
	int ret,*seq;

	if (!ab->dev)
		return -EINVAL;

	printk(KERN_INFO "%s\n", __func__);
	ret = abx500_set_register_interruptible(ab->dev,
		0x11, 0x00, 1);
	if (ret < 0) {
		printk(KERN_ERR "%s failed 1\n", __func__);
		return ret;
	}

	ret = abx500_get_register_interruptible(ab->dev,
		0x12, 0x05, &phytune1);
	ret = abx500_get_register_interruptible(ab->dev,
		0x12, 0x05, &phytune2);
	ret = abx500_get_register_interruptible(ab->dev,
		0x12, 0x07, &phytune3);

	if (ab->phy_init_seq) {
		seq = ab->phy_init_seq;
		while (seq[0] >= 0) {
			ret = abx500_set_register_interruptible(ab->dev,seq[0],seq[1],seq[2]);
			if (ret < 0)
				printk(KERN_ERR "[USB]Failed to set bank %x  register %x ret=%d\n",seq[0],seq[1] ,ret);
			else
				printk(KERN_INFO "[USB]Succeed to set bank %x  register %x value %x\n",seq[0],seq[1] ,seq[2]);
			seq+=3;
		}
	} else {
		ret = abx500_set_register_interruptible(ab->dev,
			0x12, 0x05, 0xCF);
		if (ret < 0) {
			printk(KERN_ERR"%s failed 1\n", __func__);
			return ret;
		}

		ret = abx500_set_register_interruptible(ab->dev,
			0x12, 0x06, 0);
		if (ret < 0) {
			printk(KERN_ERR"%s failed 2\n", __func__);
			return ret;
		}

		ret = abx500_set_register_interruptible(ab->dev,
			0x12, 0x07, 0xF8);
		if (ret < 0) {
			printk(KERN_ERR "%s failed 3\n", __func__);
			return ret;
		}

		ret = abx500_set_register_interruptible(ab->dev,
			0x11, 0x00, 0);
		if (ret < 0) {
			printk(KERN_ERR"%s failed 4\n", __func__);
			return ret;
		}
	}
	phytune1 = phytune2 = phytune3 = 0;
	ret = abx500_get_register_interruptible(ab->dev,
		0x12, 0x05, &phytune1);
	ret = abx500_get_register_interruptible(ab->dev,
		0x12, 0x06, &phytune2);
	ret = abx500_get_register_interruptible(ab->dev,
		0x12, 0x07, &phytune3);

	printk(KERN_INFO "[USB]phy tune phytune1 : 0x%x  phytune2: 0x%x  phytune3 : 0x%x\n", phytune1, phytune2, phytune3);
	return 0;
}
static int ab8500_usb_boot_detect(struct ab8500_usb *ab);

static void ab8500_usb_phy_enable(struct ab8500_usb *ab, bool sel_host)
{
	u8 bit;
	bit = sel_host ? AB8500_BIT_PHY_CTRL_HOST_EN :
			AB8500_BIT_PHY_CTRL_DEVICE_EN;
#ifdef CONFIG_ARCH_U8500
	cp2_pincfg_usb_resume();
#endif
	wake_lock(&ab8500_musb_wakelock);
	ab->usb_gpio->enable();
	if (ab->power_clk_status == 0) {
		printk(KERN_INFO "[USB]enable sysclk & v-intcore\n");
		ab->power_clk_status = 1;
		clk_enable(ab->sysclk);
		ab8500_usb_regulator_ctrl(ab, sel_host, true);
	}

	prcmu_qos_update_requirement(PRCMU_QOS_APE_OPP,
				     (char *)dev_name(ab->dev),
				     PRCMU_QOS_APE_OPP_MAX);
	if (!sel_host) {
		schedule_delayed_work_on(0,
					&ab->work_usb_workaround,
					msecs_to_jiffies(USB_PROBE_DELAY));

#if 0
	{
		struct clk *clk_intclk = NULL,*clk_ulpiclk = NULL;
		clk_intclk = clk_get(NULL, "intclk");
		clk_ulpiclk = clk_get(NULL, "ulpclk");
		if (!IS_ERR(clk_intclk) || !IS_ERR(clk_ulpiclk) ) {
			if (!clk_set_parent(clk_intclk, clk_ulpiclk)) {
				clk_enable(clk_intclk);
				clk_disable(clk_intclk);
				clk_put(clk_intclk);
				clk_put(clk_ulpiclk);
				printk("[USB]clk workaround %s", __func__);
			} else {
				printk("[USB] %s: ERROR: Setting intclk parent to ulpclk failed!", __func__);
			}
		} else {
			printk("[USB] fail to get intclk\n");
		}
	}
#endif

	}

	abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				bit,
				bit);

	if (sel_host == false)
			usb_device_phy_tune(ab);
}

static void ab8500_usb_wd_linkstatus(struct ab8500_usb *ab,u8 bit)
{
	
	if (is_ab8500_2p0(ab->ab8500)) {
		abx500_mask_and_set_register_interruptible(ab->dev,
					AB8500_USB,
					AB8500_USB_PHY_CTRL_REG,
					bit,
					bit);
		udelay(AB8500_V20_31952_DISABLE_DELAY_US);
	}
}

static void ab8500_usb_phy_disable(struct ab8500_usb *ab, bool sel_host)
{
	u8 bit;
	bit = sel_host ? AB8500_BIT_PHY_CTRL_HOST_EN :
			AB8500_BIT_PHY_CTRL_DEVICE_EN;

	ab8500_usb_wd_linkstatus(ab,bit);

	abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				bit,
				0);

	
	ab8500_usb_wd_workaround(ab);

	if (ab->power_clk_status == 1) {
		printk(KERN_INFO "[USB]disable sysclk & v-intcore\n");
		ab->power_clk_status = 0;
		clk_disable(ab->sysclk);
		ab8500_usb_regulator_ctrl(ab, sel_host, false);
	}

	ab->usb_gpio->disable();

	prcmu_qos_update_requirement(PRCMU_QOS_APE_OPP,
				     (char *)dev_name(ab->dev),
				     PRCMU_QOS_DEFAULT_VALUE);

	if (!sel_host) {

		cancel_delayed_work_sync(&ab->work_usb_workaround);
		prcmu_qos_update_requirement(PRCMU_QOS_ARM_KHZ,
			"usb", PRCMU_QOS_DEFAULT_VALUE);
	}
#ifdef CONFIG_ARCH_U8500
	cp2_pincfg_usb_suspend();
#endif
	wake_unlock(&ab8500_musb_wakelock);
}

static void usb_set_charger_detection_manually(struct ab8500_usb *ab, int ebl)
{
	u8 val;

	if (!ab->dev)
		return;

	if (ebl) {
		abx500_get_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_LINE_CTRL2_REG,
				&val);
		abx500_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_LINE_CTRL2_REG,
				val|0x1);
	} else {
		abx500_get_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_LINE_CTRL2_REG,
				&val);
		abx500_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_LINE_CTRL2_REG,
				val&~0x1);
	}
}

#define ab8500_usb_host_phy_en(ab)	ab8500_usb_phy_enable(ab, true)
#define ab8500_usb_host_phy_dis(ab)	ab8500_usb_phy_disable(ab, true)
#define ab8500_usb_peri_phy_en(ab)	ab8500_usb_phy_enable(ab, false)
#define ab8500_usb_peri_phy_dis(ab)	ab8500_usb_phy_disable(ab, false)


void link_status_workaround(struct ab8500_usb *ab,enum ab8500_usb_link_status lsts)
{
	u8 vbus;
	switch (lsts) {
	case USB_LINK_NOT_CONFIGURED:
	case USB_LINK_DEDICATED_CHG:
	case USB_LINK_RESERVED:
	case USB_LINK_NOT_VALID_LINK:
		abx500_get_register_interruptible(ab->dev,
				AB8500_INTERRUPT,
				AB8500_IT_SOURCE2_REG,
				&vbus);
		dev_dbg(ab->dev, "%s: VBUS %x\n.", __func__, vbus);

		
		if (vbus & 0x80) {
			printk(KERN_INFO "[USB] %s: VBUS detected."
					" Enable/Disable phy\n",
					__func__);
			abx500_mask_and_set_register_interruptible(
				ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_HOST_EN,
				AB8500_BIT_PHY_CTRL_HOST_EN);

			udelay(100);

			abx500_mask_and_set_register_interruptible(
				ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_HOST_EN,
				0);
		}
		break;
	default:
		break;
	}
}


static int ab8505_usb_link_status_update(struct ab8500_usb *ab)
{
	u8 reg, vbus;
	u8 UsbPhyCtrl;
	static s8 oldLinkstatus = -1;
	int lsts;
	enum usb_xceiv_events event = USB_EVENT_NONE;

	if (ab->detect_enable ==  0) {
		
		printk(KERN_INFO  "[USB] musb driver is not ready, ignore %s\n",__func__);
		return 0;
	} else if (ab->detect_enable == 1) {
		ab->detect_enable = -1;
		usb_set_charger_detection_manually(ab, 0);
	}
	if (charger_detect_retry)
		usb_set_charger_detection_manually(ab, 0);
	
	if (abx500_get_register_interruptible(ab->dev, AB8500_INTERRUPT, AB8500_IT_SOURCE2_REG, &vbus) < 0)
		printk(KERN_ERR  "[USB] link status Read IT 2 failed\n");
	vbus = !!(vbus & AB8500_SRC_INT_USB_DEVICE);
	abx500_get_register_interruptible(ab->dev,
			AB8500_USB,
			AB8505_USB_LINE_STAT_REG,
			&reg);

	lsts = (reg >> 3) & 0x1F;
	stm_usb_link_curr_state = (enum ab8500_usb_link_status) lsts;
	printk(KERN_INFO "[USB] 8505 Link status %d vbus %d mode %d\n", lsts, vbus,ab->mode);

	link_status_workaround(ab, lsts);
	
	if ((vbus && lsts == USB_LINK_NOT_CONFIGURED) || (!vbus && lsts == USB_LINK_DEDICATED_CHG) ) {
		printk(KERN_INFO "[USB] abnormal vbus and link status : vbus %d, link status%d\n",vbus,lsts);

		
		abx500_get_register_interruptible(ab->dev, AB8500_USB, AB8500_USB_PHY_CTRL_REG, &UsbPhyCtrl);
		printk(KERN_INFO "[USB] UsbPhyCtrl: %x\n", UsbPhyCtrl);

		printk(KERN_INFO "[USB] workaround trigger: %d\n", charger_detect_retry);
		if (charger_detect_retry++ < CHARGER_REDETECT_MAX_RETRY) {
			usb_set_charger_detection_manually(ab, 1);
			schedule_delayed_work(&ab->dwork, HZ*2);
			atomic_set(&ab->check_flag, 0);
			return 0;
		}
		
	} else
		charger_detect_retry = 0;

	if (lsts == oldLinkstatus  && !USB_disabled) {
		
		printk(KERN_INFO  "[USB] ignore same link status old %d new %d\n", lsts, oldLinkstatus);
		atomic_set(&ab->check_flag, 0);
		return 0;
	} else
		oldLinkstatus = lsts;
		switch (lsts) {
		case USB_LINK_ACA_RID_B:
			event = USB_EVENT_RIDB;
		case USB_LINK_NOT_CONFIGURED:
		case USB_LINK_NOT_VALID_LINK:

		
			if (ab->mode == USB_PERIPHERAL && is_prepare == true) {
				atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_CLEAN, &ab->vbus_draw);
				is_prepare = false;
			}
			ab->mode = USB_IDLE;
			ab->otg.default_a = false;
			ab->vbus_draw = 0;
			if (event != USB_EVENT_RIDB)
				event = USB_EVENT_NONE;
			break;
		case USB_LINK_ACA_RID_C_NM:
		case USB_LINK_ACA_RID_C_HS:
		case USB_LINK_ACA_RID_C_HS_CHIRP:
			event = USB_EVENT_RIDC;
		case USB_LINK_STD_HOST_NC:
		case USB_LINK_STD_HOST_C_NS:
		case USB_LINK_STD_HOST_C_S:
		case USB_LINK_RESERVED:
		case USB_LINK_HOST_CHG_NM:
		case USB_LINK_HOST_CHG_HS:
		case USB_LINK_HOST_CHG_HS_CHIRP:
			if (USB_disabled) {
				if(ab->mode != USB_IDLE) {
					ab->mode = USB_IDLE;
					atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_DISABLED, &ab->vbus_draw);
					ab8500_usb_peri_phy_dis(ab);
					atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_DIS_CLK, &ab->vbus_draw);
					is_prepare = false;
				}
				break;
			}
			if (ab->mode == USB_HOST) {
				ab->mode = USB_PERIPHERAL;
				ab8500_usb_host_phy_dis(ab);
				is_prepare = true; 
				ab8500_usb_peri_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);


			}
			if (ab->mode == USB_IDLE) {
				ab->mode = USB_PERIPHERAL;
				ab8500_usb_peri_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
				is_prepare = true; 

			}
			if (event != USB_EVENT_RIDC)
				event = USB_EVENT_VBUS;
			break;

		case USB_LINK_ACA_RID_A:
			event = USB_EVENT_RIDA;
		case USB_LINK_HM_IDGND:
			if (ab->mode == USB_PERIPHERAL) {
				ab->mode = USB_HOST;
				ab8500_usb_peri_phy_dis(ab);
				is_prepare = true; 
				ab8500_usb_host_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
			}
			if (ab->mode == USB_IDLE) {
				ab->mode = USB_HOST;
				ab8500_usb_host_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
				is_prepare = true; 

			}
			ab->otg.default_a = true;
			if (event != USB_EVENT_RIDA)
				event = USB_EVENT_ID;
			atomic_notifier_call_chain(&ab->otg.notifier,
					event,
					&ab->vbus_draw);
			break;

		case USB_LINK_DEDICATED_CHG:
			
			ab->mode = USB_DEDICATED_CHG;
			event = USB_EVENT_CHARGER;
			atomic_notifier_call_chain(&ab->otg.notifier,
					event,
					&ab->vbus_draw);
			break;
		case USB_LINK_STD_UPSTREAM_NO_IDGNG_NO_VBUS_8505:
			if (ab->mode == USB_HOST) {
				atomic_notifier_call_chain(&ab->otg.notifier, USB_EVENT_NONE, &ab->vbus_draw);
				ab->mode = USB_IDLE;
				printk("[USB]USB_LINK_STD_UPSTREAM_NO_IDGNG_NO_VBUS_8505 out\n");
			}
			break;
		case USB_LINK_STD_UPSTREAM_8505:
			if(USB_disabled) {
				atomic_notifier_call_chain(&ab->otg.notifier, USB_EVENT_OTG_DIS, &ab->vbus_draw);
				atomic_notifier_call_chain(&ab->otg.notifier, USB_EVENT_NONE, &ab->vbus_draw);
				ab->mode = USB_IDLE;
			}
			break;
		}

	atomic_set(&ab->check_flag, 0);
	return 0;
}



static int ab8500_usb_link_status_update(struct ab8500_usb *ab)
{
	u8 reg, vbus;
	u8 UsbPhyCtrl;
	static s8 oldLinkstatus = -1;
	enum ab8500_usb_link_status lsts;
	enum usb_xceiv_events event;

	if (ab->detect_enable ==  0) {
		
		printk(KERN_INFO  "[USB] musb driver is not ready, ignore %s\n",__func__);
		return 0;
	} else if (ab->detect_enable == 1) {
		ab->detect_enable = -1;
		usb_set_charger_detection_manually(ab, 0);
	}

	if (charger_detect_retry)
		usb_set_charger_detection_manually(ab, 0);

	
	if (abx500_get_register_interruptible(ab->dev, AB8500_INTERRUPT, AB8500_IT_SOURCE2_REG, &vbus) < 0)
		printk(KERN_ERR  "[USB] link status Read IT 2 failed\n");
	vbus = !!(vbus & AB8500_SRC_INT_USB_DEVICE);
	abx500_get_register_interruptible(ab->dev,
			AB8500_USB,
			AB8500_USB_LINE_STAT_REG,
			&reg);

	lsts = (reg >> 3) & 0x0F;
	stm_usb_link_curr_state = (enum ab8500_usb_link_status) lsts;
	printk(KERN_INFO "[USB] 8500 Link status %d vbus %d\n", lsts, vbus);

	link_status_workaround(ab, lsts);
	
	if ((vbus && lsts == USB_LINK_NOT_CONFIGURED) || (!vbus && lsts == USB_LINK_DEDICATED_CHG) ) {
		printk(KERN_INFO "[USB] abnormal vbus and link status : %d,%d\n",vbus,lsts);

		
		abx500_get_register_interruptible(ab->dev, AB8500_USB, AB8500_USB_PHY_CTRL_REG, &UsbPhyCtrl);
		printk(KERN_INFO "[USB] UsbPhyCtrl: %x\n", UsbPhyCtrl);

		printk(KERN_INFO "[USB] workaround trigger: %d\n", charger_detect_retry);
		if (charger_detect_retry++ < CHARGER_REDETECT_MAX_RETRY) {
			usb_set_charger_detection_manually(ab, 1);
			schedule_delayed_work(&ab->dwork, HZ*2);
			atomic_set(&ab->check_flag, 0);
			return 0;
		}
		
	} else
		charger_detect_retry = 0;
	if (lsts == oldLinkstatus && !USB_disabled) {
		
		printk(KERN_INFO  "[USB] ignore same link status old %d new %d\n", lsts, oldLinkstatus);
		atomic_set(&ab->check_flag, 0);
		return 0;
	} else
		oldLinkstatus = lsts;
		switch (lsts) {
		case USB_LINK_ACA_RID_B:
			event = USB_EVENT_RIDB;
		case USB_LINK_NOT_CONFIGURED:
		case USB_LINK_NOT_VALID_LINK:
		#if 0
			if (ab->mode == USB_PERIPHERAL)
				atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_CLEAN,
						   &ab->vbus_draw);
		#else 
			if (ab->mode == USB_PERIPHERAL && is_prepare == true) {
				atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_CLEAN, &ab->vbus_draw);
				is_prepare = false;
			}
		#endif 
			ab->mode = USB_IDLE;
			ab->otg.default_a = false;
			ab->vbus_draw = 0;
			if (event != USB_EVENT_RIDB)
				event = USB_EVENT_NONE;
			break;
		case USB_LINK_ACA_RID_C_NM:
		case USB_LINK_ACA_RID_C_HS:
		case USB_LINK_ACA_RID_C_HS_CHIRP:
			event = USB_EVENT_RIDC;
		case USB_LINK_STD_HOST_NC:
		case USB_LINK_STD_HOST_C_NS:
		case USB_LINK_STD_HOST_C_S:
		case USB_LINK_RESERVED:
		case USB_LINK_HOST_CHG_NM:
		case USB_LINK_HOST_CHG_HS:
		case USB_LINK_HOST_CHG_HS_CHIRP:
			if (USB_disabled) {
				if(ab->mode != USB_IDLE) {
					ab->mode = USB_IDLE;
					atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_DISABLED, &ab->vbus_draw);
					ab8500_usb_peri_phy_dis(ab);
					atomic_notifier_call_chain(&ab->otg.notifier,
						   USB_EVENT_DIS_CLK, &ab->vbus_draw);
					is_prepare = false;
				}
				break;
			}
			if (ab->mode == USB_HOST) {
				ab->mode = USB_PERIPHERAL;
				ab8500_usb_host_phy_dis(ab);
				is_prepare = true; 
				ab8500_usb_peri_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
			}
			if (ab->mode == USB_IDLE) {
				ab->mode = USB_PERIPHERAL;
				ab8500_usb_peri_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
				is_prepare = true; 
			}
			if (event != USB_EVENT_RIDC)
				event = USB_EVENT_VBUS;
			break;

		case USB_LINK_ACA_RID_A:
			event = USB_EVENT_RIDA;
		case USB_LINK_HM_IDGND:
			if (ab->mode == USB_PERIPHERAL) {
				ab->mode = USB_HOST;
				ab8500_usb_peri_phy_dis(ab);
				is_prepare = true; 
				ab8500_usb_host_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
			}
			if (ab->mode == USB_IDLE) {
				ab->mode = USB_HOST;
				is_prepare = true; 
				ab8500_usb_host_phy_en(ab);
				atomic_notifier_call_chain(&ab->otg.notifier,
							   USB_EVENT_PREPARE,
							   &ab->vbus_draw);
			}
			ab->otg.default_a = true;
			if (event != USB_EVENT_RIDA)
				event = USB_EVENT_ID;
			atomic_notifier_call_chain(&ab->otg.notifier,
					event,
					&ab->vbus_draw);
			break;

		case USB_LINK_DEDICATED_CHG:
			
			ab->mode = USB_DEDICATED_CHG;
			event = USB_EVENT_CHARGER;
			atomic_notifier_call_chain(&ab->otg.notifier,
					event,
					&ab->vbus_draw);
			break;
		}

	atomic_set(&ab->check_flag, 0);
	return 0;
}


static int abx500_usb_link_status_update(struct ab8500_usb *ab)
{
	int ret = 0;
	if (is_ab8500(ab->ab8500)) {
		ret = ab8500_usb_link_status_update(ab);
	} else if (is_ab8505(ab->ab8500)) {
		ret = ab8505_usb_link_status_update(ab);
	} else {
		ret = ab8500_usb_link_status_update(ab);
	}
	return ret;
}

static void ab8500_check_link_status_delayed_work(struct work_struct *work)
{
	struct delayed_work *dwork = to_delayed_work(work);
	struct ab8500_usb *ab = container_of(dwork, struct ab8500_usb, checkwork);

	if (atomic_read(&ab->check_flag) == 1 && !USB_disabled)
		schedule_delayed_work(&ab->dwork, 0);
}
static void ab8500_usb_delayed_work(struct work_struct *work)
{
	struct delayed_work *dwork = to_delayed_work(work);
	struct ab8500_usb *ab = container_of(dwork, struct ab8500_usb, dwork);

	abx500_usb_link_status_update(ab);
}

static irqreturn_t ab8500_usb_vbus_rise_irq(int irq, void *data)
{
	struct ab8500_usb *ab = (struct ab8500_usb *) data;
	unsigned int val;

	if (irq == ab->irq_num_vbus_rise)
		printk(KERN_INFO "[USB]irq VBUS_DET_R\n");

	val = jiffies - musb_vbus_f_time;

	if (val < HZ/100 && val > 0) {
		printk(KERN_INFO "%s, VBUS bouncing\n", __func__);
		return IRQ_HANDLED;
	}
#ifndef CONFIG_MACH_CSNDUG
	atomic_set(&ab->check_flag, 1);
	if(!USB_disabled)
		schedule_delayed_work(&ab->checkwork, 2 * HZ);
#endif
	return IRQ_HANDLED;
}


static irqreturn_t ab8500_usb_disconnect_irq(int irq, void *data)
{
	struct ab8500_usb *ab = (struct ab8500_usb *) data;
	enum usb_xceiv_events event = USB_EVENT_NONE;

	if (irq == ab->irq_num_id_fall) {
		printk(KERN_INFO "[USB]irq ID_WAKEUP_F mode %d\n",ab->mode);
		return IRQ_HANDLED;
	} else if (irq == ab->irq_num_vbus_fall) {
		printk(KERN_INFO "[USB]irq VBUS_DET_F mode %d\n",ab->mode);
	}

	
	if (is_prepare == true) {
		atomic_notifier_call_chain(&ab->otg.notifier,
				USB_EVENT_CLEAN, &ab->vbus_draw);
		is_prepare = false;
	}
	

	
	if (ab->mode == USB_HOST) {
		ab->otg.default_a = false;
		ab->vbus_draw = 0;
		
		ab8500_usb_host_phy_dis(ab);
	} else if (ab->mode == USB_PERIPHERAL) {
		atomic_notifier_call_chain(&ab->otg.notifier,
				event, &ab->vbus_draw);
		ab8500_usb_peri_phy_dis(ab);
	}
	else if (is_ab8500_2p0(ab->ab8500)) {
		if (ab->mode == USB_DEDICATED_CHG) {
			ab8500_usb_wd_linkstatus(ab, AB8500_BIT_PHY_CTRL_DEVICE_EN);
			abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_DEVICE_EN,
				0);
		}
	}
	ab->mode = USB_IDLE;
#ifndef CONFIG_MACH_CSNDUG
	atomic_set(&ab->check_flag, 1);
	schedule_delayed_work(&ab->checkwork, 2 * HZ);
#endif
	return IRQ_HANDLED;
}

static irqreturn_t ab8500_usb_v20_link_status_irq(int irq, void *data)
{
	struct ab8500_usb *ab = (struct ab8500_usb *) data;
	if (irq == ab->irq_num_link_status)
		printk(KERN_INFO "[USB]irq USB_LINK_STATUS\n");
	if(!USB_disabled)
		schedule_delayed_work(&ab->dwork, 0);
	return IRQ_HANDLED;
}

static irqreturn_t ab8500_usb_id_raise_irq(int irq, void *data)
{
	struct ab8500_usb *ab = (struct ab8500_usb *) data;
	printk("[USB]%s flag %d\n",__func__,ab->charging_detection_done);
	if (!ab->charging_detection_done) {
		ab8500_usb_wd_workaround(ab);

		abx500_set_register_interruptible(ab->dev,
			AB8500_USB,
			AB8500_USB_LINE_CTRL2_REG,
			AB8500_USB_CHARGER_DETECTION_ENABLE);

		abx500_set_register_interruptible(ab->dev,
			AB8500_USB,
			0x83,
			0);
		abx500_set_register_interruptible(ab->dev,
				AB8500_USB,
				0x89,
				0x05);

		ab->detect_enable = 1;
		ab->charging_detection_done = true ;
	}

	return IRQ_HANDLED;
}

static void ab8500_usb_phy_disable_work(struct work_struct *work)
{
	struct ab8500_usb *ab = container_of(work, struct ab8500_usb,
						phy_dis_work);

	if (!ab->otg.host)
		ab8500_usb_host_phy_dis(ab);

	if (!ab->otg.gadget)
		ab8500_usb_peri_phy_dis(ab);

}

static unsigned ab8500_eyediagram_workaroud(struct ab8500_usb *ab, unsigned mA)
{
	if (is_ab8500_2p0_or_earlier(ab->ab8500))
		if (mA > 100)
			mA = 100;

	return mA;
}

#ifdef CONFIG_USB_OTG_20
static int ab8500_usb_start_srp(struct otg_transceiver *otg, unsigned mA)
{
	struct ab8500_usb *ab;
	if (!otg)
		return -ENODEV;

	ab = xceiv_to_ab(otg);
	ab8500_usb_peri_phy_en(ab);
	atomic_notifier_call_chain(&ab->otg.notifier,
				   USB_EVENT_PREPARE,
				   &ab->vbus_draw);
	is_prepare = true; 

	return 0;
}
#endif

static int ab8500_usb_set_power(struct otg_transceiver *otg, unsigned mA)
{
	struct ab8500_usb *ab;

	if (!otg)
		return -ENODEV;

	ab = xceiv_to_ab(otg);

	mA = ab8500_eyediagram_workaroud(ab, mA);

	ab->vbus_draw = mA;

	atomic_notifier_call_chain(&ab->otg.notifier,
				USB_EVENT_VBUS, &ab->vbus_draw);
	return 0;
}

static int ab8500_usb_set_suspend(struct otg_transceiver *x, int suspend)
{
	
	return 0;
}

static int ab8500_usb_set_peripheral(struct otg_transceiver *otg,
		struct usb_gadget *gadget)
{
	struct ab8500_usb *ab;

	if (!otg)
		return -ENODEV;

	ab = xceiv_to_ab(otg);

	ab->otg.gadget = gadget;
	if (!gadget)
		schedule_work(&ab->phy_dis_work);
	else {
	
		schedule_delayed_work(&ab->dwork, ab->link_status_wait);
	}

	return 0;
}

static int ab8500_usb_set_host(struct otg_transceiver *otg,
					struct usb_bus *host)
{
	struct ab8500_usb *ab;

	if (!otg)
		return -ENODEV;

	ab = xceiv_to_ab(otg);

	ab->otg.host = host;

	if (!host)
		schedule_work(&ab->phy_dis_work);
	else {
		schedule_delayed_work(&ab->dwork, ab->link_status_wait);
	}

	return 0;
}


static const char *event_string(enum usb_otg_event event)
{
	switch (event) {
	case OTG_EVENT_DEV_CONN_TMOUT:
		return "DEV_CONN_TMOUT";
	case OTG_EVENT_NO_RESP_FOR_HNP_ENABLE:
		return "NO_RESP_FOR_HNP_ENABLE";
	case OTG_EVENT_HUB_NOT_SUPPORTED:
		return "HUB_NOT_SUPPORTED";
	case OTG_EVENT_DEV_NOT_SUPPORTED:
		return "DEV_NOT_SUPPORTED";
	case OTG_EVENT_HNP_FAILED:
		return "HNP_FAILED";
	case OTG_EVENT_NO_RESP_FOR_SRP:
		return "NO_RESP_FOR_SRP";
	case OTG_EVENT_INSUFFICIENT_POWER:
		return "DEV_NOT_SUPPORTED";
	default:
		return "UNDEFINED";
	}
}

static int ab8500_usb_send_event(struct otg_transceiver *otg, int event)
{
	char module_name[16];
	char udev_event[128];
	char *envp[] = { module_name, udev_event, NULL };
	int ret = 0;

	printk(KERN_INFO "[USB]sending %s event\n", event_string(event));
	switch (event) {
		case OTG_EVENT_INSUFFICIENT_POWER:
		case OTG_EVENT_DEV_NOT_SUPPORTED:
			snprintf(module_name, 16, "MODULE=%s", "ab8500-usb");
			snprintf(udev_event, 128, "EVENT=%s", event_string(event));
			ret = kobject_uevent_env(&otg->dev->kobj, KOBJ_CHANGE, envp);

			if (ret < 0)
				printk(KERN_WARNING "[USB] uevent sending failed with ret = %d\n", ret);

			break;
		default:
			break;
	}
	return ret;
}

static int ab8500_usb_boot_detect(struct ab8500_usb *ab)
{
	
	abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_DEVICE_EN,
				AB8500_BIT_PHY_CTRL_DEVICE_EN);

	udelay(100);

	abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_DEVICE_EN,
				0);

	abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_HOST_EN,
				AB8500_BIT_PHY_CTRL_HOST_EN);

	udelay(100);

	abx500_mask_and_set_register_interruptible(ab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_BIT_PHY_CTRL_HOST_EN,
				0);

	return 0;
}

static void ab8500_usb_regulator_put(struct ab8500_usb *ab)
{

	if (ab->v_ape)
		regulator_put(ab->v_ape);

	if (ab->v_ulpi)
		regulator_put(ab->v_ulpi);

	if (ab->v_musb)
		regulator_put(ab->v_musb);
}

static int ab8500_usb_regulator_get(struct ab8500_usb *ab)
{
	int err;

	ab->v_ape = regulator_get(ab->dev, "v-ape");
	if (IS_ERR(ab->v_ape)) {
		dev_err(ab->dev, "Could not get v-ape supply\n");
		err = PTR_ERR(ab->v_ape);
		return err;
	}

	ab->v_ulpi = regulator_get(ab->dev, "vddulpivio18");
	if (IS_ERR(ab->v_ulpi)) {
		dev_err(ab->dev, "Could not get vddulpivio18 supply\n");
		err = PTR_ERR(ab->v_ulpi);
		return err;
	}

	ab->v_musb = regulator_get(ab->dev, "musb_1v8");
	if (IS_ERR(ab->v_musb)) {
		dev_err(ab->dev, "Could not get musb_1v8 supply\n");
		err = PTR_ERR(ab->v_musb);
		return err;
	}

	return 0;
}

void ab8500_otg_set_disable_usb(int disable_usb, struct ab8500_usb *ab)
{
	USB_disabled = disable_usb;
	schedule_delayed_work(&gab->dwork, 0);
}


static void ab8500_usb_irq_free(struct ab8500_usb *ab)
{
	if (ab->irq_num_id_rise)
		free_irq(ab->irq_num_id_rise, ab);

	if (ab->irq_num_id_fall)
		free_irq(ab->irq_num_id_fall, ab);

	if (ab->irq_num_vbus_rise)
		free_irq(ab->irq_num_vbus_rise, ab);

	if (ab->irq_num_vbus_fall)
		free_irq(ab->irq_num_vbus_fall, ab);

	if (ab->irq_num_link_status)
		free_irq(ab->irq_num_link_status, ab);
}

static int ab8500_usb_irq_setup(struct platform_device *pdev,
				struct ab8500_usb *ab)
{
	int err;
	int irq;

	if (!is_ab8500_1p0_or_earlier(ab->ab8500)) {
		irq = platform_get_irq_byname(pdev, "USB_LINK_STATUS");
		if (irq < 0) {
			err = irq;
			dev_err(&pdev->dev, "Link status irq not found\n");
			goto irq_fail;
		}

		err = request_threaded_irq(irq, NULL,
			ab8500_usb_v20_link_status_irq,
			IRQF_NO_SUSPEND | IRQF_SHARED,
			"usb-link-status", ab);
		if (err < 0) {
			dev_err(ab->dev,
				"request_irq failed for link status irq\n");
			return err;
		}
		ab->irq_num_link_status = irq;
	}

	irq = platform_get_irq_byname(pdev, "ID_WAKEUP_F");
	if (irq < 0) {
		err = irq;
		dev_err(&pdev->dev, "ID fall irq not found\n");
		return ab->irq_num_id_fall;
	}
	err = request_threaded_irq(irq, NULL,
		ab8500_usb_disconnect_irq,
		IRQF_NO_SUSPEND | IRQF_SHARED,
		"usb-id-fall", ab);
	if (err < 0) {
		dev_err(ab->dev, "request_irq failed for ID fall irq\n");
		goto irq_fail;
	}
	ab->irq_num_id_fall = irq;

	irq = platform_get_irq_byname(pdev, "VBUS_DET_R");
	if (irq < 0) {
		err = irq;
		dev_err(&pdev->dev, "VBUS rise irq not found\n");
		goto irq_fail;
	}
	err = request_threaded_irq(irq, NULL,
		ab8500_usb_vbus_rise_irq,
		IRQF_NO_SUSPEND | IRQF_SHARED,
		"usb-vbus-rise", ab);
	if (err < 0) {
		dev_err(ab->dev, "request_irq failed for Vbus rise irq\n");
		goto irq_fail;
	}
	ab->irq_num_vbus_rise = irq;
	irq = platform_get_irq_byname(pdev, "VBUS_DET_F");
	if (irq < 0) {
		err = irq;
		dev_err(&pdev->dev, "VBUS fall irq not found\n");
		goto irq_fail;
	}
	err = request_threaded_irq(irq, NULL,
		ab8500_usb_disconnect_irq,
		IRQF_NO_SUSPEND | IRQF_SHARED,
		"usb-vbus-fall", ab);
	if (err < 0) {
		dev_err(ab->dev, "request_irq failed for Vbus fall irq\n");
		goto irq_fail;
	}
	ab->irq_num_vbus_fall = irq;

	irq = platform_get_irq_byname(pdev, "ID_WAKEUP_R");
	if (irq < 0) {
		err = irq;
		dev_err(&pdev->dev, "ID raise irq failed\n");
		return irq;
	}
	err = request_threaded_irq(irq, NULL,
			ab8500_usb_id_raise_irq,
			IRQF_NO_SUSPEND | IRQF_SHARED,
			"usb-id-raise", ab);
	 if (err < 0) {
		dev_err(ab->dev, "request_irq failed for id raise irq\n");
		goto irq_fail;
	}

	return 0;

irq_fail:
	ab8500_usb_irq_free(ab);
	return err;
}

static ssize_t show_usb_phy_setting(struct device *dev, struct device_attribute *attr, char *buf)
{
	u8 phytune;
	unsigned length = 0;
	int i, ret;

	for (i = 1; i < 10; i++) {
		ret = abx500_get_register_interruptible(gab->dev, 0x12, i, &phytune);
		if (ret < 0) {
			printk(KERN_INFO "%s: fail to get phy addr=0x%08x",
				    __func__, i);
			break;
		}
		length += sprintf(buf + length, "0x%02x = 0x%x\n", i, phytune);
	}
	return length;
}
static ssize_t store_usb_phy_setting(struct device *dev, struct device_attribute *attr, const char *buf, size_t count)
{
	char *token[10];
	unsigned long reg, value;
	int i, ret;

	printk(KERN_INFO "%s\n", buf);
	for (i = 0; i < 2; i++)
		token[i] = strsep((char **)&buf, " ");

	ret = strict_strtoul(token[0], 16, &reg);
	ret = strict_strtoul(token[1], 16, &value);

	
	ret = abx500_set_register_interruptible(gab->dev,
					AB8500_DEVELOPMENT,
					AB8500_BANK12_ACCESS,
					0x01);

	ret = abx500_set_register_interruptible(gab->dev,
					AB8500_DEBUG,
					reg,
					value);

	
	ret = abx500_set_register_interruptible(gab->dev,
					AB8500_DEVELOPMENT,
					AB8500_BANK12_ACCESS,
					0x00);

	printk(KERN_INFO "Set reg 0x%x =0x%x\n", (u32)reg, (u32)value);

	return 0;
}

static DEVICE_ATTR(usb_phy_setting, 0664, show_usb_phy_setting, store_usb_phy_setting);
static ssize_t
serial_number_show(struct device *dev,
			struct device_attribute *attr, char *buf)
{
#if 0
	u32 bufer[5];
	void __iomem *backup_ram = NULL;

	backup_ram = ioremap(PUBLIC_ID_BACKUPRAM1, 0x14);

	if (backup_ram) {
		bufer[0] = readl(backup_ram);
		bufer[1] = readl(backup_ram + 4);
		bufer[2] = readl(backup_ram + 8);
		bufer[3] = readl(backup_ram + 0x0c);
		bufer[4] = readl(backup_ram + 0x10);

		snprintf(buf, MAX_USB_SERIAL_NUMBER_LEN+1,
				"%.8X%.8X%.8X%.8X%.8X",
			bufer[0], bufer[1], bufer[2], bufer[3], bufer[4]);

		iounmap(backup_ram);
	} else
			dev_err(dev, "$$\n");

	return strlen(buf);
#else 
	return snprintf(buf, strlen(board_serialno()) + 1, "%s", board_serialno());
#endif 
}

static DEVICE_ATTR(serial_number, 0644, serial_number_show, NULL);

static ssize_t
boot_time_device_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct ab8500_usb *ab = dev_get_drvdata(dev);
	u8 val = ab->sysfs_flag;

	snprintf(buf, 2, "%d", val);
	printk("[USB]%s\n",__func__);

	return strlen(buf);
}

static ssize_t
boot_time_device_store(struct device *dev, struct device_attribute *attr,
		const char *buf, size_t n)
{
	struct ab8500_usb *ab = dev_get_drvdata(dev);

	ab->sysfs_flag = false;
	abx500_usb_link_status_update(ab);
	printk("[USB]%s\n",__func__);

	return n;
}
static DEVICE_ATTR(boot_time_device, 0644,
			boot_time_device_show, boot_time_device_store);


static struct attribute *ab8500_usb_attributes[] = {
	&dev_attr_serial_number.attr,
	&dev_attr_boot_time_device.attr,
	&dev_attr_usb_phy_setting.attr,
	NULL
};
static const struct attribute_group ab8500_attr_group = {
	.attrs = ab8500_usb_attributes,
};

void udc_driver_ready(void)
{
	struct ab8500_usb	*ab = gab;
	printk(KERN_INFO  "[USB] %s\n",__func__);
	ab->detect_enable = -1;
}

static int ab8500_create_sysfsentries(struct ab8500_usb *ab)
{
	int err;

	err = sysfs_create_group(&ab->dev->kobj, &ab8500_attr_group);
	if (err)
		sysfs_remove_group(&ab->dev->kobj, &ab8500_attr_group);

	return err;
}

static int __devinit ab8500_usb_probe(struct platform_device *pdev)
{
	struct ab8500_usb	*ab;
	struct ab8500 *ab8500;
	struct ab8500_platform_data *ab8500_pdata =
				dev_get_platdata(pdev->dev.parent);
	int err;
	int rev;
	int ret = -1;
	int *seq;

	cp2_pincfg_usb_suspend();
	ab8500 = dev_get_drvdata(pdev->dev.parent);
	rev = abx500_get_chip_id(&pdev->dev);
	if (rev < 0) {
		dev_err(&pdev->dev, "Chip id read failed\n");
		return rev;
	}
	if (is_ab8500_1p1_or_earlier(ab8500)) {
		dev_err(&pdev->dev, "Unsupported AB8500 chip rev=%d\n", rev);
		return -ENODEV;
	}

	ab = kzalloc(sizeof *ab, GFP_KERNEL);
	if (!ab)
		return -ENOMEM;

	ab->dev			= &pdev->dev;
	ab->ab8500		= ab8500;
	ab->rev			= rev;
	ab->otg.dev		= ab->dev;
	ab->otg.label		= "ab8500";
	ab->otg.state		= OTG_STATE_B_IDLE;
	ab->otg.set_host	= ab8500_usb_set_host;
	ab->otg.set_peripheral	= ab8500_usb_set_peripheral;
	ab->otg.set_suspend	= ab8500_usb_set_suspend;
	ab->otg.set_power	= ab8500_usb_set_power;
	ab->otg.send_event = ab8500_usb_send_event;
#ifdef CONFIG_USB_OTG_20
	ab->otg.start_srp	= ab8500_usb_start_srp;
#endif
	ab->usb_gpio		=	ab8500_pdata->usb;
	atomic_set(&ab->check_flag, 0);
	ab->sysfs_flag = true;
	ab->power_clk_status = 0;
	ab->phy_init_seq = ((struct ab8500_platform_data *)ab8500->dev->platform_data)->phy_init_seq;
	gab = ab;

	platform_set_drvdata(pdev, ab);
	dev_set_drvdata(ab->dev, ab);
	ATOMIC_INIT_NOTIFIER_HEAD(&ab->otg.notifier);

	INIT_DELAYED_WORK(&ab->dwork, ab8500_usb_delayed_work);
	INIT_DELAYED_WORK(&ab->checkwork, ab8500_check_link_status_delayed_work);

	
	INIT_WORK(&ab->phy_dis_work, ab8500_usb_phy_disable_work);

	if (board_mfg_mode() == 5) 
		USB_disabled = 1;

	INIT_DELAYED_WORK_DEFERRABLE(&ab->work_usb_workaround,
							ab8500_usb_load);
	err = ab8500_usb_regulator_get(ab);
	if (err)
		goto fail0;

	ab->sysclk = clk_get(ab->dev, "sysclk");
	if (IS_ERR(ab->sysclk)) {
		err = PTR_ERR(ab->sysclk);
		goto fail1;
	}

	err = ab8500_usb_irq_setup(pdev, ab);
	if (err < 0)
		goto fail2;

	err = otg_set_transceiver(&ab->otg);
	if (err) {
		dev_err(&pdev->dev, "Can't register transceiver\n");
		goto fail3;
	}

	
	if (!is_ab8500_2p0_or_earlier(ab->ab8500)) {
		
		ret = abx500_set_register_interruptible(ab->dev,
							AB8500_DEVELOPMENT,
							AB8500_BANK12_ACCESS,
							0x01);
		if (ret < 0)
			printk(KERN_ERR "Failed to enable bank12"
						" access ret=%d\n", ret);
		if (ab->phy_init_seq) {
			seq = ab->phy_init_seq;
			while (seq[0] >= 0) {
				ret = abx500_set_register_interruptible(ab->dev,seq[0],seq[1],seq[2]);
				if (ret < 0)
					printk(KERN_ERR "[USB]Failed to set bank %x  register %x ret=%d\n",seq[0],seq[1] ,ret);
				else
					printk(KERN_INFO "[USB]Succeed to set bank %x  register %x value %x\n",seq[0],seq[1] ,seq[2]);
				seq+=3;
			}
		} else {
				ret = abx500_set_register_interruptible(ab->dev,
								AB8500_DEBUG,
								AB8500_USB_PHY_TUNE1,
								0xCF);
			if (ret < 0)
				printk(KERN_ERR "Failed to set PHY_TUNE1"
							" register ret=%d\n", ret);

				ret = abx500_set_register_interruptible(ab->dev,
								AB8500_DEBUG,
								AB8500_USB_PHY_TUNE2,
								0x00);
			if (ret < 0)
				printk(KERN_ERR "Failed to set PHY_TUNE2"
							" register ret=%d\n", ret);

				ret = abx500_set_register_interruptible(ab->dev,
								AB8500_DEBUG,
								AB8500_USB_PHY_TUNE3,
								0xF8);

			if (ret < 0)
				printk(KERN_ERR "Failed to set PHY_TUNE3"
							" regester ret=%d\n", ret);

		}
		
			ret = abx500_set_register_interruptible(ab->dev,
							AB8500_DEVELOPMENT,
							AB8500_BANK12_ACCESS,
							0x00);

		if (ret < 0)
			printk(KERN_ERR "Failed to switch bank12"
						" access ret=%d\n", ret);
	}
	
	ab8500_usb_wd_workaround(ab);

	err = ab->usb_gpio->get(ab->dev);
	if (err < 0)
		goto fail3;
	prcmu_qos_add_requirement(PRCMU_QOS_APE_OPP,
			(char *)dev_name(ab->dev), PRCMU_QOS_DEFAULT_VALUE);
	printk("[USB]revision 0x%2x driver initialized\n", ab->rev);

	prcmu_qos_add_requirement(PRCMU_QOS_ARM_KHZ, "usb",
				  PRCMU_QOS_DEFAULT_VALUE);
	wake_lock_init(&ab8500_musb_wakelock, WAKE_LOCK_SUSPEND, "h6sab-usb"); 


	err = ab8500_usb_boot_detect(ab);
	if (err < 0)
		goto fail3;

	err = ab8500_create_sysfsentries(ab);
	if (err)
		goto fail3;

	return 0;
fail3:
	ab8500_usb_irq_free(ab);
fail2:
	clk_put(ab->sysclk);
fail1:
	ab8500_usb_regulator_put(ab);
fail0:
	kfree(ab);
	return err;
}

static int __devexit ab8500_usb_remove(struct platform_device *pdev)
{
	struct ab8500_usb *ab = platform_get_drvdata(pdev);

	ab8500_usb_irq_free(ab);

	cancel_delayed_work_sync(&ab->dwork);

	cancel_work_sync(&ab->phy_dis_work);

	otg_set_transceiver(NULL);

	if (ab->mode == USB_HOST)
		ab8500_usb_host_phy_dis(ab);
	else if (ab->mode == USB_PERIPHERAL)
		ab8500_usb_peri_phy_dis(ab);

	clk_put(ab->sysclk);

	ab8500_usb_regulator_put(ab);

	ab->usb_gpio->put();
	platform_set_drvdata(pdev, NULL);

	kfree(ab);

	return 0;
}

static void ab8500_musb_shutdown(struct platform_device *pdev)
{
	musb_wa_for_reboot_with_dedicated_charger();
}
static struct platform_driver ab8500_usb_driver = {
	.probe		= ab8500_usb_probe,
	.remove		= __devexit_p(ab8500_usb_remove),
	.driver		= {
		.name	= "ab8500-usb",
		.owner	= THIS_MODULE,
		.shutdown	= ab8500_musb_shutdown,
	},
};

static int __init ab8500_usb_init(void)
{
	charger_detect_retry = 0;
	return platform_driver_register(&ab8500_usb_driver);
}
subsys_initcall(ab8500_usb_init);

static void __exit ab8500_usb_exit(void)
{
	platform_driver_unregister(&ab8500_usb_driver);
}
module_exit(ab8500_usb_exit);

MODULE_ALIAS("platform:ab8500_usb");
MODULE_AUTHOR("ST-Ericsson AB");
MODULE_DESCRIPTION("AB8500 usb transceiver driver");
MODULE_LICENSE("GPL");
void musb_wa_for_reboot_with_dedicated_charger(void)
{
	if ((gab->mode == USB_DEDICATED_CHG) ||
		((gab->mode == USB_PERIPHERAL) &&
		(stm_usb_link_curr_state == USB_LINK_NOT_CONFIGURED))) {

		if (wa_reboot_ac_flag)
			return;

		wa_reboot_ac_flag = 1;

		printk(KERN_INFO "%s():STE WA\n", __func__);
		abx500_set_register_interruptible(gab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_USB_HOST_ENABLE);

		udelay(100);

		abx500_set_register_interruptible(gab->dev,
				AB8500_USB,
				AB8500_USB_PHY_CTRL_REG,
				AB8500_USB_HOST_DISABLE);
	}
}
