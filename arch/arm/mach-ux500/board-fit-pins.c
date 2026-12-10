/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * License terms: GNU General Public License (GPL) version 2
 */

#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/gpio.h>
#include <linux/io.h>
#include <linux/string.h>
#ifdef CONFIG_TOUCHSCREEN_ATMEL
#include <linux/atmel_qt602240.h>
#endif
#ifdef CONFIG_TOUCHSCREEN_HIMAX
#include <linux/himax8526a.h>
#endif

#include <asm/mach-types.h>
#include <plat/pincfg.h>
#include <plat/gpio-nomadik.h>
#include <linux/mfd/abx500/ab8500-gpio.h>

#include <mach/hardware.h>
#include <mach/suspend.h>

#include "pins-db8500.h"
#include "pins.h"
#include <mach/board_htc.h>
#include "board-pins-sleep-force.h"

enum custom_pin_cfg_t {
	PINS_FOR_DEFAULT,
	PINS_FOR_U9500,
};

static enum custom_pin_cfg_t pinsfor;

static pin_cfg_t fit_pins_common[] = {

	/* pin 0-3 GPS */
	GPIO0_GPIO | PIN_INPUT_PULLUP,	/* GPS_CTS */
	GPIO1_GPIO | PIN_OUTPUT_HIGH,	/* GPS_RTS */
	GPIO2_GPIO | PIN_INPUT_PULLUP,	/* GPS_RX */
	GPIO3_GPIO | PIN_OUTPUT_HIGH,	/* GPS_TX */

	/* pin 4-5, Audio audience  */
	GPIO4_GPIO | PIN_INPUT_PULLUP, /* AUD_UART_RX */
	GPIO5_GPIO | PIN_OUTPUT_HIGH,  /* AUD_UART_TX */

	/* pin 6-7, Camera2 */
	GPIO6_GPIO | PIN_OUTPUT_LOW, /* CAM2_PWDN */
	GPIO7_GPIO | PIN_OUTPUT_LOW, /* CAM2_RST */

	/* pin 8-9, Camera */
	GPIO8_GPIO | PIN_OUTPUT_LOW, /* CAM_I2C_SDA */
	GPIO9_GPIO | PIN_OUTPUT_LOW, /* CAM_I2C_SCL */

	#if 0
	/* pin 10-11, AUDIENCE I2C Data */
	GPIO10_I2C2_SDA,	/* I2C2_SDA */
	GPIO11_I2C2_SCL,	/* I2C2_SCL */
	#else
	GPIO10_GPIO | PIN_INPUT_NOPULL, /* I2C2_SDA disabled */
	GPIO11_GPIO | PIN_INPUT_NOPULL, /* I2C2_SCL disabled */
	#endif

	/* pin 12-15 BT AUDIO Codec I2S BCM4329 */
	GPIO12_MSP0_TXD | PIN_INPUT_PULLDOWN,	/* AUD_BBPCM_IN */
	GPIO13_MSP0_TFS | PIN_OUTPUT_LOW,	/* AUD_BBPCM_SYNC */
	GPIO14_MSP0_TCK | PIN_OUTPUT_LOW,	/* AUD_BBPCM_CLK */
	GPIO15_MSP0_RXD | PIN_OUTPUT_LOW,	/* AUD_BBPCM_OUT */

	/* pin 16-17, Touch Window I2C    */
	GPIO16_I2C1_SCL,	/* I2C1_SCL */
	GPIO17_I2C1_SDA, 	/* I2C1_SDA */

	/* pin 18-21, MC0 */
	GPIO18_GPIO | PIN_OUTPUT_LOW, /* MC0_CMDDIR */
	GPIO19_GPIO | PIN_OUTPUT_LOW, /* MC0_DAT0DIR */
	GPIO20_GPIO | PIN_OUTPUT_LOW, /* MC0_DAT2DIR */
	GPIO21_GPIO | PIN_OUTPUT_LOW, /* MC0_DAT31DIR */

	/* pin 22-28, 4-bit MicroSD, see also pin 30 */
	GPIO22_MC0_FBCLK,	/* MC0_FCLK */
	GPIO23_GPIO | PIN_OUTPUT_LOW,	/* MC0_CLK */
	GPIO24_GPIO | PIN_OUTPUT_LOW,	/* MC0_CMD */
	GPIO25_GPIO | PIN_OUTPUT_LOW,	/* MC0_D0 */
	GPIO26_GPIO | PIN_OUTPUT_LOW,	/* MC0_D1 */
	GPIO27_GPIO | PIN_OUTPUT_LOW,	/* MC0_D2 */
	GPIO28_GPIO | PIN_OUTPUT_LOW,	/* MC0_D3 */

	/* pin 29-30, PC Debug UART */
	GPIO29_U2_RXD | PIN_INPUT_PULLUP,	/* DEBUG_UART_RX */
	GPIO30_U2_TXD,				/* DEBUG_UART_TX */

	/* pin 31, 4-bit MicroSD card detect, see also pin 22-28 */
	GPIO31_GPIO | PIN_INPUT_PULLUP, /* SDIO_CD */

	/* pin 32, TPA2051D3 Amplifier enable, 0: Disable 1: Enable */
	GPIO32_GPIO | PIN_OUTPUT_LOW, /* AUD_AMP_EN */ /* Always turn on temporary */

	/* pin 33-36, To AB8500 and TLV320AIC3254 */
	GPIO33_MSP1_TXD, /* AUD_DBMSP1_TXD */
	GPIO34_MSP1_TFS, /* AUD_DBMSP1_TFS */
	GPIO35_MSP1_TCK, /* AUD_DBMSP1_TCK */
	GPIO36_MSP1_RXD, /* AUD_DBMSP1_RXD */

	/* pin 37-63 doesn't exist in spec. */

	/* pin 64-67, Reserved for MHL, see also pin 70-87 */
	GPIO64_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL LCD_DE */
	GPIO65_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL LCD_HS */
	GPIO66_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL LCD_VS */
	GPIO67_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL LCD_PCLK */

	/* pin 68 LCM */
	GPIO68_LCD_VSI0, /* LCM_TE */

	/* pin 69, Pull-high for HV battery one-wire communication. HV BAT: Open-Drain) */
	GPIO69_GPIO | PIN_INPUT_NOPULL, /* MBAT_ID */

	/* pin 70-93 Reserved for MHL Display */
	GPIO70_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D0 */
	GPIO71_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D1 */
	GPIO72_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D2 */
	GPIO73_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D3 */
	GPIO74_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D4 */
	GPIO75_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D5 */
	GPIO76_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D6 */
	GPIO77_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D7 */
	GPIO78_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D8 */
	GPIO79_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D9 */
	GPIO80_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D10 */
	GPIO81_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D11 */
	GPIO82_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D12 */
	GPIO83_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D13 */
	GPIO84_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D14 */
	GPIO85_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D15 */
	GPIO86_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D16 */
	GPIO87_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D17 */
	GPIO88_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D18 */
	GPIO89_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D19 */
	GPIO90_GPIO | PIN_INPUT_PULLDOWN, /* Reserved for LCD_D20 */
	GPIO91_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D21 */
	GPIO92_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D22 */
	GPIO93_GPIO | PIN_OUTPUT_LOW, /* Reserved for LCD_D23 */

	/* pin 94-95, NC */
	GPIO94_GPIO | PIN_OUTPUT_LOW,
	GPIO95_GPIO | PIN_OUTPUT_LOW,

	/* pin 96 Battery IN detect */
	GPIO96_GPIO | PIN_INPUT_NOPULL, /* MBAT_IN */

	/* pin 97, NC */
	GPIO97_GPIO | PIN_OUTPUT_LOW,

	/*  pin 128-138 eMMC on-board */
	GPIO128_MC2_CLKA,	/* EMMC_CLK */
	GPIO129_MC2_CMD,	/* EMMC_CMD */
	GPIO130_MC2_RSTN,	/* EMMC_RST# */
	GPIO131_MC2_DAT0,	/* EMMC_D0 */
	GPIO132_MC2_DAT1,	/* EMMC_D1 */
	GPIO133_MC2_DAT2,	/* EMMC_D2 */
	GPIO134_MC2_DAT3,	/* EMMC_D3 */
	GPIO135_MC2_DAT4,	/* EMMC_D4 */
	GPIO136_MC2_DAT5,	/* EMMC_D5 */
	GPIO137_MC2_DAT6,	/* EMMC_D6 */
	GPIO138_MC2_DAT7,	/* EMMC_D7 */

	/* pin 139-142 Audio, TLV320AIC3254 */
	GPIO139_SSP1_RXD,	/* AUD_SPI_DI */
	GPIO140_SSP1_TXD,	/* AUD_SPI_DO */
	GPIO141_SSP1_CLK,	/* AUD_SPI_CLK */
	GPIO142_SSP1_FRM,	/* AUD_SPI_CS */

	/* pin 143-146 SSP0 to AB8500 */
	GPIO143_SSP0_CLK, /* SSP0_CLK */
	GPIO144_SSP0_FRM, /* SSP0_FRM */
	GPIO145_SSP0_RXD, /* SSP0_RXD */
	GPIO146_SSP0_TXD, /* SSP0_TXD */

	/* pin 147-148 I2C0  Generic I2C Clock */
	GPIO147_I2C0_SCL, /* I2C0_SCL */
	GPIO148_I2C0_SDA, /* I2C0_SDA */

	/* pin 149-150, Camera/flash */
	/* Main Cam(8M) Power down */
	GPIO149_IP_GPIO0 | PIN_OUTPUT_LOW, /* MAIN_CAM_PD */
	/* Enable the flash, Active :H */
	GPIO150_GPIO | PIN_OUTPUT_LOW, /* FLASH_EN */

	/* pin 151, NC */
	GPIO151_GPIO | PIN_OUTPUT_LOW,

	/* pin 152 Flash torsh */
	/* FLASH Torch Enable, Active :H */
	GPIO152_GPIO | PIN_OUTPUT_LOW, /* TORCH_EN */

	/* pin 153 NC */
	GPIO153_GPIO | PIN_OUTPUT_LOW,

	/* pin 154 NFC Download code setting GPIO H : enable download mode L : Normal boot mode */
	GPIO154_GPIO | PIN_OUTPUT_LOW, /* NFC_DL_MODE */

	/* pin 155 Wifi Enable, Active :H */
	GPIO155_GPIO | PIN_OUTPUT_LOW,	/* WIFI_EN */

	/* pin 156 Wlan IRQ */
	GPIO156_GPIO | PIN_INPUT_PULLUP,	/* WW_IRQ */

	/* pin 157, Display ID LCD_ID detect, bit1, see also pin 20 and 170 */
	GPIO157_GPIO | PIN_INPUT_NOPULL, /* LCD_ID1 */

	/* pin 158 for REGION_ID */
	GPIO158_GPIO | PIN_INPUT_PULLUP, /* REGION_ID */

	/* pin 159 G-sensor Interrupt */
	GPIO159_GPIO | PIN_INPUT_NOPULL, /* G_INT */

	/* pin 160, Reserved for USB_MHL_SW */
	GPIO160_GPIO | PIN_OUTPUT_LOW,

	/* pin 161 LCD_ID0 */
	GPIO161_GPIO | PIN_INPUT_NOPULL, /* LCD_ID0_IM1 */
	/* pin 162 NFC interrupt Active : H */
	GPIO162_GPIO | PIN_INPUT_NOPULL, /* NFC_IRQ */

	/* pin 163 MHL IRQ, Active :L*/
	GPIO163_GPIO | PIN_OUTPUT_LOW, /* MHL_INT */

	/* pin 164 CAM_ID */
	GPIO164_GPIO | PIN_INPUT_PULLUP, /* CAM_ID */

	/* pin 165, NFC Chip power enable H: Disable NFC chip L: Enable NFC chip */
	GPIO165_GPIO | PIN_OUTPUT_HIGH, /* NFC_VEN */

	/* pin 166 Reserved for MHL_RST */
	GPIO166_GPIO | PIN_OUTPUT_LOW,

	/* pin 167 P-sensor Interrupt */
	GPIO167_GPIO | PIN_INPUT_PULLUP, /* PS_INT */

	/* pin 168 Compass Interrupt */
	GPIO168_GPIO | PIN_INPUT_NOPULL, /* COMPASS_INT */

	/* pin169 UART Wake for CG2900, Active :H */
	GPIO169_GPIO | PIN_OUTPUT_LOW,  /* UART_WAKE */

	/*
	 * pin 170 LCM Reset/LCM ID, bit1, only once
	 * See also pin 20 and 157
	* Will/should switch to PIN_INPUT_NOPULL after release of reset (?)
	*/
	GPIO170_GPIO | PIN_OUTPUT_LOW, /* LCD_RST#_ID1 */

	/* pin 171 Reset CG2900, Active :L */
	GPIO171_GPIO | PIN_OUTPUT_LOW, /* GBF_ENA_RESET */

	/* pin 172 - 191 doesn't exist */

	/* pin 192, NC */
	GPIO192_GPIO | PIN_OUTPUT_LOW,

	/* HTC_AUD_START jjlee: MSP2 as I2S for 2nd modem */
	#if 0
		#if 1  /* U8500 I2S as slave, DUG(IMC118) */
		GPIO193_MSP2_TXD | PIN_OUTPUT_LOW,     /* I2S TxD */
		GPIO194_MSP2_TCK | PIN_INPUT_PULLDOWN, /* I2S TCK */
		GPIO195_MSP2_TFS | PIN_INPUT_PULLDOWN, /* I2S TFS */
		GPIO196_MSP2_RXD | PIN_INPUT_PULLDOWN, /* I2S RxD */
		#else  /* U8500 I2S as master, DTG(SC880x), DCG(VIA) */
		GPIO193_MSP2_TXD | PIN_OUTPUT_LOW,     /* I2S TxD */
		GPIO194_MSP2_TCK | PIN_OUTPUT_LOW, /* I2S TCK */
		GPIO195_MSP2_TFS | PIN_OUTPUT_LOW, /* I2S TFS */
		GPIO196_MSP2_RXD | PIN_INPUT_PULLDOWN, /* I2S RxD */
		#endif
	#else /* original setup */
	/* pin 193-195 Reserved for MHL I2S */
	GPIO193_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL_I2S_SDO  I2S Data */
	GPIO194_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL_I2S_MCLK I2S CLOCK */
	GPIO195_GPIO | PIN_OUTPUT_LOW, /* Reserved for MHL_I2S_WS  I2S Chip select*/

	/* pin 196-197, NC */
	GPIO196_GPIO | PIN_OUTPUT_LOW,
	#endif
	/* HTC_AUD_END jjlee: MSP2 as I2S for 2nd modem */
	GPIO197_GPIO | PIN_OUTPUT_LOW,

	/* pin 198-199 LCM PWR ENABLE Active  :H */
	GPIO198_GPIO | PIN_OUTPUT_HIGH, /* LCMIO_1V8_EN */
	GPIO199_GPIO | PIN_OUTPUT_HIGH, /* LCM_3V_EN */

	/* pin 200, SD level shifter enable signal H: Enable L: Disable */
	GPIO200_GPIO | PIN_OUTPUT_LOW, /* SDMC_LS_EN */

	/* pin 201 , NC */
	GPIO201_GPIO | PIN_OUTPUT_LOW,

	/* pin 202 Touch Panel interrupt */
	GPIO202_GPIO | PIN_INPUT_PULLUP, /* TP_ATT */

	/* pin 203 CAM VCM (Auto Focus) Power down */
	GPIO203_GPIO | PIN_OUTPUT_LOW, /* VCM_PD */

	/* pin 204 Touch Panel reset Active :L */
	GPIO204_GPIO | PIN_OUTPUT_HIGH, /* TP_RST */

	/* pin 205 Audio HP Dectect, 0: HP insert 1: NO HP*/
	GPIO205_GPIO | PIN_INPUT_PULLUP, /* AUD_HP_DET */

	/* pin 206 Vibrator PWR enable */
	GPIO206_GPIO | PIN_OUTPUT_LOW, /* VIB_3V_EN */

	/* pin 207, Touch panel backup interrupt for Atmel + STE platform Active: L */
	GPIO207_GPIO | PIN_OUTPUT_LOW, /* TP_ATT#_BU */

	/* pin 208 WIFI, see also pin 210-214 */
	GPIO208_GPIO | PIN_OUTPUT_LOW, /* WIFI_SD_CLK */

	/* pin 209 Virtual key white LED control. H: LED on. L: LED off. */
	GPIO209_GPIO | PIN_OUTPUT_LOW, /* WHITE_LED_CTL_DB8500 */

	/* pin 210-214 WIFI, see also pin 208 */
	GPIO210_GPIO | PIN_OUTPUT_LOW, /* WIFI_SD_CMD */
	GPIO211_GPIO | PIN_OUTPUT_LOW, /* WIFI_SD_D0 */
	GPIO212_GPIO | PIN_OUTPUT_LOW, /* WIFI_SD_D1 */
	GPIO213_GPIO | PIN_OUTPUT_LOW, /* WIFI_SD_D2 */
	GPIO214_GPIO | PIN_OUTPUT_LOW, /* WIFI_SD_D3 */

	/* pin 215 Audio Chip reset for audience Active: L */
	GPIO215_GPIO | PIN_OUTPUT_LOW, /* AUD_VP_RESET */
	GPIO216_GPIO | PIN_OUTPUT_LOW,
	/* pin 217 Audio Chip MCLK eanble for audience Active: H */
	GPIO217_GPIO | PIN_OUTPUT_LOW, /* AUD_MCLK_EN */
	/* pin 218 Audio Remote press detect */
	GPIO218_GPIO | PIN_INPUT_NOPULL, /* AUD_REMO_PRES */

	/* pin 219 AUDIO Codec, reset Active :L */
	GPIO219_GPIO | PIN_OUTPUT_LOW, /* AUD_A3254_RST */

	/* pin 220 , NC */
	GPIO220_GPIO | PIN_OUTPUT_LOW,

	/* pin 221-222 USB_ID detect, bit1 */
	GPIO221_GPIO | PIN_INPUT_NOPULL, /* USB_ID1 */

	/* pin 222, NC */
	GPIO222_GPIO | PIN_OUTPUT_LOW,

	/* pin 223 - 225 Keys */
	GPIO223_GPIO | PIN_INPUT_PULLUP, /* END_BTN */
	GPIO224_GPIO | PIN_INPUT_PULLUP, /* VOL_UP_BTN */
	GPIO225_GPIO | PIN_INPUT_PULLUP, /* VOL_DOWN_BTN */

	/* pin 226 CW1200 PMU enable signal. H: Enable L: Disable */
	GPIO226_GPIO | PIN_OUTPUT_LOW, /* WIFI_PMU_EN */

	/* pin 227-228 Camera clocks */
	GPIO227_GPIO | PIN_OUTPUT_LOW, /* CAM_MCLK */
	GPIO228_GPIO | PIN_OUTPUT_LOW, /* 2ND_CAM_MCLK */

	/* pin 229-230, NFC_I2C */
	GPIO229_I2C3_SDA, /* NFC_I2C_SDA */
	GPIO230_I2C3_SCL, /* NFC_I2C_SCL */

	/* pin 231-255 does not exist/used for debugging */

	/* pin 256-267 USB, Is probably already setup correctly from */
	/* BootROM/boot stages, but we don't trust that and set it up anyway. */
	/* Setup initial state same as sleep state for WA to when without usb detect */
	GPIO256_GPIO | PIN_INPUT_PULLDOWN,
	GPIO257_GPIO | PIN_OUTPUT_LOW,
	GPIO258_GPIO | PIN_INPUT_PULLDOWN,
	GPIO259_GPIO | PIN_INPUT_PULLDOWN,

	GPIO260_GPIO | PIN_OUTPUT_LOW,
	GPIO261_GPIO | PIN_OUTPUT_LOW,
	GPIO262_GPIO | PIN_OUTPUT_LOW,
	GPIO263_GPIO | PIN_OUTPUT_LOW,

	GPIO264_GPIO | PIN_OUTPUT_LOW,
	GPIO265_GPIO | PIN_OUTPUT_LOW,
	GPIO266_GPIO | PIN_OUTPUT_LOW,
	GPIO267_GPIO | PIN_OUTPUT_LOW,

};

