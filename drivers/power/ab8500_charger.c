/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * Charger driver for AB8500
 *
 * License Terms: GNU General Public License v2
 * Author: Johan Palsson <johan.palsson@stericsson.com>
 * Author: Karl Komierowski <karl.komierowski@stericsson.com>
 * Author: Arun R Murthy <arun.murthy@stericsson.com>
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/completion.h>
#include <linux/regulator/consumer.h>
#include <linux/err.h>
#include <linux/workqueue.h>
#include <linux/kobject.h>
#include <linux/mfd/ab8500.h>
#include <linux/mfd/abx500.h>
#include <linux/mfd/abx500/ab8500-bm.h>
#include <linux/mfd/abx500/ab8500-gpadc.h>
#include <linux/mfd/abx500/ux500_chargalg.h>
#include <linux/usb/otg.h>
#include <linux/wakelock.h>
#include <linux/mutex.h>
#include <linux/time.h>
#include <linux/rtc.h>
#include <mach/board.h> 

#define NO_PW_CONN			0
#define AC_PW_CONN			1
#define USB_PW_CONN			2

#define MAIN_WDOG_ENA			0x01
#define MAIN_WDOG_KICK			0x02
#define MAIN_WDOG_DIS			0x00
#define CHARG_WD_KICK			0x01
#define MAIN_CH_ENA			0x01
#define MAIN_CH_NO_OVERSHOOT_ENA_N	0x02
#define USB_CH_ENA			0x01
#define USB_CHG_NO_OVERSHOOT_ENA_N	0x02
#define USB_CH_AUTO_IN_CURR_LIM_ENA	0x04
#define USB_CH_AUTO_IN_CURR_LIM_DIS 	0x00
#define MAIN_CH_DET			0x01
#define MAIN_CH_CV_ON			0x04
#define USB_CH_CV_ON			0x08
#define VBUS_DET_DBNC100		0x02
#define VBUS_DET_DBNC1			0x01
#define OTP_ENABLE_WD			0x01
#define VBUS_DROP_COUNT_RESET           0x01
#define USB_CH_DET                      0x01

#define MAIN_CH_INPUT_CURR_SHIFT	4
#define VBUS_IN_CURR_LIM_SHIFT		4

#define LED_INDICATOR_PWM_ENA		0x01
#define LED_INDICATOR_PWM_DIS		0x00
#define LED_IND_CUR_5MA			0x04
#define LED_INDICATOR_PWM_DUTY_252_256	0xBF

#define MAIN_CH_TH_PROT			0x02
#define VBUS_CH_NOK			0x08
#define USB_CH_TH_PROT			0x02
#define VBUS_OVV_TH			0x01
#define MAIN_CH_NOK			0x01
#define VBUS_DET			0x80

#define MAIN_CH_STATUS2_MAINCHGDROP		0x80
#define MAIN_CH_STATUS2_MAINCHARGERDETDBNC	0x40
#define USB_CH_VBUSDROP				0x40
#define USB_CH_VBUSDETDBNC			0x01

#define AB8500_USB_LINK_STATUS		0x78
#define AB8505_USB_LINK_STATUS          0xF8
#define AB8500_STD_HOST_SUSP		0x18

#define WD_TIMER			0x30 
#define WD_KICK_INTERVAL		(60 * HZ)

#define LOW_VOLT_REG			0x4E

#define STEP_UDELAY			1000

#define WAIT_FOR_USB_ENUMERATION	5 * 1000

#define CHARGER_STATUS_POLL 10 

#define CHG_WD_INTERVAL			(60 * HZ)

#define AB8500_SW_CONTROL_FALLBACK	0x03

enum ab8500_charger_link_status {
	USB_STAT_NOT_CONFIGURED,
	USB_STAT_STD_HOST_NC,
	USB_STAT_STD_HOST_C_NS,
	USB_STAT_STD_HOST_C_S,
	USB_STAT_HOST_CHG_NM,
	USB_STAT_HOST_CHG_HS,
	USB_STAT_HOST_CHG_HS_CHIRP,
	USB_STAT_DEDICATED_CHG,
	USB_STAT_ACA_RID_A,
	USB_STAT_ACA_RID_B,
	USB_STAT_ACA_RID_C_NM,
	USB_STAT_ACA_RID_C_HS,
	USB_STAT_ACA_RID_C_HS_CHIRP,
	USB_STAT_HM_IDGND,
	USB_STAT_RESERVED,
	USB_STAT_NOT_VALID_LINK,
	USB_STAT_PHY_EN,
	USB_STAT_SUP_NO_IDGND_VBUS,
	USB_STAT_SUP_IDGND_VBUS,
	USB_STAT_CHARGER_LINE_1,
	USB_STAT_CARKIT_1,
	USB_STAT_CARKIT_2,
	USB_STAT_ACA_DOCK_CHARGER,
};

enum ab8500_usb_state {
	AB8500_BM_USB_STATE_RESET_HS,	
	AB8500_BM_USB_STATE_RESET_FS,	
	AB8500_BM_USB_STATE_CONFIGURED,
	AB8500_BM_USB_STATE_SUSPEND,
	AB8500_BM_USB_STATE_RESUME,
	AB8500_BM_USB_STATE_MAX,
};

#define USB_CH_IP_CUR_LVL_0P05		50
#define USB_CH_IP_CUR_LVL_0P09		98
#define USB_CH_IP_CUR_LVL_0P19		193
#define USB_CH_IP_CUR_LVL_0P29		290
#define USB_CH_IP_CUR_LVL_0P38		380
#define USB_CH_IP_CUR_LVL_0P45		450
#define USB_CH_IP_CUR_LVL_0P5		500
#define USB_CH_IP_CUR_LVL_0P6		600
#define USB_CH_IP_CUR_LVL_0P7		700
#define USB_CH_IP_CUR_LVL_0P8		800
#define USB_CH_IP_CUR_LVL_0P9		900
#define USB_CH_IP_CUR_LVL_1P0		1000
#define USB_CH_IP_CUR_LVL_1P1		1100
#define USB_CH_IP_CUR_LVL_1P3		1300
#define USB_CH_IP_CUR_LVL_1P4		1400
#define USB_CH_IP_CUR_LVL_1P5		1500

#define VBAT_TRESH_IP_CUR_RED		3800

#if defined(CONFIG_MACH_CSNDUG)
#define USB_CH_OPT_CUR_MAX_LVL		USB_CH_IP_CUR_LVL_1P5 
#else
#define USB_CH_OPT_CUR_MAX_LVL		USB_CH_IP_CUR_LVL_1P0 
#endif

#define to_ab8500_charger_usb_device_info(x) container_of((x), \
	struct ab8500_charger, usb_chg)
#define to_ab8500_charger_ac_device_info(x) container_of((x), \
	struct ab8500_charger, ac_chg)

#define DRIVER_ZONE			"[BATT]" 

struct ab8500_charger_interrupts {
	char *name;
	irqreturn_t (*isr)(int irq, void *data);
};

struct ab8500_charger_info {
	int charger_connected;
	int charger_online;
	int charger_voltage;
	int cv_active;
	bool wd_expired;
	int charger_current;
};

struct ab8500_charger_event_flags {
	bool mainextchnotok;
	bool main_thermal_prot;
	bool usb_thermal_prot;
	bool vbus_ovv;
	bool usbchargernotok;
	bool chgwdexp;
	bool vbus_collapse;
	bool vbus_drop_end;
};

struct ab8500_charger_usb_state {
	bool usb_changed;
	int usb_current;
	enum ab8500_usb_state state;
	spinlock_t usb_lock;
};

struct ab8500_charger {
	struct device *dev;
	int max_usb_in_curr;
	int max_usb_out_curr; 
	int cable_type; 
	bool vbus_detected;
	bool vbus_detected_start;
	bool ac_conn;
	bool vddadc_en_ac;
	bool vddadc_en_usb;
	int vbat;
	int old_vbat;
	bool usb_device_is_unrecognised;
	bool autopower;
	bool smpl_workaround;
	int invalid_charger_detect_state;
	struct ab8500 *parent;
	struct ab8500_gpadc *gpadc;
	struct ab8500_charger_platform_data *pdata;
	struct ab8500_bm_data *bat;
	struct ab8500_charger_event_flags flags;
	struct ab8500_charger_usb_state usb_state;
	struct ux500_charger ac_chg;
	struct ux500_charger usb_chg;
	struct ab8500_charger_info ac;
	struct ab8500_charger_info usb;
	struct regulator *regu;
	struct workqueue_struct *charger_wq;
	struct workqueue_struct *reserved_link_status_wq; 
	struct delayed_work check_vbat_work;
	struct delayed_work check_hw_failure_work;
	struct delayed_work check_usbchgnotok_work;
	struct delayed_work kick_wd_work;
	struct delayed_work attach_work;
	struct delayed_work ac_charger_attached_work;
	struct delayed_work usb_charger_attached_work;
	struct delayed_work vbus_drop_end_work;
	struct delayed_work check_link_status_work; 
	struct work_struct ac_work;
	struct work_struct detect_usb_type_work;
	struct work_struct usb_link_status_work;
	struct work_struct usb_state_changed_work;
	struct work_struct reserved_link_status_work; 
	struct work_struct check_main_thermal_prot_work;
	struct work_struct check_usb_thermal_prot_work;
	struct work_struct notifier_work; 
	struct otg_transceiver *otg;
	struct notifier_block nb;
	struct wake_lock ac_charger_attached_wake_lock;
	struct wake_lock usb_charger_attached_wake_lock;
	struct mutex charger_attached_mutex;
	struct timer_list reserved_link_status_timer; 
};

enum charger_type_t {
	CHARGER_UNKNOWN = -1,
	CHARGER_BATTERY = 0,
	CHARGER_USB,
	CHARGER_AC,
	CHARGER_SUPER_AC
};

#if defined(CONFIG_MACH_CSNDUG)
#define USB_CH_IN_CUR_MAX_LVL_PHONE_CALL	300 
#else
#define USB_CH_IN_CUR_MAX_LVL_PHONE_CALL	200 
#endif
extern int htc_battery_get_charging_status(void); 
extern int htc_battery_get_full_level_flag(void); 
extern int htc_battery_get_temp(void); 
extern int htc_battery_get_low_high_temp_event(void); 
extern int htc_battery_get_phone_call_status(void); 

#define BATT_LOG(x...) do { \
struct timespec ts; \
struct rtc_time tm; \
getnstimeofday(&ts); \
rtc_time_to_tm(ts.tv_sec, &tm); \
printk(KERN_INFO "[BATT] " x); \
printk(" at %lld (%d-%02d-%02d %02d:%02d:%02d.%09lu UTC)\n", \
ktime_to_ns(ktime_get()), tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, \
tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec); \
} while (0)

#define BATT_ERR(x...) do { \
struct timespec ts; \
struct rtc_time tm; \
getnstimeofday(&ts); \
rtc_time_to_tm(ts.tv_sec, &tm); \
printk(KERN_ERR "[BATT] err:" x); \
printk(" at %lld (%d-%02d-%02d %02d:%02d:%02d.%09lu UTC)\n", \
ktime_to_ns(ktime_get()), tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, \
tm.tm_hour, tm.tm_min, tm.tm_sec, ts.tv_nsec); \
} while (0)

static struct ab8500_charger *static_di = NULL;
static int connect_type = CONNECT_TYPE_NONE; 

static enum power_supply_property ab8500_charger_ac_props[] = {
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_VOLTAGE_AVG,
	POWER_SUPPLY_PROP_CURRENT_NOW,
};

static enum power_supply_property ab8500_charger_usb_props[] = {
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_CURRENT_AVG,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_VOLTAGE_AVG,
	POWER_SUPPLY_PROP_CURRENT_NOW,
};

static int ab8500_charger_current_map[] = {
	100 ,
	200 ,
	300 ,
	400 ,
	500 ,
	600 ,
	700 ,
	800 ,
	900 ,
	1000 ,
	1100 ,
	1200 ,
	1300 ,
	1400 ,
	1500 ,
};

static int ab8500_current_to_regval(int curr)
{
	int i;

	if (curr < ab8500_charger_current_map[0])
		return 0;

	for (i = 0; i < ARRAY_SIZE(ab8500_charger_current_map); i++) {
		if (curr < ab8500_charger_current_map[i])
			return i - 1;
	}

	
	i = ARRAY_SIZE(ab8500_charger_current_map) - 1;
	if (curr == ab8500_charger_current_map[i])
		return i;
	else
		return -1;
}

static int ab8500_regval_to_current(u8 curr)
{
	if (curr < 16)
		return ab8500_charger_current_map[curr & 0xF];
	else
		return -1;
}

static u8 const_current = 0; 

static bool is_vbus_falling = false; 

#define NOTIFY_POWER    0x00000001
#define NOTIFY_DONE		0x0000		

static struct wake_lock vbus_wake_lock;

static int zcharge_enabled;
#if 0
static int htc_is_zcharge_enabled(void)
{
	return zcharge_enabled;
}
#endif

int htc_charger_is_vbus_present(void)
{
	return static_di->vbus_detected;
}
EXPORT_SYMBOL(htc_charger_is_vbus_present);

static int __init enable_zcharge_setup(char *str)
{
	int ret;
	long cal;

	
	ret = strict_strtol(str, 0, &cal);

	if (ret) {
		BATT_ERR("%s failed,", __func__);
		zcharge_enabled = 0;
		return 0;
	}

	zcharge_enabled = (int)cal;
	return 1;
}
__setup("enable_zcharge=", enable_zcharge_setup);

static int g_batt_id = 0;
static int __init enable_batt_id_setup(char *str)
{
	int ret;
	long cal;

	
	ret = strict_strtol(str, 0, &cal);

	if (ret) {
		BATT_ERR("%s failed,", __func__);
		g_batt_id = 0;
		return 0;
	}

	g_batt_id = (int)cal;

	return 1;
}
__setup("androidboot.battid=", enable_batt_id_setup);

static bool is_hv_batt = false;
static int __init HV_batt_setup(char *str)
{
	int ret;
	long cal;

	is_hv_batt = (!strcmp(str, "PASS")) ? true : false;

	return 1;
}
__setup("androidboot.dq=", HV_batt_setup);

bool htc_battery_is_HV_batt(void)
{
	return is_hv_batt;
}
EXPORT_SYMBOL(htc_battery_is_HV_batt);


static int htc_is_cable_in(void)
{
#if 0 
	if (!htc_batt_info.update_time) {
		BATT_ERR("%s: battery driver hasn't been initialized yet.", __func__);
		return -EINVAL;
	}
	return (htc_batt_info.rep.charging_source != CHARGER_BATTERY) ? 1 : 0;
#else
	struct ab8500_charger *di = static_di;

	return ((di->ac.charger_connected) || 	(di->usb.charger_connected)) ? 1 : 0;
#endif
}

static int __htc_power_policy(void)
{
	if (!zcharge_enabled)
		return 0;

	if (htc_is_cable_in())
		return 1;

	return 0;
}

#if 0
static int htc_power_policy(struct notifier_block *nfb,
		unsigned long action, void *ignored)
{
	int rc;
	switch (action) {
	case NOTIFY_POWER:
		BATT_LOG("%s: enter.", __func__);
		rc = __htc_power_policy();
		if (rc)
			return NOTIFY_STOP;
		else
			return NOTIFY_OK;
	}
	return NOTIFY_DONE; 
}
#endif

