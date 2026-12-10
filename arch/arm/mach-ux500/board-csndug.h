/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * License terms: GNU General Public License (GPL) version 2
 */

#ifndef __BOARD_CSNDUG_H
#define __BOARD_CSNDUG_H

#define SHOW_DEBUG_MSG 0
#include <linux/mfd/abx500/ab8500-gpio.h>
#include <mach/gpio.h>

#if SHOW_DEBUG_MSG
#define CDBG(fmt, args...) printk("[CAM]" fmt, ##args)
#else
#define CDBG(fmt, args...)	
#endif

#define SNOWBALL_SDMMC_EN_GPIO		217
#define SNOWBALL_SDMMC_1V8_3V_GPIO	228
#define SNOWBALL_SDMMC_CD_GPIO		218

#define SNOWBALL_ACCEL_INT1_GPIO	163
#define SNOWBALL_ACCEL_INT2_GPIO	164
#define SNOWBALL_MAGNET_DRDY_GPIO	165

#define CSNDUG_GPIO_SIM1_DETECT_INT     93
#define CSNDUG_GPIO_SIM2_DETECT_INT     209

#define HREFV60_TOUCH_RST_GPIO		143
#define HREFV60_PROX_SENSE_GPIO		217
#define HREFV60_HAL_SW_GPIO		145
#define HREFV60_SDMMC_EN_GPIO		169
#define HREFV60_SDMMC_1V8_3V_GPIO	5
#define HREFV60_SDMMC_CD_GPIO		95
#define HREFV60_ACCEL_INT1_GPIO		82
#define HREFV60_ACCEL_INT2_GPIO		83
#define HREFV60_MAGNET_DRDY_GPIO	32
#define HREFV60_DISP1_RST_GPIO		65
#define HREFV60_DISP2_RST_GPIO		66
#define HREFV60_MMIO_XENON_CHARGE	170
#define HREFV60_XSHUTDOWN_SECONDARY_SENSOR 140
#define HREFV60_CAMERA_FLASH_ENABLE	21
#define XSHUTDOWN_PRIMARY_SENSOR	141
#define XSHUTDOWN_SECONDARY_SENSOR	142
#define CAMERA_FLASH_INT_PIN		7
#ifdef CONFIG_TOUCHSCREEN_SYNAPTICS_3K
#define MSM_TP_ATTz					(202)
#define MSM_V_TP_3V3_EN				(94)
#define MSM_TP_I2C_SDA				(17)
#define MSM_TP_I2C_SCL				(16)
#define MSM_TP_RSTz					(204)
#endif

#define CSNDUG_GPIO_COMPASS_RST     76
#define CSNDUG_GPIO_COMPASS_INT     77
#define CSNDUG_GPIO_GSENSOR_INT     159
#define CSNDUG_EVM_LAYOUTS		{ \
		{ { 0,  1, 0}, { 1,  0,  0}, {0, 0, -1} }, \
		{ { 0, -1, 0}, {-1,  0,  0}, {0, 0,  1} }, \
		{ { 1,  0, 0}, { 0, -1,  0}, {0, 0, -1} }, \
		{ { 1,  0, 0}, { 0,  0,  1}, {0, 1,  0} }  \
					}
#define CSNDUG_EVT_LAYOUTS		{ \
		{ { 0,  1, 0}, { 1,  0,  0}, {0, 0, -1} }, \
		{ { 0, -1, 0}, {-1,  0,  0}, {0, 0,  1} }, \
		{ { 1,  0, 0}, { 0, -1,  0}, {0, 0, -1} }, \
		{ { -1, 0, 0}, { 0,  0, 1}, {0, -1,  0} }  \
					}

#define CSNDUG_GPIO_I2C0_SCL		147
#define CSNDUG_GPIO_I2C0_SDA		148
#define CSNDUG_GPIO_I2C1_SCL		16
#define CSNDUG_GPIO_I2C1_SDA		17
#define CSNDUG_GPIO_I2C2_SDA		10
#define CSNDUG_GPIO_I2C2_SCL		11
#define CSNDUG_GPIO_I2C3_SDA              229
#define CSNDUG_GPIO_I2C3_SCL              230

#define CSNDUG_GPIO_NFC_IRQ               165
#define CSNDUG_GPIO_NFC_VEN               154
#define CSNDUG_GPIO_NFC_DL_MODE           162

#define CSNDUG_PS_VOUT              167

#define CSNDUG_AUD_UART_OEz			(192)
#define CSNDUG_AUD_HP_INz			(205)
#define CSNDUG_AUD_REMO_PRESz		(95)
#define CSNDUG_AUD_2V85_EN			(81)
#define CSNDUG_AUD_UART_SEL			(91)

#define MOP500_HDMI_RST_GPIO		196

#define GPIO_MAGNET_DRDY		MOP500_EGPIO(1)
#define GPIO_SDMMC_CD			MOP500_EGPIO(3)
#define GPIO_CAMERA_FLASH_ENABLE	MOP500_EGPIO(4)
#define GPIO_MMIO_XENON_CHARGE		MOP500_EGPIO(5)
#define GPIO_PROX_SENSOR		MOP500_EGPIO(7)
#define GPIO_HAL_SENSOR			MOP500_EGPIO(8)
#define GPIO_ACCEL_INT1			MOP500_EGPIO(10)
#define GPIO_ACCEL_INT2			MOP500_EGPIO(11)
#define GPIO_BU21013_CS			MOP500_EGPIO(13)
#define MOP500_DISP2_RST_GPIO		MOP500_EGPIO(14)
#define MOP500_DISP1_RST_GPIO		MOP500_EGPIO(15)

#define GPIO_SDMMC_EN			GPIO200_GPIO
#define GPIO_SDMMC_1V8_3V_SEL		AB8500_PIN_GPIO(35)

#define CSNDUG_GPIO_XMM_AP_WAKE               (64)
#define CSNDUG_GPIO_AP_XMM_WAKE               (71)
#define CSNDUG_GPIO_XMM_AP_FATAL              (67)
#define CSNDUG_GPIO_AP_XMM_FATAL              (70)
#define CSNDUG_GPIO_XMM_AP_STATUS             (65)
#define CSNDUG_GPIO_AP_XMM_STATUS             (66)
#define CSNDUG_GPIO_XMM_RESET                 (84)
#define CSNDUG_GPIO_XMM_PWR_EN                (83)	
#define CSNDUG_GPIO_XMM_USB_SEL               (85)
#define CSNDUG_GPIO_XMM_PWR_ON_OFF_SEL        (72)
#define CSNDUG_GPIO_GSM_SIM_DETECT            (209)


struct i2c_board_info;

extern void csndug_sdi_init(void);
extern void csndug_sdi_tc35892_init(void);
extern int csndug_get_acc_id(void);
void __init csndug_u8500uib_init(void);
void __init csndug_stuib_init(void);
void __init csndug_msp_init(void);
void __init csndug_pins_init(void);
void __init csndug_vibra_init(void);
void csndug_cyttsp_init(void);

int msp13_i2s_init(void);
int msp13_i2s_exit(void);

int __init csndug_wifi_init(void);
#endif