static UX500_PINS(fit_pins_uart0,
	GPIO0_U0_CTSn	| PIN_INPUT_PULLUP,
	GPIO1_U0_RTSn	| PIN_OUTPUT_HIGH,
	GPIO2_U0_RXD	| PIN_INPUT_PULLUP,
	GPIO3_U0_TXD	| PIN_OUTPUT_HIGH,
);

/* I2C */
static UX500_PINS(fit_pins_i2c0,
	GPIO147_I2C0_SCL | PIN_INPUT_NOPULL,
	GPIO148_I2C0_SDA | PIN_INPUT_NOPULL,

);

static UX500_PINS(fit_pins_i2c1,
	GPIO16_I2C1_SCL | PIN_INPUT_NOPULL,
	GPIO17_I2C1_SDA | PIN_INPUT_NOPULL,

);

static UX500_PINS(fit_pins_i2c2,
	GPIO10_I2C2_SDA	| PIN_INPUT_PULLUP,
	GPIO11_I2C2_SCL	| PIN_INPUT_PULLUP,
);


/* Touch panel */
static UX500_PINS(fit_pins_touch,
	/* pin 202 Touch Panel interrupt. Active low */
	GPIO202_GPIO | PIN_INPUT_PULLUP, /* TP_ATT# */
	/* pin 204 Touch Panel reset. Active low */
	GPIO204_GPIO | PIN_OUTPUT_HIGH, /* TP_RST# */
);