static void update_wake_lock(int status)
{
	if (status & CHARGER_USB) {
		wake_lock(&vbus_wake_lock);
	} else if (__htc_power_policy()) {
		
		wake_lock(&vbus_wake_lock);
	} else {
		wake_lock_timeout(&vbus_wake_lock, HZ * 5);
	}
}

int htc_charger_is_usb_online(void)
{
	return static_di->usb.charger_online;
}
EXPORT_SYMBOL(htc_charger_is_usb_online);

int htc_charger_is_ac_online(void)
{
	return static_di->ac.charger_online;
}
EXPORT_SYMBOL(htc_charger_is_ac_online);

#define NUM_REG	7
#if defined(CONFIG_MACH_CSNDUG)
#define NUM_REG_8505 1
#endif
void htc_dump_reg(struct device *dev)
{
#if 1
	static u8 reg[NUM_REG][2] = {
		{ AB8500_CHARGER, AB8500_CH_USBCH_STAT1_REG },
		{ AB8500_CHARGER, AB8500_CH_USBCH_STAT2_REG },
		{ AB8500_CHARGER, AB8500_CH_VOLT_LVL_REG },
		{ AB8500_CHARGER, AB8500_CH_OPT_CRNTLVL_REG },
		{ AB8500_CHARGER, AB8500_USBCH_IPT_CRNTLVL_REG },
		{ AB8500_CHARGER, AB8500_USBCH_OPT_CRNTLIM_REG },
		{ AB8500_USB, AB8500_USB_LINE_STAT_REG },
	};
	
#if defined(CONFIG_MACH_CSNDUG)
	static u8 reg_8505[NUM_REG_8505][2] = {
		{ AB8500_USB, AB8500_USB_LINK1_STAT_REG},
	};
#endif
	
	u8 reg_value = 0;
	u8 i = 0;
	int ret;

	for (i = 0; i < NUM_REG; i++) {
		ret = abx500_get_register_interruptible(dev,
							reg[i][0],
							reg[i][1],
							&reg_value);

		if (ret < 0)
			BATT_ERR("dump_reg, read failed, [0x%04X], ret = %d, line = %d",
				(reg[i][0] << 8) | reg[i][1], ret, __LINE__);
		else
			printk("[BATT] [0x%04X] = 0x%02X\n", (reg[i][0] << 8) | reg[i][1], reg_value);

		mdelay(1);
	}

	
#if defined(CONFIG_MACH_CSNDUG)
	for (i = 0; i < NUM_REG_8505; i++) {
		ret = abx500_get_register_interruptible(dev,
				reg_8505[i][0],
				reg_8505[i][1],
				&reg_value);

		if (ret < 0)
			BATT_ERR("dump_reg, read failed, [0x%04X], ret = %d, line = %d",
				(reg_8505[i][0] << 8) | reg_8505[i][1], ret, __LINE__);
		else
			printk("[BATT] [0x%04X] = 0x%02X\n", (reg_8505[i][0] << 8) | reg_8505[i][1], reg_value);

		mdelay(1);
	}
#endif
	

#else 
	ab8500_dump_bank(dev, AB8500_USB);
	ab8500_dump_bank(dev, AB8500_CHARGER);
	ab8500_dump_bank(dev, AB8500_GAS_GAUGE);
	ab8500_dump_bank(dev, AB8500_INTERRUPT);
#endif 
}
EXPORT_SYMBOL(htc_dump_reg);

static void ab8500_enable_disable_sw_fallback(struct ab8500_charger *di,
		bool fallback)
{
	u8 val;
	u8 reg;
	u8 bank;
	u8 bit;
	int ret;

	BATT_LOG("SW Fallback: %d", fallback);

	if (is_ab8500(di->parent)) {
		bank = 0x15;
		reg = 0x0;
		bit = 3;
	} else {
		bank = AB8500_SYS_CTRL1_BLOCK;
		reg = AB8500_SW_CONTROL_FALLBACK;
		bit = 0;
	}

	
	ret = abx500_get_register_interruptible(di->dev, bank, reg, &val);
	if (ret < 0) {
		BATT_ERR("%d read failed", __LINE__);
		return;
	}

	if (is_ab8500(di->parent)) {
		
		ret = abx500_set_register_interruptible(di->dev, 0x11, 0x00, 0x2);
		if (ret) {
			BATT_ERR("%d write failed", __LINE__);
			goto disable_otp;
		}
	}

	if (fallback)
		val |= (1 << bit);
	else
		val &= ~(1 << bit);

	
	ret = abx500_set_register_interruptible(di->dev, bank, reg, val);
	if (ret) {
		BATT_ERR("%d write failed", __LINE__);
	}

disable_otp:
	if (is_ab8500(di->parent)) {
		
		ret = abx500_set_register_interruptible(di->dev, 0x11, 0x00, 0x0);
		if (ret) {
			BATT_ERR("%d write failed", __LINE__);
		}
	}
}

static void ab8500_power_supply_changed(struct ab8500_charger *di,
					struct power_supply *psy)
{
	if (di->pdata->autopower_cfg) {
		if (!di->usb.charger_connected &&
		    !di->ac.charger_connected &&
		    di->autopower) {
			di->autopower = false;
			ab8500_enable_disable_sw_fallback(di, false);
		} else if (!di->autopower &&
			   (di->ac.charger_connected ||
			    di->usb.charger_connected)) {
			di->autopower = true;
			ab8500_enable_disable_sw_fallback(di, true);
		}
	}
	power_supply_changed(psy);
}

static void ab8500_charger_set_usb_connected(struct ab8500_charger *di,
	bool connected)
{
#if 0
	if (connected != di->usb.charger_connected) {
		BATT_LOG("USB connected:%i", connected);
		di->usb.charger_connected = connected;

		if (!connected)
			di->flags.vbus_drop_end = false;

		sysfs_notify(&di->usb_chg.psy.dev->kobj, NULL, "present");
#else 
	BATT_LOG("charger_set_usb_connected = %d", connected);

	if ((di->cable_type == CHARGER_USB && connected != di->usb.charger_connected)
			|| (di->cable_type == CHARGER_AC && connected != di->ac.charger_connected)) {

		if (!connected)
			di->flags.vbus_drop_end = false;
		if (di->cable_type == CHARGER_USB) { 
			BATT_LOG("USB connected:%i", connected);
			di->usb.charger_connected = connected;
			sysfs_notify(&di->usb_chg.psy.dev->kobj, NULL, "present");
		} else { 
			BATT_LOG("AC connected:%i", connected);
			di->ac.charger_connected = connected;
			sysfs_notify(&di->ac_chg.psy.dev->kobj, NULL, "present");
		}

		if(di->vbus_detected == 0)
			di->cable_type = CHARGER_BATTERY;

		BATT_LOG("charger_set_usb_connected, vbus_detected = %d, cable_type = %d", di->vbus_detected, di->cable_type);

		update_wake_lock(di->cable_type);
#endif 

		if (connected && g_batt_id != 0) { 
			mutex_lock(&di->charger_attached_mutex);
			if (!wake_lock_active(&di->usb_charger_attached_wake_lock))
				wake_lock(&di->usb_charger_attached_wake_lock);
			mutex_unlock(&di->charger_attached_mutex);

			queue_delayed_work(di->charger_wq,
					   &di->usb_charger_attached_work,
					   HZ);
		} else {
			cancel_delayed_work_sync(&di->usb_charger_attached_work);
			mutex_lock(&di->charger_attached_mutex);
			if (wake_lock_active(&di->usb_charger_attached_wake_lock))
				wake_unlock(&di->usb_charger_attached_wake_lock);
			mutex_unlock(&di->charger_attached_mutex);
		}
	}
}

static int ab8500_charger_get_ac_voltage(struct ab8500_charger *di)
{
	int vch;

	
	if (di->ac.charger_connected) {
	#if 0
		vch = ab8500_gpadc_convert(di->gpadc, MAIN_CHARGER_V);
	#else 
		vch = ab8500_gpadc_convert(di->gpadc, VBUS_V);
	#endif 
		if (vch < 0)
			BATT_ERR("gpadc conv failed,");
	} else {
		vch = 0;
	}
	return vch;
}

static int ab8500_charger_ac_cv(struct ab8500_charger *di)
{
	u8 val;
	int ret = 0;

	
	if (di->ac.charger_online) {
		ret = abx500_get_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_CH_STATUS1_REG, &val);
		if (ret < 0) {
			BATT_ERR("charger_ac_cv,  read failed");
			return 0;
		}

		if (val & MAIN_CH_CV_ON)
			ret = 1;
		else
			ret = 0;
	}

	return ret;
}

static int ab8500_charger_get_vbus_voltage(struct ab8500_charger *di)
{
	int vch;

	
	if (di->usb.charger_connected) {
		vch = ab8500_gpadc_convert(di->gpadc, VBUS_V);
		if (vch < 0)
			BATT_ERR("gpadc conv failed");
	} else {
		vch = 0;
	}
	return vch;
}

static int ab8500_charger_get_usb_current(struct ab8500_charger *di)
{
	int ich;

	
	if (di->usb.charger_online) {
	#if 1 
		ich = ab8500_gpadc_convert(di->gpadc, USB_CHARGER_C);
	#else 
		ich = ab8500_gpadc_convert(di->gpadc, MAIN_CHARGER_C);
	#endif 
		if (ich < 0)
			BATT_ERR("gpadc conv failed");
	} else {
		ich = 0;
	}
	return ich;
}

static int ab8500_charger_get_ac_current(struct ab8500_charger *di)
{
	int ich;

	
	if (di->ac.charger_online) {
	#if 1 
		ich = ab8500_gpadc_convert(di->gpadc, USB_CHARGER_C);
	#else
		ich = ab8500_gpadc_convert(di->gpadc, MAIN_CHARGER_C);
	#endif
		if (ich < 0)
			BATT_ERR("gpadc conv failed");
	} else {
		ich = 0;
	}
	return ich;
}

static int ab8500_charger_usb_cv(struct ab8500_charger *di)
{
	int ret;
	u8 val;

	
	if (di->usb.charger_online) {
		ret = abx500_get_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_CH_USBCH_STAT1_REG, &val);
		if (ret < 0) {
			BATT_ERR("usb_cv, read failed");
			return 0;
		}

		if (val & USB_CH_CV_ON)
			ret = 1;
		else
			ret = 0;
	} else {
		ret = 0;
	}

	return ret;
}

static int ab8500_charger_detect_chargers(struct ab8500_charger *di)
{
	int result = NO_PW_CONN;
	int ret;
	u8 val;

	
	ret = abx500_get_register_interruptible(di->dev, AB8500_CHARGER,
		AB8500_CH_STATUS1_REG, &val);
	if (ret < 0) {
		BATT_ERR("charger_detect_chargers, read failed");
		return ret;
	}

	if (val & MAIN_CH_DET)
		result = AC_PW_CONN;

	
	ret = abx500_get_register_interruptible(di->dev, AB8500_CHARGER,
		AB8500_CH_USBCH_STAT1_REG, &val);
	if (ret < 0) {
		BATT_ERR("charger_detect_chargers read failed");
		return ret;
	}

	if ((val & VBUS_DET_DBNC1) && (val & VBUS_DET_DBNC100))
		result |= USB_PW_CONN;

	BATT_LOG("charger_detect_chargers, result = %d", result);

	return result;
}

static void ab8500_charger_usb_reserved_link_status_timer_func(unsigned long data)
{
	struct ab8500_charger *di = (struct ab8500_charger *) data;

	if (!di->vbus_detected) {
		const_current = 0;
		BATT_LOG("timer : reserved_link_status_work: USB cable is removed");
		return;
	}
	
	queue_work(di->reserved_link_status_wq,
			&di->reserved_link_status_work);
}


static void ab8500_charger_usb_reserved_link_status_work(struct work_struct *work)
{
	int ret = 0;
	int ch_output_current;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, reserved_link_status_work);

#if 0 
	
	do {
		
		msleep(60000);

		const_current ++;

		
		ret = abx500_set_register_interruptible(di->dev,
				0x0B, 0x42, const_current);
		BATT_LOG("lower the input current to %d [ret: %d]\n",
				const_current, ret);
		
		ch_output_current = ab8500_regval_to_current(const_current);
		di->max_usb_out_curr = ch_output_current;
		if (ch_output_current < 0)
			BATT_LOG("request for proper current value %d\n", const_current);
	} while (ch_output_current < USB_CH_OPT_CUR_MAX_LVL);
#else 

	if (!di->vbus_detected) {
		const_current = 0;
		del_timer(&di->reserved_link_status_timer);
		BATT_LOG("reserved_link_status_work: USB cable is removed\n");
		return;
	}

	
	ch_output_current = ab8500_regval_to_current(const_current);
	if (ch_output_current < 0)
		BATT_LOG("request for proper current value %d\n", const_current);

	if (ch_output_current >= 0 && ch_output_current < 1000) {

		const_current ++;

		
		ret = abx500_set_register_interruptible(di->dev,
				0x0B, 0x42, const_current);
		BATT_LOG("lower the input current to %d [ret: %d]\n",
				const_current, ret);
		add_timer(&di->reserved_link_status_timer);
	}
#endif
	BATT_LOG("ab8500_charger_usb_reserved_link_status_work done\n");
}

static int ab8500_charger_usb_reserved_link_status(struct ab8500_charger *di)
{
	int ret = 0;
	int vbusv;
	u8 val;
#if 0
	u8 const_current = 0;
#endif

	if (!di->vbus_detected) {
		BATT_LOG("reserved_link_status_work: USB cable is removed\n");
		return;
	}

	vbusv =  ab8500_charger_get_vbus_voltage(di);
	BATT_LOG("Vbus collapsed, measuring vbus"
			" voltage %d mV\n", vbusv);

	ret = abx500_get_register_interruptible(di->dev,
			0x02, AB8500_MAIN_WDOG_CTRL_REG, &val);
	BATT_LOG("Read reg 0x0201 0x%02x [ret: %d]\n",
				val, ret);

	
	ret = abx500_mask_and_set_register_interruptible(
		di->dev, AB8500_CHARGER, AB8500_USBCH_CTRL1_REG,
		0x03, 0x02);
	BATT_LOG("Disabling charger [ret: %d]\n", ret);

	
	ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER, AB8500_CHARGER_CTRL, 0x01);
	BATT_LOG("Resetting drop counter [ret: %d]\n",	ret);

	
	ret = abx500_set_register_interruptible(di->dev,
			0x0B, 0x42, const_current);
	BATT_LOG("lower the input current [ret: %d]\n",ret);

	
	ret = abx500_mask_and_set_register_interruptible(
		di->dev, AB8500_CHARGER, AB8500_USBCH_CTRL1_REG,
				0x03, 0x03);
	BATT_LOG("Re-enabling charger [ret: %d]\n", ret);

	
	ret = abx500_get_register_interruptible(di->dev,
				AB8500_CHARGER, 0x02, &val);
	BATT_LOG("Check if charger is on: "
			" 0x%02x [ret: %d]\n", val, ret);
	if (val & 0x04) {
		BATT_LOG("Successfully recovered from"
			" VBUS collapse 0x%02x [ret: %d]\n", val, ret);
		di->flags.vbus_collapse = false;

	#if 0
		queue_work(di->reserved_link_status_wq,
					&di->reserved_link_status_work);
	#else
		add_timer(&di->reserved_link_status_timer);
	#endif
		ret = 0;
	} else {
		di->flags.vbus_collapse = true;
		BATT_LOG("USB Type - USB_STAT_RESERVED "
					"VBUS has collapsed\n");
		ret = -ENXIO;
	}

	return ret;
}