/* sdi0 (removable MMC/SD/SDIO cards) */
static UX500_PINS(fit_pins_sdi0,

	GPIO22_MC0_FBCLK	| PIN_INPUT_NOPULL,	/* MC0_FBCLK */
	GPIO23_MC0_CLK		| PIN_OUTPUT_LOW,	/* MC0_CLK */
	GPIO24_MC0_CMD		| PIN_OUTPUT_LOW,	/* MC0_CMD */
	GPIO25_MC0_DAT0		| PIN_OUTPUT_LOW,	/* MC0_D0 */
	GPIO26_MC0_DAT1		| PIN_OUTPUT_LOW,	/* MC0_D1 */
	GPIO27_MC0_DAT2		| PIN_OUTPUT_LOW,	/* MC0_D2 */
	GPIO28_MC0_DAT3		| PIN_OUTPUT_LOW,	/* MC0_D3 */

);

/* sdi1 (WLAN CW1200) */
static UX500_PINS(fit_pins_sdi1,
	GPIO208_MC1_CLK		| PIN_OUTPUT_LOW,
	/* Not using GPIO209_MC1_FBCLK */
	GPIO210_MC1_CMD		| PIN_INPUT_PULLUP,
	GPIO211_MC1_DAT0	| PIN_INPUT_PULLUP,
	GPIO212_MC1_DAT1	| PIN_INPUT_PULLUP,
	GPIO213_MC1_DAT2	| PIN_INPUT_PULLUP,
	GPIO214_MC1_DAT3	| PIN_INPUT_PULLUP,
);