static int ab8500_charger_max_usb_curr(struct ab8500_charger *di,
		enum ab8500_charger_link_status link_status)
{
	int ret = 0;

	di->usb_device_is_unrecognised = false;

#if 0 
	switch (link_status) {
	case USB_STAT_STD_HOST_NC:
	case USB_STAT_STD_HOST_C_NS:
	case USB_STAT_STD_HOST_C_S:
		BATT_LOG("USB Type - Standard host is "
				"detected through USB driver");
	#if 0
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P09;
	#else 
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P5;
		di->cable_type = CHARGER_USB; 
	#endif 
		break;
	case USB_STAT_HOST_CHG_HS_CHIRP:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P5;
		BATT_LOG("USB Type - 0x%02x MaxCurr: %d", link_status,
				di->max_usb_in_curr);
		break;
	case USB_STAT_HOST_CHG_HS:
	case USB_STAT_ACA_RID_C_HS:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P9;
		BATT_LOG("USB Type - 0x%02x MaxCurr: %d", link_status,
				di->max_usb_in_curr);
		break;
	case USB_STAT_ACA_RID_A:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_1P1;
		BATT_LOG("USB Type - 0x%02x MaxCurr: %d", link_status,
				di->max_usb_in_curr);
		break;
	case USB_STAT_ACA_RID_B:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_1P3;
		BATT_LOG("USB Type - 0x%02x MaxCurr: %d", link_status,
				di->max_usb_in_curr);
		break;
	case USB_STAT_HOST_CHG_NM:
	case USB_STAT_DEDICATED_CHG:
	case USB_STAT_ACA_RID_C_NM:
	case USB_STAT_ACA_RID_C_HS_CHIRP:
	#if 0
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_1P5;
	#else 
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_1P1;
		di->cable_type = CHARGER_AC;
	#endif 
		BATT_LOG("USB Type - 0x%02x MaxCurr: %d", link_status,
				di->max_usb_in_curr);
		break;
	case USB_STAT_NOT_CONFIGURED:
		if (di->vbus_detected) {
			di->usb_device_is_unrecognised = true;
			BATT_LOG("USB Type - Legacy charger.");
			di->max_usb_in_curr = USB_CH_IP_CUR_LVL_1P5;
			break;
		}
	case USB_STAT_HM_IDGND:
		BATT_ERR("USB Type - Charging not allowed");
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
		ret = -ENXIO;
		break;
	case USB_STAT_RESERVED:
		if (is_ab8500(di->parent)) {
			di->flags.vbus_collapse = true;
			BATT_ERR("USB Type - USB_STAT_RESERVED "
						"VBUS has collapsed");
			
			di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
			
			
			break;
		}
		if (is_ab9540(di->parent) || is_ab8505(di->parent)) {
			BATT_LOG("USB Type - Charging not allowed");
			di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
			BATT_LOG("USB Type - 0x%02x MaxCurr: %d",
					link_status, di->max_usb_in_curr);
			ret = -ENXIO;
			break;
		}
		break;
	case USB_STAT_CARKIT_1:
	case USB_STAT_CARKIT_2:
	case USB_STAT_ACA_DOCK_CHARGER:
	case USB_STAT_CHARGER_LINE_1:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P5;
		BATT_LOG("USB Type - 0x%02x MaxCurr: %d", link_status,
				di->max_usb_in_curr);
	case USB_STAT_NOT_VALID_LINK:
		BATT_ERR("USB Type invalid - try charging anyway");
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P5;
		break;

	default:
		BATT_ERR("USB Type - Unknown");
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
		ret = -ENXIO;
		break;
	};
#else 
#if 1 
	BATT_LOG("max_usb_curr: USB link status %d\n", link_status);

	if (link_status == USB_STAT_RESERVED) {
		BATT_LOG("USB Type - USB_STAT_RESERVED "
					"VBUS has collapsed scheduled work\n");

		if (ab8500_charger_usb_reserved_link_status(di))
			return ret;
	}
	
	if(link_status == USB_STAT_HM_IDGND ||
			link_status == USB_STAT_SUP_NO_IDGND_VBUS ||
			link_status == USB_STAT_SUP_IDGND_VBUS) {
		BATT_LOG("USB Type - USB host, Charging not allowed");
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
		ret = -ENXIO;
		return ret;
	}
	
#endif
	
	if(link_status == USB_STAT_DEDICATED_CHG) {
		di->max_usb_out_curr = USB_CH_OPT_CUR_MAX_LVL; 
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_1P0; 
		di->cable_type = CHARGER_AC;
		connect_type = CONNECT_TYPE_AC;
	} else {
		
		if (link_status == USB_STAT_RESERVED)
			di->max_usb_out_curr = 100;
		else
			di->max_usb_out_curr = USB_CH_OPT_CUR_MAX_LVL;
		
		
		if (link_status == USB_STAT_NOT_VALID_LINK)
			BATT_LOG("USB Type invalid - try charging anyway\n");
		
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P5;
		di->cable_type = CHARGER_USB;
		connect_type = CONNECT_TYPE_USB;
	}
#endif 

	BATT_LOG("Charger Type - 0x%02x MaxCurr: %d, cable_type = %s(%d)",
		link_status, di->max_usb_in_curr, (di->cable_type == CHARGER_USB) ? "USB" : "AC", di->cable_type);

	return ret;
}

static int ab8500_charger_read_usb_type(struct ab8500_charger *di)
{
	int ret;
	u8 val;

	ret = abx500_get_register_interruptible(di->dev,
		AB8500_INTERRUPT, AB8500_IT_SOURCE21_REG, &val);
	if (ret < 0) {
		BATT_ERR("read_usb_type failed");
		return ret;
	}

	BATT_LOG("AB8500_IT_SOURCE21_REG = 0x%02X", val);

	if (is_ab8500(di->parent)) {
		ret = abx500_get_register_interruptible(di->dev, AB8500_USB,
				AB8500_USB_LINE_STAT_REG, &val);
	} else if (is_ab9540(di->parent) || is_ab8505(di->parent)) {
			ret = abx500_get_register_interruptible(di->dev,
				AB8500_USB, AB8500_USB_LINK1_STAT_REG, &val);
	} else {
		dev_err(di->dev, "%s unsupported analog baseband\n", __func__);
		return -ENXIO;
	}
	if (ret < 0) {
		BATT_ERR("read_usb_type failed");
		return ret;
	}

	
	if (is_ab8500(di->parent)) {
		val = (val & AB8500_USB_LINK_STATUS) >> 3;
	} else if (is_ab9540(di->parent) || is_ab8505(di->parent)) {
		val = (val & AB8505_USB_LINK_STATUS) >> 3;
	} else {
		dev_err(di->dev, "%s unsupported analog baseband\n", __func__);
		return -ENXIO;
	}
	ret = ab8500_charger_max_usb_curr(di,
		(enum ab8500_charger_link_status) val);

	return ret;
}

static int ab8500_charger_detect_usb_type(struct ab8500_charger *di)
{
	int i, ret;
	u8 val;

	for (i = 0; i < 10; i++) {
		msleep(250);
		ret = abx500_get_register_interruptible(di->dev,
			AB8500_INTERRUPT, AB8500_IT_SOURCE21_REG,
			&val);
		if (ret < 0) {
			BATT_ERR("detect_usb_type failed");
			return ret;
		}

		if (is_ab8500(di->parent)) {
			ret = abx500_get_register_interruptible(di->dev,
				AB8500_USB, AB8500_USB_LINE_STAT_REG, &val);
		} else if (is_ab9540(di->parent) || is_ab8505(di->parent)) {
			ret = abx500_get_register_interruptible(di->dev,
				AB8500_USB, AB8500_USB_LINK1_STAT_REG, &val);
		} else {
			dev_err(di->dev, "%s unsupported analog baseband\n", __func__);
			return -ENXIO;
		}
		if (ret < 0) {
			BATT_ERR("detect_usb_type failed");
			return ret;
		}

		
		if (is_ab8500(di->parent)) {
			val = (val & AB8500_USB_LINK_STATUS) >> 3;
		} else if (is_ab9540(di->parent) || is_ab8505(di->parent)) {
			val = (val & AB8505_USB_LINK_STATUS) >> 3;
		} else {
			dev_err(di->dev, "%s unsupported analog baseband\n", __func__);
			return -ENXIO;
		}
		if (val)
			break;
	}
	ret = ab8500_charger_max_usb_curr(di,
		(enum ab8500_charger_link_status) val);

	return ret;
}

static int ab8500_charger_voltage_map[] = {
	3500 ,
	3525 ,
	3550 ,
	3575 ,
	3600 ,
	3625 ,
	3650 ,
	3675 ,
	3700 ,
	3725 ,
	3750 ,
	3775 ,
	3800 ,
	3825 ,
	3850 ,
	3875 ,
	3900 ,
	3925 ,
	3950 ,
	3975 ,
	4000 ,
	4025 ,
	4050 ,
	4060 ,
	4070 ,
	4080 ,
	4090 ,
	4100 ,
	4110 ,
	4120 ,
	4130 ,
	4140 ,
	4150 ,
	4160 ,
	4170 ,
	4180 ,
	4190 ,
	4200 ,
	4210 ,
	4220 ,
	4230 ,
	4240 ,
	4250 ,
	4260 ,
	4270 ,
	4280 ,
	4290 ,
	4300 ,
	4310 ,
	4320 ,
	4330 ,
	4340 ,
	4350 ,
	4360 ,
	4370 ,
	4380 ,
	4390 ,
	4400 ,
	4410 ,
	4420 ,
	4430 ,
	4440 ,
	4450 ,
	4460 ,
	4470 ,
	4480 ,
	4490 ,
	4500 ,
	4510 ,
	4520 ,
	4530 ,
	4540 ,
	4550 ,
	4560 ,
	4570 ,
	4580 ,
	4590 ,
	4600 ,
};

static int ab8500_charger_vbus_in_curr_map[] = {
	USB_CH_IP_CUR_LVL_0P05,
	USB_CH_IP_CUR_LVL_0P09,
	USB_CH_IP_CUR_LVL_0P19,
	USB_CH_IP_CUR_LVL_0P29,
	USB_CH_IP_CUR_LVL_0P38,
	USB_CH_IP_CUR_LVL_0P45,
	USB_CH_IP_CUR_LVL_0P5,
	USB_CH_IP_CUR_LVL_0P6,
	USB_CH_IP_CUR_LVL_0P7,
	USB_CH_IP_CUR_LVL_0P8,
	USB_CH_IP_CUR_LVL_0P9,
	USB_CH_IP_CUR_LVL_1P0,
	USB_CH_IP_CUR_LVL_1P1,
	USB_CH_IP_CUR_LVL_1P3,
	USB_CH_IP_CUR_LVL_1P4,
	USB_CH_IP_CUR_LVL_1P5,
};

static int ab8500_voltage_to_regval(int voltage)
{
	int i;

	
	if (voltage < ab8500_charger_voltage_map[0])
		return LOW_VOLT_REG;

	for (i = 1; i < ARRAY_SIZE(ab8500_charger_voltage_map); i++) {
		if (voltage < ab8500_charger_voltage_map[i])
			return i - 1;
	}

	
	i = ARRAY_SIZE(ab8500_charger_voltage_map) - 1;
	if (voltage == ab8500_charger_voltage_map[i])
		return i;
	else
		return -1;
}

static int ab8500_vbus_in_curr_to_regval(int curr)
{
	int i;

	if (curr < ab8500_charger_vbus_in_curr_map[0])
		return 0;

	for (i = 0; i < ARRAY_SIZE(ab8500_charger_vbus_in_curr_map); i++) {
		if (curr < ab8500_charger_vbus_in_curr_map[i])
			return i - 1;
	}

	
	i = ARRAY_SIZE(ab8500_charger_vbus_in_curr_map) - 1;
	if (curr == ab8500_charger_vbus_in_curr_map[i])
		return i;
	else
		return -1;
}

/**
 * ab8500_charger_get_usb_cur() - get usb current
 * @di:		pointer to the ab8500_charger structre
 *
 * The usb stack provides the maximum current that can be drawn from
 * the standard usb host. This will be in mA.
 * This function converts current in mA to a value that can be written
 * to the register. Returns -1 if charging is not allowed
 */
static int ab8500_charger_get_usb_cur(struct ab8500_charger *di)
{
	switch (di->usb_state.usb_current) {
	case 100:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P09;
		break;
	case 200:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P19;
		break;
	case 300:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P29;
		break;
	case 400:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P38;
		break;
	case 500:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P5;
		break;
	default:
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
		return -1;
		break;
	};
	return 0;
}

static int ab8500_charger_set_current(struct ab8500_charger *di,
	int ich, int reg)
{
	int ret, i;
	int curr_index, prev_curr_index, shift_value;
	u8 reg_value;

	BATT_LOG("charger_set_current, ich = %d, reg = 0x%02X", ich, reg);

	switch (reg) {
	case AB8500_MCH_IPT_CURLVL_REG:
		shift_value = MAIN_CH_INPUT_CURR_SHIFT;
		curr_index = ab8500_current_to_regval(ich);
		break;
	case AB8500_USBCH_IPT_CRNTLVL_REG:
		shift_value = VBUS_IN_CURR_LIM_SHIFT;
		curr_index = ab8500_vbus_in_curr_to_regval(ich);
		break;
	case AB8500_CH_OPT_CRNTLVL_REG:
		shift_value = 0;
		curr_index = ab8500_current_to_regval(ich);
		break;
	default:
		BATT_ERR("charger_set_current, current register not valid");
		return -ENXIO;
	}

	if (curr_index < 0) {
		BATT_ERR("requested current limit out-of-range");
		return -ENXIO;
	}

	ret = abx500_get_register_interruptible(di->dev, AB8500_CHARGER,
		reg, &reg_value);
	if (ret < 0) {
		BATT_ERR("charger_set_current read failed");
		return ret;
	}
	prev_curr_index = (reg_value >> shift_value);

	
	if (prev_curr_index == curr_index)
		return 0;

	BATT_LOG("charger_set_current, set charger current: %d mA for reg: 0x%02x", ich, reg);

	if (prev_curr_index > curr_index) {
	#if 1 
		for (i = prev_curr_index - 1; i >= curr_index; i--) {
			ret = abx500_set_register_interruptible(di->dev,
				AB8500_CHARGER, reg, (u8) i << shift_value);
			if (ret) {
				BATT_ERR("charger_set_current, write failed");
				return ret;
			}
			usleep_range(STEP_UDELAY, STEP_UDELAY * 2);
		}
	#else 
		ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER, reg, curr_index << shift_value);
		if (ret) {
			BATT_ERR("%s write failed", __func__);
			return ret;
		}
	#endif
	} else {
		for (i = prev_curr_index + 1; i <= curr_index; i++) {
			ret = abx500_set_register_interruptible(di->dev,
				AB8500_CHARGER, reg, (u8) i << shift_value);
			if (ret) {
				BATT_ERR("charger_set_current, write failed");
				return ret;
			}
			usleep_range(STEP_UDELAY, STEP_UDELAY * 2);
		}
	}
	return ret;
}

static int ab8500_charger_set_vbus_in_curr(struct ab8500_charger *di,
		int ich_in)
{
	int min_value;

	
#if 0
	min_value = min(di->bat->chg_params->usb_curr_max, ich_in);
#else
	min_value = min(di->max_usb_in_curr, ich_in); 
	if (di->usb_state.usb_current >= 0)
		min_value = min(di->usb_state.usb_current, min_value);
#endif

	switch (min_value) {
	case 100:
		if (di->vbat < VBAT_TRESH_IP_CUR_RED)
			min_value = USB_CH_IP_CUR_LVL_0P05;
		break;
	case 500:
#if 0 
		if (di->vbat < VBAT_TRESH_IP_CUR_RED)
			min_value = USB_CH_IP_CUR_LVL_0P45;
#endif
		break;
	default:
		break;
	}

	return ab8500_charger_set_current(di, min_value,
		AB8500_USBCH_IPT_CRNTLVL_REG);
}

static int ab8500_charger_set_main_in_curr(struct ab8500_charger *di,
	int ich_in)
{
	return ab8500_charger_set_current(di, ich_in,
		AB8500_MCH_IPT_CURLVL_REG);
}

static int ab8500_charger_set_output_curr(struct ab8500_charger *di,
	int ich_out)
{
#if 0
	return ab8500_charger_set_current(di, ich_out,
		AB8500_CH_OPT_CRNTLVL_REG);
#else 
	int min_ich_out = 0;

	min_ich_out = min(ich_out, di->max_usb_out_curr);
	BATT_LOG("min output current level = %d", min_ich_out);

	return ab8500_charger_set_current(di, min_ich_out,
		AB8500_CH_OPT_CRNTLVL_REG);
#endif
}

static int ab8500_charger_led_en(struct ab8500_charger *di, int on)
{
	int ret;

#if 0
	if (on) {
		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_LED_INDICATOR_PWM_CTRL,
			(LED_IND_CUR_5MA | LED_INDICATOR_PWM_ENA));
		if (ret) {
			BATT_ERR("Power ON LED failed");
			return ret;
		}
		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_LED_INDICATOR_PWM_DUTY,
			LED_INDICATOR_PWM_DUTY_252_256);
		if (ret) {
			BATT_ERR("Set LED PWM duty cycle failed");
			return ret;
		}
	} else {
		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_LED_INDICATOR_PWM_CTRL,
			LED_INDICATOR_PWM_DIS);
		if (ret) {
			BATT_ERR("Power-off LED failed");
			return ret;
		}
	}
#else
#if 1 
	
	ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
		AB8500_LED_INDICATOR_PWM_CTRL,
		LED_INDICATOR_PWM_DIS);
	if (ret) {
		BATT_ERR("Power-off LED failed");
		return ret;
	}
#endif 
#endif

	return ret;
}

static int ab8500_charger_ac_en(struct ux500_charger *charger,
	int enable, int vset, int iset)
{
	int ret;
	int volt_index;
	int curr_index;
	int input_curr_index;
	u8 overshoot = 0;

	struct ab8500_charger *di = to_ab8500_charger_ac_device_info(charger);

	return 0; 

	if (enable) {
		
	#if 0
		if (!di->ac.charger_connected) {
	#else 
		if ((!di->ac.charger_connected) && (!di->usb.charger_connected)) {
	#endif 
			BATT_ERR("AC charger not connected");
			return -ENXIO;
		}

		
		BATT_LOG("Enable AC: %dmV %dmA\n", vset, iset);


		if (!di->vddadc_en_ac) {
			regulator_enable(di->regu);
			di->vddadc_en_ac = true;
		}
		
		volt_index = ab8500_voltage_to_regval(vset);
		curr_index = ab8500_current_to_regval(iset);
		input_curr_index = ab8500_current_to_regval(
			di->bat->chg_params->ac_curr_max);
		if (volt_index < 0 || curr_index < 0 || input_curr_index < 0) {
			BATT_ERR(
				"Charger voltage or current too high, "
				"charging not started");
			return -ENXIO;
		}

		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_CH_VOLT_LVL_REG, (u8) volt_index);
		if (ret) {
			BATT_ERR("charger_ac_en, write failed");
			return ret;
		}
		
		ret = ab8500_charger_set_main_in_curr(di,
			di->bat->chg_params->ac_curr_max);
		if (ret) {
			BATT_ERR("charger_ac_en, Failed to set MainChInputCurr");
			return ret;
		}
		
		ret = ab8500_charger_set_output_curr(di, iset);
		if (ret) {
			BATT_ERR("charger_ac_en, Failed to set ChOutputCurentLevel");
			return ret;
		}

		
		if (!di->bat->enable_overshoot)
			overshoot = MAIN_CH_NO_OVERSHOOT_ENA_N;

		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_MCH_CTRL1, MAIN_CH_ENA | overshoot);
		if (ret) {
			BATT_ERR("charger_ac_en, write failed");
			return ret;
		}

		
		ret = ab8500_charger_led_en(di, true);
		if (ret < 0)
			BATT_ERR("failed to enable LED");

	#if 0
		di->ac.charger_online = 1;
	#else 
		if (iset == 900) {
			di->ac.charger_online = 1;
			
		}
		if (iset == 500) {
			di->usb.charger_online = 1;
			
		}
	#endif 
	} else {
		
		if (is_ab8500_1p1_or_earlier(di->parent)) {
			if (di->ac_conn) {
				queue_delayed_work(di->charger_wq,
					&di->kick_wd_work,
					round_jiffies(WD_KICK_INTERVAL));
			}

			ret = abx500_set_register_interruptible(di->dev,
				AB8500_CHARGER,
				AB8500_CH_VOLT_LVL_REG, CH_VOL_LVL_3P5);
			if (ret) {
				BATT_ERR(
					"charger_ac_en, write failed");
				return ret;
			}

			ret = ab8500_charger_set_output_curr(di, 0);
			if (ret) {
				BATT_ERR("charger_ac_en, Failed to set ChOutputCurentLevel");
				return ret;
			}
		} else {
			ret = abx500_set_register_interruptible(di->dev,
				AB8500_CHARGER,
				AB8500_MCH_CTRL1, 0);
			if (ret) {
				BATT_ERR("charger_ac_en, write failed");
				return ret;
			}
		}

		ret = ab8500_charger_led_en(di, false);
		if (ret < 0)
			BATT_ERR("failed to disable LED");

		di->ac.charger_online = 0;
		di->ac.wd_expired = false;
		
		di->usb.charger_online = 0;
		di->usb.wd_expired = false;
		BATT_LOG("charger_ac_en, Disabled AC charging");
		

		if (di->vddadc_en_ac) {
			regulator_disable(di->regu);
			di->vddadc_en_ac = false;
		}
		BATT_LOG("charger_ac_en, Disabled AC charging");
	}
	ab8500_power_supply_changed(di, &di->ac_chg.psy);
	ab8500_power_supply_changed(di, &di->usb_chg.psy); 

	return ret;
}

static int ab8500_charger_fallback_feature_en(struct ab8500_charger *di,
	int enable)
{
	int ret = 0;
	u8 reg_value = 0;

	
	ret = abx500_set_register_interruptible(di->dev, AB8500_DEVELOPMENT,
		0x00, 0x02);
	if (ret) {
		BATT_ERR("charger_fallback_feature_en, write failed");
		return ret;
	}

	reg_value = (enable) ? 0x08 : 0x00;

	ret = abx500_mask_and_set_register_interruptible(di->dev,
			AB8500_OTP_EMUL, 0x00, 0x08, reg_value);
	if (ret < 0) {
		BATT_ERR("charger_fallback_feature_en, mask and set failed");
		return ret;
	}

	ret = abx500_set_register_interruptible(di->dev, AB8500_DEVELOPMENT,
		0x00, 0x00);
	if (ret) {
		BATT_ERR("charger_fallback_feature_en, write failed");
		return ret;
	}

	return ret;
}

static int ab8500_charger_usb_en(struct ux500_charger *charger,
	int enable, int vset, int ich_out)
{
	int ret;
	int volt_index;
	int curr_index;
	u8 overshoot = 0;

	struct ab8500_charger *di = to_ab8500_charger_usb_device_info(charger);

	
	if (di->vbus_detected && !enable) {
		BATT_LOG("charger_usb_en, vbus_detected = %d, enable = %d", di->vbus_detected, enable);
		
	}
	

	if (enable) {
		
#if 0 
		if (!di->usb.charger_connected) {
#else
		if ((!di->ac.charger_connected) && (!di->usb.charger_connected)) {
#endif 
			BATT_ERR("USB charger not connected");
			return -ENXIO;
		}


		if (!di->vddadc_en_usb) {
			regulator_enable(di->regu);
			di->vddadc_en_usb = true;
		}
		
		BATT_LOG("Enable USB: %dmV %dmA", vset, ich_out);

		
		volt_index = ab8500_voltage_to_regval(vset);
	#if 0
		curr_index = ab8500_current_to_regval(ich_out);
		if (volt_index < 0 || curr_index < 0) {
			BATT_ERR(
				"Charger voltage or current too high, "
				"charging not started");
			return -ENXIO;
		}
	#else 
		curr_index = ab8500_voltage_to_regval(USB_CH_OPT_CUR_MAX_LVL);
	#endif

		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_CH_VOLT_LVL_REG, (u8) volt_index);
		if (ret) {
			BATT_ERR("charger_usb_en, write failed");
			return ret;
		}
		
	#if 0
		ret = ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
	#else 
		ret = ab8500_charger_set_vbus_in_curr(di, 100); 
	#endif
		if (ret) {
			BATT_ERR("a. setting USBChInputCurr failed");
			return ret;
		}
		
	#if 0
		ret = ab8500_charger_set_output_curr(di, ich_out);
	#else 
		ret = ab8500_charger_set_output_curr(di, USB_CH_OPT_CUR_MAX_LVL); 
	#endif
		if (ret) {
			BATT_ERR("charger_usb_en, Failed to set ChOutputCurentLevel");
			return ret;
		}

		
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_USBCH_OPT_CRNTLIM_REG, (((u8)curr_index) << 4) | 1); 
		if (ret) {
			BATT_ERR("charger_usb_en, write failed");
			return ret;
		}
		

		
		if (di->smpl_workaround) {
			dev_dbg(di->dev, "Disable NMOS to prevent SMPL\n");

			
			ret = abx500_set_register_interruptible(di->dev,
				AB8500_CHARGER,
				AB8500_USBCH_CTRL1_REG, 0);
			if (ret) {
				dev_err(di->dev, "%s write failed\n", __func__);
				return ret;
			}

			
			ret = abx500_set_register_interruptible(di->dev,
				0x11, 0x0, 0x1);
			if (ret) {
				dev_err(di->dev, "%s write failed\n", __func__);
				return ret;
			}

			
			ret = abx500_set_register_interruptible(di->dev,
				0x14, 0x12, 0xCE);
			if (ret) {
				dev_err(di->dev, "%s write failed\n", __func__);
				return ret;
			}

			
			ret = abx500_set_register_interruptible(di->dev,
				0x11, 0x0, 0x0);
			if (ret) {
				dev_err(di->dev, "%s write failed\n", __func__);
				return ret;
			}
		}

		
		if (!di->bat->enable_overshoot)
			overshoot = USB_CHG_NO_OVERSHOOT_ENA_N;

		if (g_batt_id != 0) { 
			
			ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
				AB8500_USBCH_CTRL1_REG, USB_CH_ENA | overshoot);
			if (ret) {
				BATT_ERR("charger_usb_en, write failed");
				return ret;
			}
		}

		
		
		ret = ab8500_charger_fallback_feature_en(di, 1);
		if (ret) {
			BATT_ERR("charger_usb_en, fallback feature enable failed");
			return ret;
		}
		

		
		ret = ab8500_charger_led_en(di, true);
		if (ret < 0)
			BATT_ERR("failed to enable LED");

		
		ret = ab8500_charger_set_vbus_in_curr(di, ich_out); 
		if (ret) {
			BATT_ERR("b.setting USBChInputCurr failed");
			return ret;
		}

		queue_delayed_work(di->charger_wq, &di->check_vbat_work, HZ);

#if 0 
		di->usb.charger_online = 1;
#else
		BATT_LOG("cable_type = %d", di->cable_type);
		if (di->cable_type == CHARGER_AC) {
			di->usb.charger_online = 0;
			di->ac.charger_online = 1;
		} else if (di->cable_type == CHARGER_USB) {
			di->ac.charger_online = 0;
			di->usb.charger_online = 1;
		}
#endif 
	} else {
		
		
		ret = ab8500_charger_fallback_feature_en(di, 0);
		if (ret) {
			BATT_ERR("charger_usb_en, fallback feature disable failed");
			return ret;
		}
		

		
		ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER,
			AB8500_USBCH_CTRL1_REG, 0);
		if (ret) {
			BATT_ERR(
				"charger_usb_en, write failed");
			return ret;
		}

		ret = ab8500_charger_led_en(di, false);
		if (ret < 0)
			BATT_ERR("failed to disable LED");

		di->usb.charger_online = 0;
		di->usb.wd_expired = false;

		
		di->ac.charger_online = 0;
		di->ac.wd_expired = false;
		BATT_LOG("charger_usb_en, Disabled USB charging");
		

		if (di->vddadc_en_usb) {
			regulator_disable(di->regu);
			di->vddadc_en_usb = false;
		}
		BATT_LOG("charger_usb_en, Disabled USB charging");

		
		if (delayed_work_pending(&di->check_vbat_work))
			cancel_delayed_work(&di->check_vbat_work);

	}
	ab8500_power_supply_changed(di, &di->usb_chg.psy);
	ab8500_power_supply_changed(di, &di->ac_chg.psy); 

	return ret;
}

static int ab8500_charger_watchdog_kick(struct ux500_charger *charger)
{
	int ret;
	struct ab8500_charger *di;

	if (charger->psy.type == POWER_SUPPLY_TYPE_MAINS)
		di = to_ab8500_charger_ac_device_info(charger);
	else if (charger->psy.type == POWER_SUPPLY_TYPE_USB)
		di = to_ab8500_charger_usb_device_info(charger);
	else
		return -ENXIO;

	ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
		AB8500_CHARG_WD_CTRL, CHARG_WD_KICK);
	if (ret)
		BATT_ERR("Failed to kick WD!");

	return ret;
}