/* sdi2 (POP eMMC) */
static UX500_PINS(fit_pins_sdi2,
	GPIO128_MC2_CLKA,	/* EMMC_CLK */
	GPIO129_MC2_CMD,	/* EMMC_CMD */
	GPIO130_MC2_RSTN,	/* EMMC_RST# */
	GPIO131_MC2_DAT0,	/* EMMC_D0 */
	GPIO132_MC2_DAT1,	/* EMMC_D1 */
	GPIO133_MC2_DAT2,	/* EMMC_D2 */
	GPIO134_MC2_DAT3,	/* EMMC_D3 */
	GPIO135_MC2_DAT4,	/* EMMC_D4 */
	GPIO136_MC2_DAT5,	/* EMMC_D5 */
	GPIO137_MC2_DAT6,	/* EMMC_D6 */
	GPIO138_MC2_DAT7,	/* EMMC_D7 */

);

/* USB */
static UX500_PINS(fit_pins_usb,
	GPIO256_USB_NXT	| PIN_INPUT_NOPULL,
	GPIO257_USB_STP		| PIN_OUTPUT_LOW,
	GPIO258_USB_XCLK	| PIN_INPUT_NOPULL,
	GPIO259_USB_DIR		| PIN_INPUT_NOPULL,
	GPIO260_USB_DAT7	| PIN_OUTPUT_LOW,
	GPIO261_USB_DAT6	| PIN_OUTPUT_LOW,
	GPIO262_USB_DAT5	| PIN_OUTPUT_LOW,
	GPIO263_USB_DAT4	| PIN_OUTPUT_LOW,
	GPIO264_USB_DAT3	| PIN_OUTPUT_LOW,
	GPIO265_USB_DAT2	| PIN_OUTPUT_LOW,
	GPIO266_USB_DAT1	| PIN_OUTPUT_LOW,
	GPIO267_USB_DAT0	| PIN_OUTPUT_LOW,
);

static struct ux500_pin_lookup fit_runtime_pins[] = {
	PIN_LOOKUP("uart0", &fit_pins_uart0),
	PIN_LOOKUP("nmk-i2c.0", &fit_pins_i2c0),
	PIN_LOOKUP("nmk-i2c.1", &fit_pins_i2c1),
	PIN_LOOKUP("nmk-i2c.2", &fit_pins_i2c2),
	PIN_LOOKUP("sdi0", &fit_pins_sdi0),
	PIN_LOOKUP("sdi1", &fit_pins_sdi1),
	PIN_LOOKUP("sdi2", &fit_pins_sdi2),
	#ifdef CONFIG_TOUCHSCREEN_ATMEL
	PIN_LOOKUP(ATMEL_QT602240_NAME, &fit_pins_touch),
	#endif
	#ifdef CONFIG_TOUCHSCREEN_HIMAX
	PIN_LOOKUP(HIMAX8526A_NAME, &fit_pins_touch),
	#endif
	PIN_LOOKUP("ab8500-usb.0", &fit_pins_usb),
};

/*
 * Sleep pin configuration for u8500 platform.
 * If another HW is used the GPIO's must be configured
 * correctly when entering sleep for optimal power
 * consumption.
 */
static pin_cfg_t fit_pins_common_power_save_bank0[] = {
	GPIO22_GPIO | PIN_SLPM_INPUT_NOPULL | PIN_SLPM_WAKEUP_DISABLE | PIN_SLPM_PDIS_DISABLED,
	GPIO29_GPIO | PIN_SLPM_INPUT_NOPULL | PIN_SLPM_WAKEUP_DISABLE | PIN_SLPM_PDIS_DISABLED,
	GPIO30_GPIO | PIN_SLPM_OUTPUT_LOW | PIN_SLPM_WAKEUP_DISABLE | PIN_SLPM_PDIS_DISABLED,
	GPIO31_GPIO | PIN_SLPM_INPUT_PULLUP | PIN_SLPM_WAKEUP_ENABLE | PIN_SLPM_PDIS_ENABLED,
};