static int ab8500_charger_update_charger_current(struct ux500_charger *charger,
		int ich_out)
{
	int ret;
	struct ab8500_charger *di;

	if (charger->psy.type == POWER_SUPPLY_TYPE_MAINS)
		di = to_ab8500_charger_ac_device_info(charger);
	else if (charger->psy.type == POWER_SUPPLY_TYPE_USB)
		di = to_ab8500_charger_usb_device_info(charger);
	else
		return -ENXIO;

#if 0
	ret = ab8500_charger_set_output_curr(di, ich_out);
	if (ret) {
		BATT_ERR("%s "
			"Failed to set ChOutputCurentLevel",
			__func__);
		return ret;
	}
#else 
	BATT_LOG("update_charger_current, the func should not be called");
	return -ENXIO;

	ret = ab8500_charger_set_vbus_in_curr(di, ich_out); 
	if (ret) {
		BATT_ERR("update_charger_current, Failed to set ChInputCurentLevel");
		return ret;
	}
#endif

	
	ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
				AB8500_CHARGER_CTRL,
				0x1);
	if (ret) {
		BATT_ERR("update_charger_current, write failed");
		return ret;
	}

	return ret;
}

static int ab8500_charger_get_ext_psy_data(struct device *dev, void *data)
{
	struct power_supply *psy;
	struct power_supply *ext;
	struct ab8500_charger *di;
	union power_supply_propval ret;
	int i, j;
	bool psy_found = false;
	struct ux500_charger *usb_chg;

	usb_chg = (struct ux500_charger *)data;
	psy = &usb_chg->psy;

	di = to_ab8500_charger_usb_device_info(usb_chg);

	ext = dev_get_drvdata(dev);

	
	for (i = 0; i < ext->num_supplicants; i++) {
		if (!strcmp(ext->supplied_to[i], psy->name))
			psy_found = true;
	}

	if (!psy_found)
		return 0;

	
	for (j = 0; j < ext->num_properties; j++) {
		enum power_supply_property prop;
		prop = ext->properties[j];

		if (ext->get_property(ext, prop, &ret))
			continue;

		switch (prop) {
		case POWER_SUPPLY_PROP_VOLTAGE_NOW:
			switch (ext->type) {
			case POWER_SUPPLY_TYPE_BATTERY:
				di->vbat = ret.intval / 1000;
				break;
			default:
				break;
			}
			break;
		default:
			break;
		}
	}
	return 0;
}

static void ab8500_charger_check_vbat_work(struct work_struct *work)
{
	int t = 10;
	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, check_vbat_work.work);

	class_for_each_device(power_supply_class, NULL,
		&di->usb_chg.psy, ab8500_charger_get_ext_psy_data);

	
	if (di->old_vbat == 0)
		di->old_vbat = di->vbat;

	if (!((di->old_vbat <= VBAT_TRESH_IP_CUR_RED &&
		di->vbat <= VBAT_TRESH_IP_CUR_RED) ||
		(di->old_vbat > VBAT_TRESH_IP_CUR_RED &&
		di->vbat > VBAT_TRESH_IP_CUR_RED))) {

		BATT_LOG("Vbat did cross threshold, curr: %d, new: %d,"
			" old: %d", di->max_usb_in_curr, di->vbat,
			di->old_vbat);
		ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
		power_supply_changed(&di->usb_chg.psy);
	}

	di->old_vbat = di->vbat;

	if (di->vbat < (VBAT_TRESH_IP_CUR_RED + 100) &&
		(di->vbat > (VBAT_TRESH_IP_CUR_RED - 100)))
			t = 1;

	queue_delayed_work(di->charger_wq, &di->check_vbat_work, t * HZ);
}

static void ab8500_charger_check_hw_failure_work(struct work_struct *work)
{
	int ret;
	u8 reg_value;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, check_hw_failure_work.work);

	
	if (di->flags.mainextchnotok) {
		ret = abx500_get_register_interruptible(di->dev,
			AB8500_CHARGER, AB8500_CH_STATUS2_REG, &reg_value);
		if (ret < 0) {
			BATT_ERR("charger_check_hw_failure_work, read failed");
			return;
		}
		if (!(reg_value & MAIN_CH_NOK)) {
			di->flags.mainextchnotok = false;
			ab8500_power_supply_changed(di, &di->ac_chg.psy);
		}
	}
	if (di->flags.vbus_ovv) {
		ret = abx500_get_register_interruptible(di->dev,
			AB8500_CHARGER, AB8500_CH_USBCH_STAT2_REG,
			&reg_value);
		if (ret < 0) {
			BATT_ERR("charger_check_hw_failure_work, read failed");
			return;
		}
		if (!(reg_value & VBUS_OVV_TH)) {
			di->flags.vbus_ovv = false;
			ab8500_power_supply_changed(di, &di->usb_chg.psy);
		}
	}
	
	if (di->flags.mainextchnotok || di->flags.vbus_ovv) {
		queue_delayed_work(di->charger_wq,
			&di->check_hw_failure_work, round_jiffies(HZ));
	}
}

static void ab8500_charger_kick_watchdog_work(struct work_struct *work)
{
	int ret;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, kick_wd_work.work);

	ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
		AB8500_CHARG_WD_CTRL, CHARG_WD_KICK);
	if (ret)
		BATT_ERR("Failed to kick WD!");

	
	queue_delayed_work(di->charger_wq,
		&di->kick_wd_work, round_jiffies(WD_KICK_INTERVAL));
}

static void ab8500_charger_ac_work(struct work_struct *work)
{
	int ret;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, ac_work);

	ret = ab8500_charger_detect_chargers(di);
	if (ret < 0)
		return;

#if 0
	if (ret & AC_PW_CONN) {
		di->ac.charger_connected = 1;
		di->ac_conn = true;
	} else {
		di->ac.charger_connected = 0;
	}

	ab8500_power_supply_changed(di, &di->ac_chg.psy);
	sysfs_notify(&di->ac_chg.psy.dev->kobj, NULL, "present");
#else 
	if (ret & AC_PW_CONN) {
		di->usb.charger_connected = 1;
		di->vbus_detected = true;
		di->cable_type = 1;
	} else {
		di->usb.charger_connected = 0;
		di->ac.charger_connected = 0;
		di->cable_type = 0;
		queue_work(di->charger_wq, &di->notifier_work);
	}

	if (di->usb.charger_connected == 1)
		update_wake_lock(ret);
	else
		update_wake_lock(0);

	ab8500_power_supply_changed(di, &di->usb_chg.psy);
	ab8500_power_supply_changed(di, &di->ac_chg.psy);
	sysfs_notify(&di->usb_chg.psy.dev->kobj, NULL, "present");
	sysfs_notify(&di->ac_chg.psy.dev->kobj, NULL, "present");
#endif 
}

#define CURR_ADC_TOLERANCE_VAL	44
static int charger_detection_enabled;

static void ab8500_charger_usb_attached_work(struct work_struct *work)
{
	int i;
	int ret;
	u8 statval;
	struct ab8500_charger *di = container_of(work,
					 struct ab8500_charger,
					 usb_charger_attached_work.work);

	for (i = 0 ; i < 10; i++) {
		ret = abx500_get_register_interruptible(di->dev,
							AB8500_CHARGER,
							AB8500_CH_USBCH_STAT1_REG,
							&statval);
		if (ret < 0) {
			BATT_ERR("charger_usb_attached_work read failed %d",
				__LINE__);
			goto reschedule;
		}

		
		ret = ab8500_charger_get_usb_current(di);
		if (ret >= 0)
			di->usb.charger_current = ret;

		if ((statval & (USB_CH_VBUSDROP |
				USB_CH_VBUSDETDBNC)) !=
		    (USB_CH_VBUSDROP | USB_CH_VBUSDETDBNC))
			goto reschedule;
		if (di->usb.charger_current > CURR_ADC_TOLERANCE_VAL)
			goto reschedule;

		msleep(CHARGER_STATUS_POLL);
	}

	BATT_ERR("charger_usb_attached_work, [0x0B02] = 0x%02X, usb.charger_current = %dmA", statval, di->usb.charger_current);
	htc_dump_reg(di->dev);

#if 1 
	(void) ab8500_charger_usb_en(&di->usb_chg, 0, 0, 0);
#endif

	msleep(1000); 

	if (di->vbus_detected) {
		
		abx500_mask_and_set_register_interruptible(di->dev,
			AB8500_USB, 0x8A, 0x00, 0x00);
		
		abx500_mask_and_set_register_interruptible(di->dev, AB8500_USB,
				AB8500_MCH_IPT_CURLVL_REG, 0x01, 0x01);
		
		charger_detection_enabled = 1;
	}

	mutex_lock(&di->charger_attached_mutex);
	if (wake_lock_active(&di->usb_charger_attached_wake_lock))
		wake_unlock(&di->usb_charger_attached_wake_lock);
	mutex_unlock(&di->charger_attached_mutex);

	return;
reschedule:
	queue_delayed_work(di->charger_wq,
			   &di->usb_charger_attached_work,
			   3 * HZ);
}

static void ab8500_charger_ac_attached_work(struct work_struct *work)
{

	int i;
	int ret;
	u8 statval;
	struct ab8500_charger *di = container_of(work,
					 struct ab8500_charger,
					 ac_charger_attached_work.work);

	for (i = 0 ; i < 10; i++) {
		ret = abx500_get_register_interruptible(di->dev,
							AB8500_CHARGER,
							AB8500_CH_STATUS2_REG,
							&statval);
		if (ret < 0) {
			BATT_ERR("charger_ac_attached_work, read failed %d",
				__LINE__);
			goto reschedule;
		}
		if ((statval & (MAIN_CH_STATUS2_MAINCHGDROP |
				MAIN_CH_STATUS2_MAINCHARGERDETDBNC)) !=
		     (MAIN_CH_STATUS2_MAINCHGDROP |
		      MAIN_CH_STATUS2_MAINCHARGERDETDBNC))
			goto reschedule;

		msleep(CHARGER_STATUS_POLL);
	}

	(void) ab8500_charger_ac_en(&di->ac_chg, 0, 0, 0);
	queue_work(di->charger_wq, &di->ac_work);

	mutex_lock(&di->charger_attached_mutex);
	if (wake_lock_active(&di->ac_charger_attached_wake_lock))
		wake_unlock(&di->ac_charger_attached_wake_lock);
	mutex_unlock(&di->charger_attached_mutex);

	return;
reschedule:
	queue_delayed_work(di->charger_wq,
			   &di->ac_charger_attached_work,
			   HZ);
}

void ab8500_charger_detect_usb_type_work(struct work_struct *work)
{
	int ret;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, detect_usb_type_work);

	if (g_batt_id == 0) {
		BATT_LOG("VBUS r/f battery ID is unknown, not charging !!");
		
	}


	
	if (is_vbus_falling == true) {
		is_vbus_falling = false;
		htc_dump_reg(di->dev);
	}

	if (timer_pending(&di->reserved_link_status_timer)) { 
		del_timer(&di->reserved_link_status_timer);
		const_current = 0;
	}

	
	ret = ab8500_charger_detect_chargers(di);
	if (ret < 0)
		return;

#if 0
	if (!(ret & USB_PW_CONN)) {
		di->vbus_detected = 0;
		ab8500_charger_set_usb_connected(di, false);
		ab8500_power_supply_changed(di, &di->usb_chg.psy);
#else 
	if (ret == NO_PW_CONN) {
		bool is_under_over = false;
		di->vbus_detected = 0;

		
		if (htc_battery_get_low_high_temp_event()) {
			int temp = htc_battery_get_temp();
			if (temp > 58 || temp <= 0)
				is_under_over = true;
		}
		

		if (di->usb.charger_connected == 1) {
			ab8500_charger_set_usb_connected(di, false);
			if (is_under_over) 
				ab8500_charger_usb_en(&di->usb_chg, 0, 0, 0);
			ab8500_power_supply_changed(di, &di->usb_chg.psy);
		}
		if (di->ac.charger_connected == 1) {
			di->ac_conn = false;
			ab8500_charger_set_usb_connected(di, false);
			if (is_under_over) 
				ab8500_charger_ac_en(&di->ac_chg, 0, 0, 0);
			ab8500_power_supply_changed(di, &di->ac_chg.psy);
		}
#endif 
	} else {
		di->vbus_detected = 1;

		if (is_ab8500_1p1_or_earlier(di->parent)) {
			ret = ab8500_charger_detect_usb_type(di);
			if (!ret) {
				ab8500_charger_set_usb_connected(di, true);
				ab8500_power_supply_changed(di,
							    &di->usb_chg.psy);
			
			} else {
				BATT_LOG("detect usb type fail");
				return ret;
			
			}
		} else {
			if (di->vbus_detected_start) {
				di->vbus_detected_start = false;
				ret = ab8500_charger_detect_usb_type(di);
				BATT_LOG("di->cable_type:%d", di->cable_type); 
				if (!ret) {
				#if 0
					ab8500_charger_set_usb_connected(di,
						true);
					ab8500_power_supply_changed(di,
						&di->usb_chg.psy);
				#else 
					if (di->cable_type == CHARGER_USB) {
						BATT_LOG("usb_type_work-> USB\n");

						ret = ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
						if (ret)
							return;

						ab8500_charger_set_usb_connected(di, true);
						ab8500_power_supply_changed(di, &di->usb_chg.psy);
					} else if (di->cable_type == CHARGER_AC) {
						BATT_LOG("usb_type_work-> AC\n");
						di->ac_conn = true;

						ret = ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
						if (ret)
							return;

						ab8500_charger_set_usb_connected(di, true);
						ab8500_power_supply_changed(di, &di->ac_chg.psy);
					} else {
						BATT_LOG("unknown cable type\n");
					}
				#endif 
				
				} else {
					BATT_LOG("detect usb type fail");
					return ret;
				
				}
			}
		}
	}
	queue_work(di->charger_wq, &di->notifier_work); 
}

static void ab8500_charger_check_link_status_work(struct work_struct *work)
{
	int i;
	int ret;
	u8 statval;
	struct ab8500_charger *di = container_of(work,
					 struct ab8500_charger,
					 check_link_status_work.work);

	BATT_ERR("charger_check_link_status_work");

	queue_work(di->charger_wq,
				&di->usb_link_status_work);
}

static DEFINE_MUTEX(notify_sem);
static void battery_send_usb_connect_notify(struct work_struct *w)
{
	static struct battery_usb_status_notifier *notifier;
	struct ab8500_charger *di = container_of(w, struct ab8500_charger,
		notifier_work);

	if (!di)
		return;

	BATT_LOG("send connect type %d", di->cable_type);
	mutex_lock(&notify_sem);
	list_for_each_entry(notifier,
		&battery_usb_notifier_list,
		notifier_link) {
			if (notifier->func != NULL) {
				
				
				notifier->func(di->vbus_detected); 
			}
		}
	mutex_unlock(&notify_sem);
}

int battery_usb_register_notifier(struct battery_usb_status_notifier *notifier)
{
	if (!notifier || !notifier->name || !notifier->func)
		return -EINVAL;

	mutex_lock(&notify_sem);
	list_add(&notifier->notifier_link,
		&battery_usb_notifier_list);
	mutex_unlock(&notify_sem);
		return 0;
}

int battery_usb_get_connect_type(void)
{
	if (!connect_type)
		return 0;
	return connect_type;
}
EXPORT_SYMBOL(battery_usb_get_connect_type);

int htc_is_wireless_charger(void)
{
#if 0
	if (htc_battery_initial)
		return (htc_batt_info.rep.charging_source == CHARGER_WIRELESS) ? 1 : 0;
	else
		return -1;
#endif
	return 0;
}

static void ab8500_charger_usb_link_attach_work(struct work_struct *work)
{
	int ret;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, attach_work.work);

	
	if (!di->usb.charger_online) {
		ret = ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
		if (ret)
			return;
	}

	ab8500_charger_set_usb_connected(di, true);
	ab8500_power_supply_changed(di, &di->usb_chg.psy);
}

static void ab8500_charger_usb_link_status_work(struct work_struct *work)
{
	int detected_chargers;
	int ret;
	u8 val;
	u8 link_status, status;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, usb_link_status_work);

	if (charger_detection_enabled) {
		charger_detection_enabled = 0;
		
		abx500_mask_and_set_register_interruptible(di->dev, AB8500_USB,
				AB8500_MCH_IPT_CURLVL_REG, 0x01, 0x00);
	}
	if (g_batt_id == 0) {
		BATT_LOG("link status : battery ID is unknown, not charging !!");
		
	}

#if 0 
	detected_chargers = ab8500_charger_detect_chargers(di);
	if (detected_chargers < 0)
		return;
#endif

	if (is_ab8500(di->parent))
		ret = abx500_get_register_interruptible(di->dev, AB8500_USB,
				AB8500_USB_LINE_STAT_REG, &val);
	else
		ret = abx500_get_register_interruptible(di->dev, AB8500_USB,
				AB8500_USB_LINK1_STAT_REG, &val);
	if (ret >= 0)
		BATT_LOG("UsbLineStatus register = 0x%02x\n", val);
	else
		BATT_ERR("Error reading USB link status\n");

	if (is_ab9540(di->parent) || is_ab8505(di->parent))
		link_status = AB8505_USB_LINK_STATUS;
	else
		link_status = AB8500_USB_LINK_STATUS;

	
	status = (val & link_status) >> 3;
	if (status == USB_STAT_HM_IDGND ||
			status == USB_STAT_SUP_NO_IDGND_VBUS ||
			status == USB_STAT_SUP_IDGND_VBUS) {
		BATT_LOG("USB Type - USB host - status = 0x%02x, Charging not allowed", status);
		di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
		ab8500_charger_set_usb_connected(di, false);
		ab8500_power_supply_changed(di, &di->usb_chg.psy);
		return;
	}
	
	
#if 0
	if (detected_chargers & USB_PW_CONN) {
#else 
	if (di->vbus_detected) {
#endif
		if (status == USB_STAT_NOT_VALID_LINK &&
				di->invalid_charger_detect_state == 0) {
			BATT_LOG("Invalid charger detected, state= 0\n");
			
			abx500_mask_and_set_register_interruptible(di->dev,
					AB8500_CHARGER, AB8500_USBCH_CTRL1_REG, 0x01, 0x01);
			
			abx500_mask_and_set_register_interruptible(di->dev,
					AB8500_USB, AB8500_USB_LINE_CTRL2_REG,
					USB_CH_DET, USB_CH_DET);
			di->invalid_charger_detect_state = 1;
			
			return;

		}
		if (di->invalid_charger_detect_state == 1) {
			BATT_LOG("Invalid charger detected, state= 1\n");
			
			abx500_mask_and_set_register_interruptible(di->dev,
					AB8500_USB, AB8500_USB_LINE_CTRL2_REG,
					USB_CH_DET, 0x00);
			
			if (is_ab8500(di->parent))
				ret = abx500_get_register_interruptible(di->dev, AB8500_USB,
						AB8500_USB_LINE_STAT_REG, &val);
			else
				ret = abx500_get_register_interruptible(di->dev,
						AB8500_USB, AB8500_USB_LINK1_STAT_REG, &val);

			
			status = (val & link_status) >> 3;
			if (status == USB_STAT_HM_IDGND ||
					status == USB_STAT_SUP_NO_IDGND_VBUS ||
					status == USB_STAT_SUP_IDGND_VBUS) {
				BATT_LOG("USB Type - USB host - status = 0x%02x, Charging not allowed", status);
				di->max_usb_in_curr = USB_CH_IP_CUR_LVL_0P05;
				ab8500_charger_set_usb_connected(di, false);
				ab8500_power_supply_changed(di, &di->usb_chg.psy);
				return;
			}
			
			BATT_LOG("USB link status= 0x%02x\n", status);
			di->invalid_charger_detect_state = 2;
		}
	} else {
		di->invalid_charger_detect_state = 0;
	}
	

#if 0 
	if (!(detected_chargers & USB_PW_CONN)) {
		di->vbus_detected = 0;
		ab8500_charger_set_usb_connected(di, false);
		ab8500_power_supply_changed(di, &di->usb_chg.psy);

		if (!(detected_chargers & AC_PW_CONN)) {
			di->ac.charger_connected = 0;
			di->ac_conn = false;
			di->cable_type = CHARGER_BATTERY;
			power_supply_changed(&di->ac_chg.psy);
			sysfs_notify(&di->ac_chg.psy.dev->kobj, NULL, "present");
		}
		
#else
#if 0
	if (detected_chargers == NO_PW_CONN) {
		di->vbus_detected = 0;
#else 
	if (di->vbus_detected == 0) {
#endif
		if (di->usb.charger_connected == 1) {
			ab8500_charger_set_usb_connected(di, false);
			ab8500_power_supply_changed(di, &di->usb_chg.psy);
		}
		if (di->ac.charger_connected == 1) {
			di->ac_conn = false;
			ab8500_charger_set_usb_connected(di, false);
			ab8500_power_supply_changed(di, &di->ac_chg.psy);
		}
#endif 
	} else {
		 

		
		
		
		
		
		
		

		ret = ab8500_charger_read_usb_type(di);
		if (!ret) {
		#if 0 
			if (di->usb_device_is_unrecognised) {
				pr_debug(DRIVER_ZONE
					"Potential Legacy Charger device. "
					"Delay work for %d msec for USB enum "
					"to finish",
					WAIT_FOR_USB_ENUMERATION);
				queue_delayed_work(di->charger_wq,
					&di->attach_work,
					msecs_to_jiffies(WAIT_FOR_USB_ENUMERATION));
			} else {
				queue_delayed_work(di->charger_wq,
							&di->attach_work, 0);
			}
		#else 
			if (di->cable_type == CHARGER_USB) { 
				if (di->ac.charger_connected == 1) {
					di->ac_conn = false;
					di->ac.charger_connected = 0;
					power_supply_changed(&di->ac_chg.psy);
					sysfs_notify(&di->ac_chg.psy.dev->kobj, NULL, "present");
				}

				
				if (!di->usb.charger_online) {
					if(htc_battery_get_phone_call_status())
						ret = ab8500_charger_set_vbus_in_curr(di, USB_CH_IN_CUR_MAX_LVL_PHONE_CALL);
					else
						ret = ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
					if (ret)
						return;
				}

				ab8500_charger_set_usb_connected(di, true);
				ab8500_power_supply_changed(di, &di->usb_chg.psy);
			}

			if (di->cable_type == CHARGER_AC) { 
				if (di->usb.charger_connected == 1) {
					di->usb.charger_connected = 0;
					power_supply_changed(&di->usb_chg.psy);
					sysfs_notify(&di->usb_chg.psy.dev->kobj, NULL, "present");
				}

				di->ac_conn = true;

				if (!di->ac.charger_online) {
					if(htc_battery_get_phone_call_status())
						ret = ab8500_charger_set_vbus_in_curr(di, USB_CH_IN_CUR_MAX_LVL_PHONE_CALL);
					else
						ret = ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
					if (ret)
						return;
				}

				ab8500_charger_set_usb_connected(di, true);
				ab8500_power_supply_changed(di, &di->ac_chg.psy);
			}
		#endif 
		} else if (ret == -ENXIO) {
			
			ab8500_charger_set_usb_connected(di, false);
			ab8500_power_supply_changed(di, &di->usb_chg.psy);
		}
	}
}

static void ab8500_charger_usb_state_changed_work(struct work_struct *work)
{
	int ret;
	unsigned long flags;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, usb_state_changed_work);

	if (!di->vbus_detected)
		return;

	spin_lock_irqsave(&di->usb_state.usb_lock, flags);
	di->usb_state.usb_changed = false;
	spin_unlock_irqrestore(&di->usb_state.usb_lock, flags);

	msleep(250);

	if (di->usb_state.usb_changed)
		return;

	BATT_LOG("charger_usb_state_changed_work USB state: 0x%02x mA: %d",
		di->usb_state.state, di->usb_state.usb_current);

	switch (di->usb_state.state) {
	case AB8500_BM_USB_STATE_RESET_HS:
	case AB8500_BM_USB_STATE_RESET_FS:
	case AB8500_BM_USB_STATE_SUSPEND:
	case AB8500_BM_USB_STATE_MAX:
	#if 0 
		ab8500_charger_set_usb_connected(di, false);
		ab8500_power_supply_changed(di, &di->usb_chg.psy);
	#endif 
		break;

	case AB8500_BM_USB_STATE_RESUME:
		msleep(1000);
		
	case AB8500_BM_USB_STATE_CONFIGURED:
		if (!ab8500_charger_get_usb_cur(di)) {
			
			ret = ab8500_charger_set_vbus_in_curr(di,
					di->max_usb_in_curr);
			if (ret)
				return;

			ab8500_charger_set_usb_connected(di, true);
			ab8500_power_supply_changed(di, &di->usb_chg.psy);
		}
		break;

	default:
		break;
	};
}

static void ab8500_charger_check_usbchargernotok_work(struct work_struct *work)
{
	int ret;
	u8 reg_value;
	bool prev_status;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, check_usbchgnotok_work.work);

	
	ret = abx500_get_register_interruptible(di->dev,
		AB8500_CHARGER, AB8500_CH_USBCH_STAT2_REG, &reg_value);
	if (ret < 0) {
		BATT_ERR("charger_check_usbchargernotok_work, read failed");
		return;
	}
	prev_status = di->flags.usbchargernotok;

	if (reg_value & VBUS_CH_NOK) {
		di->flags.usbchargernotok = true;
		
		queue_delayed_work(di->charger_wq,
			&di->check_usbchgnotok_work, HZ);
	} else {
		di->flags.usbchargernotok = false;
		di->flags.vbus_collapse = false;
	}

	if (prev_status != di->flags.usbchargernotok)
		ab8500_power_supply_changed(di, &di->usb_chg.psy);
}

static void ab8500_charger_check_main_thermal_prot_work(
	struct work_struct *work)
{
	int ret;
	u8 reg_value;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, check_main_thermal_prot_work);

	
	ret = abx500_get_register_interruptible(di->dev,
		AB8500_CHARGER, AB8500_CH_STATUS2_REG, &reg_value);
	if (ret < 0) {
		BATT_ERR("charger_check_main_thermal_prot_work, read failed");
		return;
	}
	if (reg_value & MAIN_CH_TH_PROT)
		di->flags.main_thermal_prot = true;
	else
		di->flags.main_thermal_prot = false;

	ab8500_power_supply_changed(di, &di->ac_chg.psy);
}

static void ab8500_charger_check_usb_thermal_prot_work(
	struct work_struct *work)
{
	int ret;
	u8 reg_value;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, check_usb_thermal_prot_work);

	
	ret = abx500_get_register_interruptible(di->dev,
		AB8500_CHARGER, AB8500_CH_USBCH_STAT2_REG, &reg_value);
	if (ret < 0) {
		BATT_ERR("charger_check_usb_thermal_prot_work, read failed");
		return;
	}
	if (reg_value & USB_CH_TH_PROT)
		di->flags.usb_thermal_prot = true;
	else
		di->flags.usb_thermal_prot = false;

	ab8500_power_supply_changed(di, &di->usb_chg.psy);
}

static irqreturn_t ab8500_charger_mainchunplugdet_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("Main charger unplugged");
	queue_work(di->charger_wq, &di->ac_work);

	cancel_delayed_work_sync(&di->ac_charger_attached_work);
	mutex_lock(&di->charger_attached_mutex);
	if (wake_lock_active(&di->ac_charger_attached_wake_lock))
		wake_unlock(&di->ac_charger_attached_wake_lock);
	mutex_unlock(&di->charger_attached_mutex);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_mainchplugdet_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("Main charger plugged");
	queue_work(di->charger_wq, &di->ac_work);

	mutex_lock(&di->charger_attached_mutex);
	if (!wake_lock_active(&di->ac_charger_attached_wake_lock))
		wake_lock(&di->ac_charger_attached_wake_lock);
	mutex_unlock(&di->charger_attached_mutex);
	queue_delayed_work(di->charger_wq,
			   &di->ac_charger_attached_work,
			   HZ);
	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_mainextchnotok_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("Main charger not ok");
	di->flags.mainextchnotok = true;
	ab8500_power_supply_changed(di, &di->ac_chg.psy);

	
	queue_delayed_work(di->charger_wq, &di->check_hw_failure_work, 0);

	return IRQ_HANDLED;
}

static void ab8500_charger_vbus_drop_end_work(struct work_struct *work)
{
	int ret;

	struct ab8500_charger *di = container_of(work,
		struct ab8500_charger, vbus_drop_end_work.work);

	di->flags.vbus_drop_end = false;

	
	ret = abx500_set_register_interruptible(di->dev,
		AB8500_CHARGER,
		AB8500_USBCH_CTRL1_REG, 0);
	if (ret) {
		dev_err(di->dev, "%s write failed\n", __func__);
		return;
	}
	dev_dbg(di->dev, "Disabling charger [ret: %d]\n", ret);

	
	ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER, AB8500_CHARGER_CTRL,
			VBUS_DROP_COUNT_RESET);
	if (ret) {
		dev_err(di->dev, "%s write failed\n", __func__);
		return;
	}
	dev_dbg(di->dev, "Resetting drop counter [ret: %d]\n", ret);

	
	ret = abx500_mask_and_set_register_interruptible(
		di->dev, AB8500_CHARGER, AB8500_USBCH_CTRL2_REG,
			USB_CH_AUTO_IN_CURR_LIM_ENA,
			USB_CH_AUTO_IN_CURR_LIM_DIS);
	if (ret) {
		dev_err(di->dev, "%s write failed\n", __func__);
		return;
	}
	dev_dbg(di->dev, "Disable Auto input current Limitation [ret: %d]\n", ret);

	
	ret = abx500_mask_and_set_register_interruptible(
		di->dev, AB8500_CHARGER, AB8500_USBCH_CTRL2_REG,
			USB_CH_AUTO_IN_CURR_LIM_ENA,
			USB_CH_AUTO_IN_CURR_LIM_ENA);
	if (ret) {
		dev_err(di->dev, "%s write failed\n", __func__);
		return;
	}
	dev_dbg(di->dev, "Enable Auto input current Limitation [ret: %d]\n", ret);

	
	ret = abx500_mask_and_set_register_interruptible(
		di->dev, AB8500_CHARGER, AB8500_USBCH_CTRL1_REG,
			(USB_CH_ENA | USB_CHG_NO_OVERSHOOT_ENA_N),
			(USB_CH_ENA | USB_CHG_NO_OVERSHOOT_ENA_N));
	if (ret) {
		dev_err(di->dev, "%s write failed\n", __func__);
		return;
	}
	dev_dbg(di->dev, "Re-enabling charger [ret: %d]\n", ret);

	if (di->usb.charger_connected)
		ab8500_charger_set_vbus_in_curr(di, di->max_usb_in_curr);
}