static pin_cfg_t fit_pins_common_power_save_bank1[] = {
	/* 34~35: It should be config again or current will raise up */
	GPIO34_MSP1_TFS,
	GPIO35_MSP1_TCK,
};

static pin_cfg_t fit_pins_common_power_save_bank2[] = {
};

static pin_cfg_t fit_pins_common_power_save_bank3[] = {
};

static pin_cfg_t fit_pins_common_power_save_bank4[] = {
};

static pin_cfg_t fit_pins_common_power_save_bank5[] = {
};

static pin_cfg_t fit_pins_common_power_save_bank6[] = {
};

static pin_cfg_t fit_pins_common_power_save_bank7[] = {
};

static pin_cfg_t fit_pins_common_power_save_bank8[] = {
};

static void fit_pins_suspend_force(void)
{
	//if (machine_is_hrefv60() || machine_is_u9540())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank0_href60,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank0_href60));
	//else
		sleep_pins_config_pm(fit_pins_common_power_save_bank0,
			ARRAY_SIZE(fit_pins_common_power_save_bank0));

	sleep_pins_config_pm(fit_pins_common_power_save_bank1,
		ARRAY_SIZE(fit_pins_common_power_save_bank1));

	//if (machine_is_hrefv60() || machine_is_u9540())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank2_href60,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank2_href60));
	//else
		sleep_pins_config_pm(fit_pins_common_power_save_bank2,
			ARRAY_SIZE(fit_pins_common_power_save_bank2));

	sleep_pins_config_pm(fit_pins_common_power_save_bank3,
		ARRAY_SIZE(fit_pins_common_power_save_bank3));


	//if (pins_for_u9500() && uib_is_u8500uibr3())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank4_u9500_uibr3,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank4_u9500_uibr3));
	//else
		sleep_pins_config_pm(fit_pins_common_power_save_bank4,
			ARRAY_SIZE(fit_pins_common_power_save_bank4));

	//if (machine_is_hrefv60() || machine_is_u9540())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank5_href60,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank5_href60));
	//else
		sleep_pins_config_pm(fit_pins_common_power_save_bank5,
			ARRAY_SIZE(fit_pins_common_power_save_bank5));

	//if (pins_for_u9500())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank6_u9500,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank6_u9500));
	//else if (machine_is_hrefv60() || machine_is_u9540())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank6_href60,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank6_href60));
	//else
		sleep_pins_config_pm(fit_pins_common_power_save_bank6,
			ARRAY_SIZE(fit_pins_common_power_save_bank6));

	//if (pins_for_u9500())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank7_u9500,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank7_u9500));
	//else if (machine_is_hrefv60() || machine_is_u9540())
	//	sleep_pins_config_pm(fit_pins_common_power_save_bank7_href60,
	//		ARRAY_SIZE(fit_pins_common_power_save_bank7_href60));
	//else
		sleep_pins_config_pm(fit_pins_common_power_save_bank7,
			ARRAY_SIZE(fit_pins_common_power_save_bank7));

	sleep_pins_config_pm(fit_pins_common_power_save_bank8,
		ARRAY_SIZE(fit_pins_common_power_save_bank8));
}

/*
 * This function is called to force gpio power save
 * mux settings during suspend.
 * This is a temporary solution until all drivers are
 * controlling their pin settings when in inactive mode.
 */
static void fit_pins_suspend_force_mux(void)
{
	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank0,
		ARRAY_SIZE(fit_pins_common_power_save_bank0));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank1,
		ARRAY_SIZE(fit_pins_common_power_save_bank1));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank2,
		ARRAY_SIZE(fit_pins_common_power_save_bank2));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank3,
		ARRAY_SIZE(fit_pins_common_power_save_bank3));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank4,
		ARRAY_SIZE(fit_pins_common_power_save_bank4));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank5,
		ARRAY_SIZE(fit_pins_common_power_save_bank5));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank6,
		ARRAY_SIZE(fit_pins_common_power_save_bank6));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank7,
		ARRAY_SIZE(fit_pins_common_power_save_bank7));

	sleep_pins_config_pm_mux(fit_pins_common_power_save_bank8,
		ARRAY_SIZE(fit_pins_common_power_save_bank8));
}

/*
 * passing "pinsfor=" in kernel cmdline allows for custom
 * configuration of GPIOs on u8500 derived boards.
 */
static int __init early_pinsfor(char *p)
{
	pinsfor = PINS_FOR_DEFAULT;

	if (strcmp(p, "u9500-21") == 0)
		pinsfor = PINS_FOR_U9500;

	return 0;
}
early_param("pinsfor", early_pinsfor);

int pins_for_u9500(void)
{
	if (pinsfor == PINS_FOR_U9500)
		return 1;

	return 0;
}

static UX500_PINS(fit_offchip_gpio_cfg,
	/*
	 * Workaround for auto shutdown of 3.2MHz oscillator during
	 * deep sleep. APESPICSn/GPIO37 must be floating on the board
	 * to use this fix.
	 */
	AB8500_PIN_GPIO(37) | PIN_OUTPUT_HIGH,
);

void __init fit_pins_init(void)
{
	nmk_config_pins(fit_pins_common,
				ARRAY_SIZE(fit_pins_common));

	ux500_pins_add(fit_runtime_pins, ARRAY_SIZE(fit_runtime_pins));

	suspend_set_pins_force_fn(fit_pins_suspend_force,
				  fit_pins_suspend_force_mux);
}

/* HTC_KER_START bruce_yang, add suspend resume function to correct emmc GPIO */
/* EMMC pin configure when do suspend / resume */
static pin_cfg_t fit_pins_emmc_suspend[] = {
	GPIO128_MC2_CLKA,			/* EMMC_CLK */
	GPIO129_MC2_CMD,    /* EMMC_CMD */
	GPIO130_MC2_RSTN,			/* EMMC_RST#  Not FBCLK */
	GPIO131_MC2_DAT0,	/* EMMC_D0 */
	GPIO132_MC2_DAT1,	/* EMMC_D1 */
	GPIO133_MC2_DAT2,	/* EMMC_D2 */
	GPIO134_MC2_DAT3,	/* EMMC_D3 */
	GPIO135_MC2_DAT4,	/* EMMC_D4 */
	GPIO136_MC2_DAT5,	/* EMMC_D5 */
	GPIO137_MC2_DAT6,	/* EMMC_D6 */
	GPIO138_MC2_DAT7,	/* EMMC_D7 */
};

static pin_cfg_t fit_pins_emmc_resume[] = {
	GPIO128_MC2_CLKA,			/* EMMC_CLK */
	GPIO129_MC2_CMD,	/* EMMC_CMD */
	GPIO130_MC2_RSTN,			/* EMMC_RST#  Not FBCLK */
	GPIO131_MC2_DAT0,	/* EMMC_D0 */
	GPIO132_MC2_DAT1,	/* EMMC_D1 */
	GPIO133_MC2_DAT2,	/* EMMC_D2 */
	GPIO134_MC2_DAT3,	/* EMMC_D3 */
	GPIO135_MC2_DAT4,	/* EMMC_D4 */
	GPIO136_MC2_DAT5,	/* EMMC_D5 */
	GPIO137_MC2_DAT6,	/* EMMC_D6 */
	GPIO138_MC2_DAT7,	/* EMMC_D7 */
};
/* HTC_KER_END */