static irqreturn_t ab8500_charger_mainchthprotr_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG(
		"Die temp above Main charger thermal protection threshold");
	queue_work(di->charger_wq, &di->check_main_thermal_prot_work);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_mainchthprotf_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG(
		"Die temp ok for Main charger thermal protection threshold");
	queue_work(di->charger_wq, &di->check_main_thermal_prot_work);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_vbusdetf_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("VBUS falling detected");
	is_vbus_falling = true; 
	queue_work(di->charger_wq, &di->detect_usb_type_work);

	queue_delayed_work(di->charger_wq, &di->check_link_status_work, 1 * HZ); 

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_vbusdetr_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	di->vbus_detected = true;
	BATT_LOG("VBUS rising detected");
	queue_work(di->charger_wq, &di->detect_usb_type_work);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_usblinkstatus_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("USB link status changed");

	if (delayed_work_pending(&di->check_link_status_work)) 
		cancel_delayed_work(&di->check_link_status_work);

    
	if (timer_pending(&di->reserved_link_status_timer)) {
		del_timer(&di->reserved_link_status_timer);
		const_current = 0;
	}

	queue_work(di->charger_wq, &di->usb_link_status_work);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_usbchthprotr_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG(
		"Die temp above USB charger thermal protection threshold");
	queue_work(di->charger_wq, &di->check_usb_thermal_prot_work);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_usbchthprotf_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG(
		"Die temp ok for USB charger thermal protection threshold");
	queue_work(di->charger_wq, &di->check_usb_thermal_prot_work);

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_usbchargernotokr_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("Not allowed USB charger detected");
	 

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_chwdexp_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("Charger watchdog expired");

	if (di->ac.charger_online) {
		di->ac.wd_expired = true;
		ab8500_power_supply_changed(di, &di->ac_chg.psy);
	}
	if (di->usb.charger_online) {
		di->usb.wd_expired = true;
		ab8500_power_supply_changed(di, &di->usb_chg.psy);
	}

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_vbuschdropend_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	dev_dbg(di->dev, "VBUS charger drop ended\n");
	di->flags.vbus_drop_end = true;
	queue_delayed_work(di->charger_wq, &di->vbus_drop_end_work,
		round_jiffies(300 * HZ));

	return IRQ_HANDLED;
}

static irqreturn_t ab8500_charger_vbusovv_handler(int irq, void *_di)
{
	struct ab8500_charger *di = _di;

	BATT_LOG("VBUS overvoltage detected");
	di->flags.vbus_ovv = true;
	ab8500_power_supply_changed(di, &di->usb_chg.psy);

	
	queue_delayed_work(di->charger_wq, &di->check_hw_failure_work, 0);

	return IRQ_HANDLED;
}

static int ab8500_charger_ac_get_property(struct power_supply *psy,
	enum power_supply_property psp,
	union power_supply_propval *val)
{
	struct ab8500_charger *di;
	int ret;

	di = to_ab8500_charger_ac_device_info(psy_to_ux500_charger(psy));

	switch (psp) {
	case POWER_SUPPLY_PROP_HEALTH:
		if (di->flags.mainextchnotok)
			val->intval = POWER_SUPPLY_HEALTH_UNSPEC_FAILURE;
		else if (di->ac.wd_expired || di->usb.wd_expired)
			val->intval = POWER_SUPPLY_HEALTH_DEAD;
		else if (di->flags.main_thermal_prot)
			val->intval = POWER_SUPPLY_HEALTH_OVERHEAT;
		else
			val->intval = POWER_SUPPLY_HEALTH_GOOD;
		break;
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = di->ac.charger_online;
		
		if (di->cable_type == CHARGER_AC
			&& (htc_battery_get_charging_status() == POWER_SUPPLY_STATUS_FULL
			|| htc_battery_get_full_level_flag())) 
			val->intval = 1;
		
		if (di->vbus_detected && htc_battery_get_low_high_temp_event()) {
			int temp = htc_battery_get_temp();
			if (temp > 45 || temp <= 2)
				val->intval = 1;
		}
		
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = di->ac.charger_connected;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		ret = ab8500_charger_get_ac_voltage(di);
		if (ret >= 0)
			di->ac.charger_voltage = ret;
		
		val->intval = di->ac.charger_voltage * 1000;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_AVG:
		di->ac.cv_active = ab8500_charger_ac_cv(di);
		val->intval = di->ac.cv_active;
		break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		ret = ab8500_charger_get_ac_current(di);
		if (ret >= 0)
			di->ac.charger_current = ret;
		val->intval = di->ac.charger_current * 1000;
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

static int ab8500_charger_usb_get_property(struct power_supply *psy,
	enum power_supply_property psp,
	union power_supply_propval *val)
{
	struct ab8500_charger *di;
	int ret;

	di = to_ab8500_charger_usb_device_info(psy_to_ux500_charger(psy));

	switch (psp) {
	case POWER_SUPPLY_PROP_HEALTH:
		if (di->flags.usbchargernotok)
			val->intval = POWER_SUPPLY_HEALTH_UNSPEC_FAILURE;
		else if (di->ac.wd_expired || di->usb.wd_expired)
			val->intval = POWER_SUPPLY_HEALTH_DEAD;
		else if (di->flags.usb_thermal_prot)
			val->intval = POWER_SUPPLY_HEALTH_OVERHEAT;
		else if (di->flags.vbus_ovv)
			val->intval = POWER_SUPPLY_HEALTH_OVERVOLTAGE;
		else
			val->intval = POWER_SUPPLY_HEALTH_GOOD;
		break;
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval = di->usb.charger_online;
		
		if (di->cable_type == CHARGER_USB
			&& (htc_battery_get_charging_status() == POWER_SUPPLY_STATUS_FULL
			|| htc_battery_get_full_level_flag())) 
			val->intval = 1;
		
		if (di->vbus_detected && htc_battery_get_low_high_temp_event()) {
			int temp = htc_battery_get_temp();
			if (temp > 45 || temp <= 2)
				val->intval = 1;
		}
		
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = di->usb.charger_connected;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		ret = ab8500_charger_get_vbus_voltage(di);
		if (ret >= 0)
			di->usb.charger_voltage = ret;
		val->intval = di->usb.charger_voltage * 1000;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_AVG:
		di->usb.cv_active = ab8500_charger_usb_cv(di);
		val->intval = di->usb.cv_active;
		break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		ret = ab8500_charger_get_usb_current(di);
		if (ret >= 0)
			di->usb.charger_current = ret;
		val->intval = di->usb.charger_current * 1000;
		break;
	case POWER_SUPPLY_PROP_CURRENT_AVG:
		if (di->flags.vbus_collapse)
			val->intval = 1;
		else
			val->intval = 0;
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

#define RTC_BUP_CONNECTED      0x08
static int ab8500_charger_init_hw_registers(struct ab8500_charger *di)
{
	int ret = 0;

	
	if (!is_ab8500_1p1_or_earlier(di->parent)) {
		ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER,
			AB8500_CH_VOLT_LVL_MAX_REG, CH_VOL_LVL_4P6);
		if (ret) {
			BATT_ERR(
				"failed to set CH_VOLT_LVL_MAX_REG");
			goto out;
		}

		ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER,
			AB8500_CH_OPT_CRNTLVL_MAX_REG, CH_OP_CUR_LVL_1P6);
		if (ret) {
			BATT_ERR(
				"failed to set CH_OPT_CRNTLVL_MAX_REG");
			goto out;
		}
	}

	
	if (is_ab8505(di->parent))
		ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER,
			AB8500_USBCH_CTRL2_REG,
			AB8505_VBUS_OVV_SELECT_6P3V | VBUS_AUTO_IN_CURR_LIM_ENA);
	else
		ret = abx500_set_register_interruptible(di->dev,
			AB8500_CHARGER,
			AB8500_USBCH_CTRL2_REG,
			VBUS_OVV_SELECT_6P3V | VBUS_AUTO_IN_CURR_LIM_ENA);
	if (ret) {
		BATT_ERR("failed to set VBUS OVV");
		goto out;
	}

	
	ret = abx500_set_register_interruptible(di->dev,
		AB8500_OTP_EMUL, AB8500_OTP_CONF_15, OTP_ENABLE_WD);
	if (ret) {
		BATT_ERR("failed to enable main WD in OTP");
		goto out;
	}

	
	ret = abx500_set_register_interruptible(di->dev,
		AB8500_SYS_CTRL2_BLOCK,
		AB8500_MAIN_WDOG_CTRL_REG, MAIN_WDOG_ENA);
	if (ret) {
		BATT_ERR("failed to enable main watchdog");
		goto out;
	}

	udelay(63);

	
	ret = abx500_set_register_interruptible(di->dev,
		AB8500_SYS_CTRL2_BLOCK,
		AB8500_MAIN_WDOG_CTRL_REG,
		(MAIN_WDOG_ENA | MAIN_WDOG_KICK));
	if (ret) {
		BATT_ERR("failed to kick main watchdog");
		goto out;
	}

	
	ret = abx500_set_register_interruptible(di->dev,
		AB8500_SYS_CTRL2_BLOCK,
		AB8500_MAIN_WDOG_CTRL_REG, MAIN_WDOG_DIS);
	if (ret) {
		BATT_ERR("failed to disable main watchdog");
		goto out;
	}

	
	ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
		AB8500_CH_WD_TIMER_REG, WD_TIMER);
	if (ret) {
		BATT_ERR("failed to set charger watchdog timeout");
		goto out;
	}

	
	
	ret = abx500_mask_and_set_register_interruptible(di->dev,
					AB8500_RTC, AB8500_RTC_CTRL_REG,
					 RTC_BUP_CONNECTED, RTC_BUP_CONNECTED);
	 if (ret < 0)
			 dev_err(di->dev, "%s mask and set failed\n", __func__);

	ret = abx500_set_register_interruptible(di->dev,
		AB8500_RTC,
		AB8500_RTC_BACKUP_CHG_REG,
		di->bat->bkup_bat_v |
		di->bat->bkup_bat_i);
	if (ret) {
		BATT_ERR("failed to setup backup battery charging");
		goto out;
	}

	
	abx500_mask_and_set_register_interruptible(di->dev,
		AB8500_RTC, AB8500_RTC_CTRL_REG,
		RTC_BUP_CH_ENA, RTC_BUP_CH_ENA);
	if (ret < 0)
		BATT_ERR("charger_check_usb_thermal_prot_work, mask and set failed");

out:
	return ret;
}

static struct ab8500_charger_interrupts ab8500_charger_irq[] = {
	{"MAIN_CH_UNPLUG_DET", ab8500_charger_mainchunplugdet_handler},
	{"MAIN_CHARGE_PLUG_DET", ab8500_charger_mainchplugdet_handler},
	{"MAIN_EXT_CH_NOT_OK", ab8500_charger_mainextchnotok_handler},
	{"MAIN_CH_TH_PROT_R", ab8500_charger_mainchthprotr_handler},
	{"MAIN_CH_TH_PROT_F", ab8500_charger_mainchthprotf_handler},
	{"VBUS_DET_F", ab8500_charger_vbusdetf_handler},
	{"VBUS_DET_R", ab8500_charger_vbusdetr_handler},
	{"USB_LINK_STATUS", ab8500_charger_usblinkstatus_handler},
	{"USB_CH_TH_PROT_R", ab8500_charger_usbchthprotr_handler},
	{"USB_CH_TH_PROT_F", ab8500_charger_usbchthprotf_handler},
	{"USB_CHARGER_NOT_OKR", ab8500_charger_usbchargernotokr_handler},
	{"VBUS_OVV", ab8500_charger_vbusovv_handler},
	{"CH_WD_EXP", ab8500_charger_chwdexp_handler},
	{"VBUS_CH_DROP_END", ab8500_charger_vbuschdropend_handler},
};

static int ab8500_charger_usb_notifier_call(struct notifier_block *nb,
		unsigned long event, void *power)
{
	struct ab8500_charger *di =
		container_of(nb, struct ab8500_charger, nb);
	enum ab8500_usb_state bm_usb_state;
	unsigned mA = *((unsigned *)power);

	if (di == NULL)
		return NOTIFY_DONE;

	return NOTIFY_OK; 

	if (event != USB_EVENT_VBUS) {
		BATT_LOG("not a standard host, returning");
		return NOTIFY_DONE;
	}

	if ((di->usb_state.usb_current == 2) && (mA > 2))
		bm_usb_state = AB8500_BM_USB_STATE_RESUME;
	else if (mA == 0)
		bm_usb_state = AB8500_BM_USB_STATE_RESET_HS;
	else if (mA == 2)
		bm_usb_state = AB8500_BM_USB_STATE_SUSPEND;
	else if (mA >= 8) 
		bm_usb_state = AB8500_BM_USB_STATE_CONFIGURED;
	else 
		bm_usb_state = AB8500_BM_USB_STATE_RESET_FS;

	BATT_LOG("charger_usb_notifier_call, usb_state: 0x%02x mA: %d",
		bm_usb_state, mA);

	spin_lock(&di->usb_state.usb_lock);
	di->usb_state.usb_changed = true;
	spin_unlock(&di->usb_state.usb_lock);

	di->usb_state.state = bm_usb_state;
	di->usb_state.usb_current = mA;

	queue_work(di->charger_wq, &di->usb_state_changed_work);

	return NOTIFY_OK;
}

static int ab8500_charger_usb_en(struct ux500_charger *charger,
		int enable, int vset, int ich_out);
bool htc_battery_stop_charging(void)
{
	if (static_di == NULL)
	return false;
	BATT_LOG("battery_stop_charging");

	ab8500_charger_usb_en(&static_di->usb_chg, 0, 0, 0);

	return true;
}
EXPORT_SYMBOL(htc_battery_stop_charging);

#if defined(CONFIG_PM)
static int ab8500_charger_resume(struct platform_device *pdev)
{
	int ret;
	struct ab8500_charger *di = platform_get_drvdata(pdev);

	if (di->ac_conn && is_ab8500_1p1_or_earlier(di->parent)) {
		ret = abx500_set_register_interruptible(di->dev, AB8500_CHARGER,
			AB8500_CHARG_WD_CTRL, CHARG_WD_KICK);
		if (ret)
			BATT_ERR("Failed to kick WD!");

		
		if (!delayed_work_pending(
			&di->kick_wd_work)) {
			queue_delayed_work(di->charger_wq, &di->kick_wd_work,
				round_jiffies(WD_KICK_INTERVAL));
		}
	}

	
	if (di->flags.mainextchnotok || di->flags.vbus_ovv) {
		queue_delayed_work(di->charger_wq,
			&di->check_hw_failure_work, 0);
	}

	if (di->flags.vbus_drop_end)
		queue_delayed_work(di->charger_wq, &di->vbus_drop_end_work, 0);

	return 0;
}

static int ab8500_charger_suspend(struct platform_device *pdev,
	pm_message_t state)
{
	struct ab8500_charger *di = platform_get_drvdata(pdev);

	
	if (delayed_work_pending(&di->check_hw_failure_work))
		cancel_delayed_work(&di->check_hw_failure_work);

	if (delayed_work_pending(&di->vbus_drop_end_work))
		cancel_delayed_work(&di->vbus_drop_end_work);

	flush_delayed_work_sync(&di->attach_work);
	flush_delayed_work_sync(&di->usb_charger_attached_work);
	flush_delayed_work_sync(&di->ac_charger_attached_work);
	flush_delayed_work_sync(&di->check_usbchgnotok_work);
	flush_delayed_work_sync(&di->check_vbat_work);
	flush_delayed_work_sync(&di->kick_wd_work);

	flush_work_sync(&di->usb_link_status_work);
	flush_work_sync(&di->ac_work);
	flush_work_sync(&di->detect_usb_type_work);

	return 0;
}
#else
#define ab8500_charger_suspend      NULL
#define ab8500_charger_resume       NULL
#endif

static int __devexit ab8500_charger_remove(struct platform_device *pdev)
{
	struct ab8500_charger *di = platform_get_drvdata(pdev);
	int i, irq, ret;

	
	ab8500_charger_ac_en(&di->ac_chg, false, 0, 0);

	
	ab8500_charger_usb_en(&di->usb_chg, false, 0, 0);

	
	for (i = 0; i < ARRAY_SIZE(ab8500_charger_irq); i++) {
		irq = platform_get_irq_byname(pdev, ab8500_charger_irq[i].name);
		free_irq(irq, di);
	}

	if(di->regu)
		regulator_disable(di->regu);
	
	regulator_put(di->regu);

	
	ret = abx500_mask_and_set_register_interruptible(di->dev,
		AB8500_RTC, AB8500_RTC_CTRL_REG, RTC_BUP_CH_ENA, 0);
	if (ret < 0)
		BATT_ERR("charger_remove, mask and set failed");

	otg_unregister_notifier(di->otg, &di->nb);
	otg_put_transceiver(di->otg);

	
	destroy_workqueue(di->charger_wq);
	destroy_workqueue(di->reserved_link_status_wq); 

	
	del_timer(&di->reserved_link_status_timer); 

	flush_scheduled_work();
	if(di->usb_chg.enabled)
		power_supply_unregister(&di->usb_chg.psy);
	if(di->ac_chg.enabled)
		power_supply_unregister(&di->ac_chg.psy);

	platform_set_drvdata(pdev, NULL);
	kfree(di);

	return 0;
}

static int __devinit ab8500_charger_probe(struct platform_device *pdev)
{
#if 1
	int irq, i, charger_status, ret = 0, ch_stat;
#else 
	int irq, i, ret = 0;
#endif 
	struct ab8500_platform_data *plat;

	struct ab8500_charger *di =
		kzalloc(sizeof(struct ab8500_charger), GFP_KERNEL);
	if (!di)
		return -ENOMEM;

	BATT_LOG("charger_probe");

	
	static_di = di;
	connect_type = CONNECT_TYPE_NONE;
	

	
	di->dev = &pdev->dev;
	di->parent = dev_get_drvdata(pdev->dev.parent);
	di->gpadc = ab8500_gpadc_get();

	
	spin_lock_init(&di->usb_state.usb_lock);

	plat = dev_get_platdata(di->parent->dev);

	
	if (!plat->charger) {
		BATT_ERR("no charger platform data supplied");
		ret = -EINVAL;
		goto free_device_info;
	}
	di->pdata = plat->charger;

	
	if (!plat->battery) {
		BATT_ERR("no battery platform data supplied");
		ret = -EINVAL;
		goto free_device_info;
	}
	di->bat = plat->battery;
	di->autopower = false;
	di->invalid_charger_detect_state = 0;

	
	
	di->ac_chg.psy.name = "ab8500_ac";
	di->ac_chg.psy.type = POWER_SUPPLY_TYPE_MAINS;
	di->ac_chg.psy.properties = ab8500_charger_ac_props;
	di->ac_chg.psy.num_properties = ARRAY_SIZE(ab8500_charger_ac_props);
	di->ac_chg.psy.get_property = ab8500_charger_ac_get_property;
	di->ac_chg.psy.supplied_to = di->pdata->supplied_to;
	di->ac_chg.psy.num_supplicants = di->pdata->num_supplicants;
	
	di->ac_chg.ops.enable = &ab8500_charger_ac_en;
	di->ac_chg.ops.kick_wd = &ab8500_charger_watchdog_kick;
	di->ac_chg.ops.update_curr = &ab8500_charger_update_charger_current;
	di->ac_chg.max_out_volt = ab8500_charger_voltage_map[
		ARRAY_SIZE(ab8500_charger_voltage_map) - 1];
	di->ac_chg.max_out_curr = ab8500_charger_current_map[
		ARRAY_SIZE(ab8500_charger_current_map) - 1];
	di->ac_chg.wdt_refresh = CHG_WD_INTERVAL;
	di->ac_chg.enabled = di->pdata->ac_enabled;
	di->ac_chg.external = false;

	
	
	di->usb_chg.psy.name = "ab8500_usb";
	di->usb_chg.psy.type = POWER_SUPPLY_TYPE_USB;
	di->usb_chg.psy.properties = ab8500_charger_usb_props;
	di->usb_chg.psy.num_properties = ARRAY_SIZE(ab8500_charger_usb_props);
	di->usb_chg.psy.get_property = ab8500_charger_usb_get_property;
	di->usb_chg.psy.supplied_to = di->pdata->supplied_to;
	di->usb_chg.psy.num_supplicants = di->pdata->num_supplicants;
	
	di->usb_chg.ops.enable = &ab8500_charger_usb_en;
	di->usb_chg.ops.kick_wd = &ab8500_charger_watchdog_kick;
	di->usb_chg.ops.update_curr = &ab8500_charger_update_charger_current;
	di->usb_chg.max_out_volt = ab8500_charger_voltage_map[
		ARRAY_SIZE(ab8500_charger_voltage_map) - 1];
	di->usb_chg.max_out_curr = ab8500_charger_current_map[
		ARRAY_SIZE(ab8500_charger_current_map) - 1];
	di->usb_chg.wdt_refresh = CHG_WD_INTERVAL;
	di->usb_chg.enabled = di->pdata->usb_enabled;
	di->usb_chg.external = false;
	di->usb_state.usb_current = -1;

	
	if ((is_ab8505(di->parent)
			|| is_ab9540(di->parent)
			|| is_ab8540(di->parent))
			&& di->bat->disable_nmos)
		di->smpl_workaround = true;

	
	di->charger_wq =
		create_singlethread_workqueue("ab8500_charger_wq");
	if (di->charger_wq == NULL) {
		BATT_ERR("failed to create work queue");
		goto free_device_info;
	}

	
	
	di->reserved_link_status_wq =
		create_singlethread_workqueue("ab8500_reserved_link_status_wq");
	if (di->reserved_link_status_wq == NULL) {
		BATT_ERR("failed to create work queue for reserved_link_status_wq\n");
		goto free_charger_wq;
	}

	
	wake_lock_init(&vbus_wake_lock, WAKE_LOCK_SUSPEND, "vbus_present");

	mutex_init(&di->charger_attached_mutex);

	
	INIT_DELAYED_WORK_DEFERRABLE(&di->check_hw_failure_work,
		ab8500_charger_check_hw_failure_work);
	INIT_DELAYED_WORK_DEFERRABLE(&di->check_usbchgnotok_work,
		ab8500_charger_check_usbchargernotok_work);

	INIT_DELAYED_WORK(&di->ac_charger_attached_work,
			  ab8500_charger_ac_attached_work);
	INIT_DELAYED_WORK(&di->usb_charger_attached_work,
			  ab8500_charger_usb_attached_work);

	INIT_DELAYED_WORK_DEFERRABLE(&di->kick_wd_work,
		ab8500_charger_kick_watchdog_work);

	INIT_DELAYED_WORK(&di->attach_work,
		ab8500_charger_usb_link_attach_work);

	INIT_DELAYED_WORK_DEFERRABLE(&di->check_vbat_work,
		ab8500_charger_check_vbat_work);

	
	INIT_DELAYED_WORK_DEFERRABLE(&di->check_link_status_work,
		ab8500_charger_check_link_status_work);

	INIT_DELAYED_WORK_DEFERRABLE(&di->vbus_drop_end_work,
		ab8500_charger_vbus_drop_end_work);

	
	INIT_WORK(&di->usb_link_status_work,
		ab8500_charger_usb_link_status_work);
	INIT_WORK(&di->ac_work, ab8500_charger_ac_work);
	INIT_WORK(&di->detect_usb_type_work,
		ab8500_charger_detect_usb_type_work);
	
	
	INIT_WORK(&di->reserved_link_status_work,
		ab8500_charger_usb_reserved_link_status_work);

	
	INIT_WORK(&di->notifier_work, battery_send_usb_connect_notify);

	INIT_WORK(&di->usb_state_changed_work,
		ab8500_charger_usb_state_changed_work);

	
	INIT_WORK(&di->check_main_thermal_prot_work,
		ab8500_charger_check_main_thermal_prot_work);
	INIT_WORK(&di->check_usb_thermal_prot_work,
		ab8500_charger_check_usb_thermal_prot_work);

	wake_lock_init(&di->usb_charger_attached_wake_lock, WAKE_LOCK_SUSPEND,
		       "usb_charger_attached_wake_lock");
	wake_lock_init(&di->ac_charger_attached_wake_lock, WAKE_LOCK_SUSPEND,
		       "ac_charger_attached_wake_lock");

	
	
	init_timer(&di->reserved_link_status_timer);
	di->reserved_link_status_timer.expires = jiffies + msecs_to_jiffies(1000);
	di->reserved_link_status_timer.data = (unsigned long)di;
	di->reserved_link_status_timer.function = &ab8500_charger_usb_reserved_link_status_timer_func;
	

	di->regu = regulator_get(di->dev, "vddadc");
	if (IS_ERR(di->regu)) {
		ret = PTR_ERR(di->regu);
		BATT_ERR("failed to get vddadc regulator");
	#if 0
		goto free_charger_wq;
	#else 
		goto free_reserved_link_status_wq;
	#endif
	}
	regulator_enable(di->regu);

	
	ret = ab8500_charger_init_hw_registers(di);
	if (ret) {
		BATT_ERR("failed to initialize ABB registers");
		goto free_regulator;
	}
#if !defined(CONFIG_CHARGER_PM2301)
	
	if(di->ac_chg.enabled) {
		ret = power_supply_register(di->dev, &di->ac_chg.psy);
		if (ret) {
			BATT_ERR("failed to register AC charger");
			goto free_regulator;
		}
	}
#endif
	
	if(di->usb_chg.enabled) {
		ret = power_supply_register(di->dev, &di->usb_chg.psy);
		if (ret) {
			BATT_ERR("failed to register USB charger");
			goto free_ac;
		}
	}

	di->otg = otg_get_transceiver();
	if (!di->otg) {
		BATT_ERR("failed to get otg transceiver");
		ret = -EINVAL;
		goto free_usb;
	}
	di->nb.notifier_call = ab8500_charger_usb_notifier_call;
	ret = otg_register_notifier(di->otg, &di->nb);
	if (ret) {
		BATT_ERR("failed to register otg notifier");
		goto put_otg_transceiver;
	}

#if 0
	
	charger_status = ab8500_charger_detect_chargers(di);
	if (charger_status & AC_PW_CONN) {
		di->ac.charger_connected = 1;
		di->ac_conn = true;
		ab8500_power_supply_changed(di, &di->ac_chg.psy);
		sysfs_notify(&di->ac_chg.psy.dev->kobj, NULL, "present");
	}

	if (charger_status & USB_PW_CONN) {
		di->vbus_detected = true;
		di->vbus_detected_start = true;
		queue_work(di->charger_wq,
			&di->detect_usb_type_work);
	}
#else 
	
	di->vbus_detected_start = true;
	queue_work(di->charger_wq, &di->detect_usb_type_work);
#endif 

	
	for (i = 0; i < ARRAY_SIZE(ab8500_charger_irq); i++) {
		irq = platform_get_irq_byname(pdev, ab8500_charger_irq[i].name);
		ret = request_threaded_irq(irq, NULL, ab8500_charger_irq[i].isr,
			IRQF_SHARED | IRQF_NO_SUSPEND,
			ab8500_charger_irq[i].name, di);

		if (ret != 0) {
			BATT_ERR("failed to request %s IRQ %d: %d"
				, ab8500_charger_irq[i].name, irq, ret);
			goto free_irq;
		}
	}

	platform_set_drvdata(pdev, di);

#if 1 
	mutex_lock(&di->charger_attached_mutex);

	ch_stat = ab8500_charger_detect_chargers(di);

	if ((ch_stat & AC_PW_CONN) == AC_PW_CONN && g_batt_id != 0) { 
		if (!wake_lock_active(&di->ac_charger_attached_wake_lock)) {
			wake_lock(&di->ac_charger_attached_wake_lock);
			queue_delayed_work(di->charger_wq,
					   &di->ac_charger_attached_work,
					   HZ);
		}
	}
	if ((ch_stat & USB_PW_CONN) == USB_PW_CONN && g_batt_id != 0) { 
		if (!wake_lock_active(&di->usb_charger_attached_wake_lock)) {
			wake_lock(&di->usb_charger_attached_wake_lock);
			queue_delayed_work(di->charger_wq,
					   &di->usb_charger_attached_work,
					   HZ);
		}
	}

	mutex_unlock(&di->charger_attached_mutex);
#endif 

	return ret;

free_irq:
	otg_unregister_notifier(di->otg, &di->nb);

	
	for (i = i - 1; i >= 0; i--) {
		irq = platform_get_irq_byname(pdev, ab8500_charger_irq[i].name);
		free_irq(irq, di);
	}
put_otg_transceiver:
	otg_put_transceiver(di->otg);
free_usb:
	if(di->usb_chg.enabled)
		power_supply_unregister(&di->usb_chg.psy);
free_ac:
	if(di->ac_chg.enabled)
		power_supply_unregister(&di->ac_chg.psy);
free_regulator:
	regulator_put(di->regu);
free_reserved_link_status_wq:
	destroy_workqueue(di->reserved_link_status_wq);
free_charger_wq:
	destroy_workqueue(di->charger_wq);
free_device_info:
	kfree(di);

	return ret;
}

static struct platform_driver ab8500_charger_driver = {
	.probe = ab8500_charger_probe,
	.remove = __devexit_p(ab8500_charger_remove),
	.suspend = ab8500_charger_suspend,
	.resume = ab8500_charger_resume,
	.driver = {
		.name = "ab8500-charger",
		.owner = THIS_MODULE,
	},
};

static int __init ab8500_charger_init(void)
{
	return platform_driver_register(&ab8500_charger_driver);
}

static void __exit ab8500_charger_exit(void)
{
	platform_driver_unregister(&ab8500_charger_driver);
}

subsys_initcall_sync(ab8500_charger_init);
module_exit(ab8500_charger_exit);

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("Johan Palsson, Karl Komierowski, Arun R Murthy");
MODULE_ALIAS("platform:ab8500-charger");
MODULE_DESCRIPTION("AB8500 charger management driver");