/*  SD pin configure when do suspend / resume */
static pin_cfg_t fit_evm_pins_sd_suspend[] = {
	GPIO22_GPIO     | PIN_INPUT_NOPULL,	/* MC0_FCLK */
	GPIO23_GPIO     | PIN_OUTPUT_LOW,	/* MC0_CLK */
	GPIO24_GPIO     | PIN_OUTPUT_LOW,	/* MC0_CMD */
	GPIO25_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D0 */
	GPIO26_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D1 */
	GPIO27_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D2 */
	GPIO28_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D3 */
	GPIO30_GPIO	| PIN_INPUT_PULLUP,	/* MC0_CD */
};

static pin_cfg_t fit_evm_pins_sd_resume[] = {
	GPIO22_MC0_FBCLK,			/* MC0_FCLK */
	GPIO23_MC0_CLK,				/* MC0_CLK */
	GPIO24_MC0_CMD,				/* MC0_CMD */
	GPIO25_MC0_DAT0,			/* MC0_D0 */
	GPIO26_MC0_DAT1,			/* MC0_D1 */
	GPIO27_MC0_DAT2,			/* MC0_D2 */
	GPIO28_MC0_DAT3,			/* MC0_D3 */
	GPIO30_GPIO	| PIN_INPUT_PULLUP,	/* MC0_CD */
};

static pin_cfg_t fit_evt_pins_sd_suspend[] = {
	GPIO18_GPIO	| PIN_OUTPUT_LOW,	/* MC0_CMDDIR */
	GPIO19_GPIO	| PIN_OUTPUT_LOW,	/* MC0_DAT0DIR */
	GPIO20_GPIO	| PIN_OUTPUT_LOW,	/* MC0_DAT2DIR */
	GPIO21_GPIO	| PIN_OUTPUT_LOW,	/* MC0_DAT31DIR */
	GPIO22_GPIO     | PIN_INPUT_NOPULL,	/* MC0_FCLK */
	GPIO23_GPIO     | PIN_OUTPUT_LOW,	/* MC0_CLK */
	GPIO24_GPIO     | PIN_OUTPUT_LOW,	/* MC0_CMD */
	GPIO25_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D0 */
	GPIO26_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D1 */
	GPIO27_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D2 */
	GPIO28_GPIO     | PIN_OUTPUT_LOW,	/* MC0_D3 */
	GPIO31_GPIO	| PIN_INPUT_PULLUP,	/* MC0_CD */
	GPIO200_GPIO	| PIN_OUTPUT_LOW,	/* LEVEL_SHIFT */
};

static pin_cfg_t fit_evt_pins_sd_resume[] = {
	GPIO18_MC0_CMDDIR,			/* MC0_CMDDIR */
	GPIO19_MC0_DAT0DIR,			/* MC0_DAT0DIR */
	GPIO20_MC0_DAT2DIR,			/* MC0_DAT2DIR */
	GPIO21_MC0_DAT31DIR,			/* MC0_DAT31DIR */
	GPIO22_MC0_FBCLK,			/* MC0_FCLK */
	GPIO23_MC0_CLK,				/* MC0_CLK */
	GPIO24_MC0_CMD,				/* MC0_CMD */
	GPIO25_MC0_DAT0,			/* MC0_D0 */
	GPIO26_MC0_DAT1,			/* MC0_D1 */
	GPIO27_MC0_DAT2,			/* MC0_D2 */
	GPIO28_MC0_DAT3,			/* MC0_D3 */
	GPIO31_GPIO	| PIN_INPUT_PULLUP,	/* MC0_CD */
	GPIO200_GPIO	| PIN_OUTPUT_HIGH,	/* LEVEL_SHIFT */
};

/* HTC_KER_START bruce_yang, add suspend resume function to correct emmc GPIO */
void pincfg_emmc_suspend(void)
{
	nmk_config_pins(fit_pins_emmc_suspend, ARRAY_SIZE(fit_pins_emmc_suspend));
}
EXPORT_SYMBOL(pincfg_emmc_suspend);

void pincfg_emmc_resume(void)
{
	nmk_config_pins(fit_pins_emmc_resume, ARRAY_SIZE(fit_pins_emmc_resume));
}
EXPORT_SYMBOL(pincfg_emmc_resume);
/* HTC_KER_END */


void pincfg_sd_suspend(void)
{
	nmk_config_pins(fit_evt_pins_sd_suspend, ARRAY_SIZE(fit_evt_pins_sd_suspend));
}
EXPORT_SYMBOL(pincfg_sd_suspend);

void pincfg_sd_resume(void)
{
	nmk_config_pins(fit_evt_pins_sd_resume, ARRAY_SIZE(fit_evt_pins_sd_resume));
}
EXPORT_SYMBOL(pincfg_sd_resume);

static int __init fit_offchip_gpio_init(void)
{
	//if (machine_is_hrefv60() || machine_is_u9540())
	//	ux500_offchip_gpio_init(&fit_offchip_gpio_cfg);

	return 0;
}
/* Let gpio chip drivers initialize. */
late_initcall(fit_offchip_gpio_init);
