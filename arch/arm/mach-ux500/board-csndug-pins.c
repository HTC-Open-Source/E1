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
#ifdef	CONFIG_TOUCHSCREEN_SYNAPTICS_3K
#include <linux/synaptics_i2c_rmi.h>
#endif
#ifdef CONFIG_TOUCHSCREEN_ATMEL
#include <linux/atmel_qt602240.h>
#endif

#include <asm/mach-types.h>
#include <plat/pincfg.h>
#include <plat/gpio-nomadik.h>
#include <linux/mfd/abx500/ab8500-gpio.h>

#include <mach/hardware.h>
#include <mach/suspend.h>
#include <mach/board_htc.h>
#include <linux/module.h> 
#include "pins-db8500.h"
#include "pins.h"

#include "board-pins-sleep-force.h"

enum custom_pin_cfg_t {
	PINS_FOR_DEFAULT,
	PINS_FOR_U9500,
};

static enum custom_pin_cfg_t pinsfor;

static pin_cfg_t csndug_pins_common[] = {
	
	GPIO0_GPIO | PIN_INPUT_PULLUP,	
	GPIO1_GPIO | PIN_OUTPUT_HIGH,	

	
	GPIO2_U0_RXD | PIN_INPUT_PULLUP,	
	GPIO3_U0_TXD,			

	
	GPIO4_GPIO | PIN_INPUT_PULLUP, 	
	GPIO5_GPIO | PIN_OUTPUT_HIGH,  	

	
	GPIO6_GPIO | PIN_INPUT_PULLUP, 	
	GPIO7_GPIO | PIN_OUTPUT_HIGH, 	

	
	GPIO8_GPIO | PIN_OUTPUT_LOW, 	
	GPIO9_GPIO | PIN_OUTPUT_LOW, 	

	
	GPIO10_I2C2_SDA,	
	GPIO11_I2C2_SCL,	

	
	GPIO12_MSP0_TXD ,	
	GPIO13_MSP0_TFS ,	
	GPIO14_MSP0_TCK ,	
	GPIO15_MSP0_RXD ,	

	
	GPIO16_GPIO |PIN_OUTPUT_LOW,	
	GPIO17_GPIO |PIN_OUTPUT_LOW, 	

	
	GPIO18_GPIO | PIN_OUTPUT_LOW, 
	GPIO19_GPIO | PIN_OUTPUT_LOW, 
	GPIO20_GPIO | PIN_OUTPUT_LOW, 
	GPIO21_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO22_MC0_FBCLK,	
	GPIO23_GPIO | PIN_OUTPUT_LOW,	
	GPIO24_GPIO | PIN_OUTPUT_LOW,	
	GPIO25_GPIO | PIN_OUTPUT_LOW,	
	GPIO26_GPIO | PIN_OUTPUT_LOW,	
	GPIO27_GPIO | PIN_OUTPUT_LOW,	
	GPIO28_GPIO | PIN_OUTPUT_LOW,	

	
	GPIO29_GPIO | PIN_OUTPUT_LOW,	
	GPIO30_GPIO | PIN_OUTPUT_LOW,	
	GPIO31_GPIO | PIN_OUTPUT_LOW, 	
	GPIO32_GPIO | PIN_OUTPUT_LOW, 	

	
	GPIO33_MSP1_TXD, 
	GPIO34_MSP1_TFS, 
	GPIO35_MSP1_TCK, 
	GPIO36_MSP1_RXD, 

	

	
	GPIO64_GPIO | PIN_INPUT_PULLDOWN, 
	GPIO65_GPIO | PIN_INPUT_PULLDOWN, 
	GPIO66_GPIO | PIN_OUTPUT_LOW, 
	GPIO67_GPIO | PIN_INPUT_PULLDOWN, 

	
	GPIO68_GPIO | PIN_INPUT_PULLDOWN, 

	
	GPIO69_GPIO | PIN_INPUT_NOPULL, 

	
	GPIO70_GPIO | PIN_OUTPUT_LOW, 
	GPIO71_GPIO | PIN_OUTPUT_LOW, 
	GPIO72_GPIO | PIN_OUTPUT_LOW, 
	GPIO73_GPIO | PIN_OUTPUT_LOW, 
	GPIO74_GPIO | PIN_INPUT_PULLUP, 
	GPIO75_GPIO | PIN_OUTPUT_LOW, 
	GPIO76_GPIO | PIN_OUTPUT_HIGH, 
	GPIO77_GPIO | PIN_INPUT_PULLDOWN, 

	GPIO78_GPIO | PIN_OUTPUT_LOW,	
	GPIO79_GPIO | PIN_OUTPUT_LOW,	
	GPIO80_GPIO | PIN_OUTPUT_LOW,	
	GPIO81_GPIO | PIN_OUTPUT_LOW,	
	GPIO82_GPIO | PIN_OUTPUT_LOW,	

	
	GPIO83_GPIO | PIN_OUTPUT_LOW, 
	GPIO84_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO85_GPIO | PIN_OUTPUT_LOW, 

	GPIO86_GPIO | PIN_INPUT_PULLDOWN,	
	GPIO87_GPIO | PIN_OUTPUT_LOW,	
	GPIO88_GPIO | PIN_OUTPUT_LOW,	
	GPIO89_GPIO | PIN_OUTPUT_LOW,	
	GPIO90_GPIO | PIN_INPUT_PULLDOWN,	

	
	GPIO91_GPIO | PIN_OUTPUT_LOW, 

	GPIO92_GPIO | PIN_OUTPUT_LOW,	
	GPIO93_GPIO | PIN_INPUT_NOPULL,	

	GPIO94_GPIO | PIN_OUTPUT_HIGH,	

	GPIO95_GPIO | PIN_INPUT_NOPULL,	

	
	GPIO96_GPIO | PIN_INPUT_NOPULL,	
	GPIO97_GPIO | PIN_OUTPUT_LOW,	

	
	GPIO128_MC2_CLK,						
	GPIO129_MC2_CMD | PIN_INPUT_PULLUP,		
	GPIO130_MC2_RSTN,						
	GPIO131_MC2_DAT0 | PIN_INPUT_PULLUP,	
	GPIO132_MC2_DAT1 | PIN_INPUT_PULLUP,	
	GPIO133_MC2_DAT2 | PIN_INPUT_PULLUP,	
	GPIO134_MC2_DAT3 | PIN_INPUT_PULLUP,	
	GPIO135_MC2_DAT4 | PIN_INPUT_PULLUP,	
	GPIO136_MC2_DAT5 | PIN_INPUT_PULLUP,	
	GPIO137_MC2_DAT6 | PIN_INPUT_PULLUP,	
	GPIO138_MC2_DAT7 | PIN_INPUT_PULLUP,	

	
	GPIO139_GPIO | PIN_OUTPUT_LOW,	
	GPIO140_GPIO | PIN_OUTPUT_LOW,	
	GPIO141_GPIO | PIN_OUTPUT_LOW,	
	GPIO142_GPIO | PIN_OUTPUT_LOW,	

	
	GPIO143_GPIO | PIN_OUTPUT_LOW, 
	GPIO144_GPIO | PIN_OUTPUT_LOW, 
	GPIO145_GPIO | PIN_OUTPUT_LOW, 
	GPIO146_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO147_GPIO| PIN_OUTPUT_LOW,	
	GPIO148_GPIO| PIN_OUTPUT_LOW,	

	
	GPIO149_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO150_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO151_GPIO | PIN_OUTPUT_HIGH, 

	
	
	GPIO152_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO153_GPIO | PIN_OUTPUT_LOW,
	GPIO154_GPIO | PIN_OUTPUT_LOW,	

	
	GPIO155_GPIO | PIN_OUTPUT_HIGH,	

	
	GPIO156_GPIO | PIN_INPUT_PULLDOWN,	

	
	GPIO157_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO158_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO159_GPIO | PIN_INPUT_PULLDOWN, 

	
	GPIO160_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO161_GPIO | PIN_OUTPUT_LOW, 
	
	GPIO162_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO163_GPIO | PIN_INPUT_NOPULL, 

	
	GPIO164_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO165_GPIO | PIN_INPUT_NOPULL, 

	
	GPIO166_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO167_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO168_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO169_GPIO | PIN_INPUT_PULLDOWN,  

	GPIO170_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO171_GPIO | PIN_INPUT_PULLDOWN, 

	

	
	GPIO192_GPIO | PIN_OUTPUT_HIGH, 

	
         
        GPIO193_MSP2_TXD,   
        GPIO194_MSP2_TCK,   
        GPIO195_MSP2_TFS,   
        GPIO196_MSP2_RXD,   

	
	GPIO197_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO198_GPIO | PIN_OUTPUT_LOW, 
	GPIO199_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO200_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO201_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO202_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO203_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO204_GPIO | PIN_OUTPUT_HIGH, 

	
	GPIO205_GPIO | PIN_INPUT_PULLUP, 

	
	GPIO206_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO207_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO208_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO209_GPIO | PIN_INPUT_NOPULL, 

	
	GPIO210_GPIO | PIN_OUTPUT_LOW, 
	GPIO211_GPIO | PIN_OUTPUT_LOW, 
	GPIO212_GPIO | PIN_OUTPUT_LOW, 
	GPIO213_GPIO | PIN_OUTPUT_LOW, 
	GPIO214_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO215_GPIO | PIN_OUTPUT_LOW, 
	GPIO216_GPIO | PIN_OUTPUT_LOW, 
	GPIO217_GPIO | PIN_OUTPUT_LOW, 
	GPIO218_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO219_GPIO | PIN_OUTPUT_LOW, 
	GPIO220_GPIO | PIN_OUTPUT_LOW, 
	GPIO221_GPIO | PIN_OUTPUT_LOW, 
	GPIO222_GPIO | PIN_OUTPUT_LOW, 
	GPIO223_GPIO | PIN_OUTPUT_HIGH, 
	GPIO224_GPIO | PIN_OUTPUT_LOW, 
	GPIO225_GPIO | PIN_OUTPUT_LOW, 

	GPIO226_GPIO | PIN_OUTPUT_LOW, 
	GPIO227_GPIO | PIN_OUTPUT_LOW, 
	GPIO228_GPIO | PIN_OUTPUT_LOW, 

	
	GPIO229_I2C3_SDA, 
	GPIO230_I2C3_SCL | PIN_INPUT_PULLUP, 

	
};

static pin_cfg_t csndug_pins_evm[] = {
	
	GPIO80_GPIO | PIN_OUTPUT_HIGH,  
	GPIO81_GPIO | PIN_INPUT_NOPULL, 
	
#ifdef CONFIG_REWORKED_EVM	
	GPIO94_GPIO | PIN_INPUT_NOPULL,    
#else
	GPIO94_GPIO | PIN_OUTPUT_LOW,   
#endif	
	GPIO209_GPIO | PIN_OUTPUT_LOW,	    

	
	GPIO229_GPIO | PIN_OUTPUT_LOW,      
	GPIO230_GPIO | PIN_OUTPUT_LOW,      
	
};

static pin_cfg_t csndug_pins_evt_xa[] = {
	
#if defined(CONFIG_MACH_DUMMY) || defined(CONFIG_MACH_DUMMY)
	GPIO80_GPIO | PIN_OUTPUT_LOW,   
	GPIO81_GPIO | PIN_OUTPUT_LOW,   
#elif defined(CONFIG_MACH_DUMMY)
	GPIO80_GPIO | PIN_OUTPUT_LOW,   
	GPIO81_GPIO | PIN_OUTPUT_LOW,   
#else 
	GPIO80_GPIO | PIN_OUTPUT_LOW,   
	GPIO81_GPIO | PIN_OUTPUT_LOW,   
#endif
	
	GPIO94_GPIO | PIN_OUTPUT_HIGH,
	GPIO209_GPIO | PIN_INPUT_NOPULL,

	
	GPIO229_I2C3_SDA,
	GPIO230_I2C3_SCL,
	
};

static UX500_PINS(csndug_pins_uart0,
	GPIO0_U0_CTSn	| PIN_INPUT_PULLUP,
	GPIO1_U0_RTSn	| PIN_OUTPUT_HIGH,
	GPIO2_U0_RXD	| PIN_INPUT_PULLUP,
	GPIO3_U0_TXD	| PIN_OUTPUT_HIGH,
);

static UX500_PINS(csndug_pins_i2c0,
	GPIO147_I2C0_SCL | PIN_INPUT_NOPULL,
	GPIO148_I2C0_SDA | PIN_INPUT_NOPULL,

);

static UX500_PINS(csndug_pins_i2c1,
	GPIO16_I2C1_SCL | PIN_INPUT_NOPULL,
	GPIO17_I2C1_SDA | PIN_INPUT_NOPULL,

);

static UX500_PINS(csndug_pins_i2c2,
	GPIO10_I2C2_SDA	| PIN_INPUT_NOPULL,
	GPIO11_I2C2_SCL	| PIN_INPUT_NOPULL,
);

static UX500_PINS(csndug_pins_i2c3,
        GPIO229_I2C3_SDA | PIN_INPUT_NOPULL,
        GPIO230_I2C3_SCL | PIN_INPUT_NOPULL,
);

static UX500_PINS(csndug_pins_touch,
	
	GPIO202_GPIO | PIN_INPUT_PULLUP, 
	
	GPIO204_GPIO | PIN_OUTPUT_HIGH, 
);

static UX500_PINS(csndug_pins_sdi0,

	GPIO22_MC0_FBCLK	| PIN_INPUT_NOPULL,	
	GPIO23_MC0_CLK		| PIN_OUTPUT_LOW,	
	GPIO24_MC0_CMD		| PIN_OUTPUT_LOW,	
	GPIO25_MC0_DAT0		| PIN_OUTPUT_LOW,	
	GPIO26_MC0_DAT1		| PIN_OUTPUT_LOW,	
	GPIO27_MC0_DAT2		| PIN_OUTPUT_LOW,	
	GPIO28_MC0_DAT3		| PIN_OUTPUT_LOW,	

);

static UX500_PINS(csndug_pins_sdi1,
	GPIO208_MC1_CLK		| PIN_OUTPUT_LOW,
	
	GPIO210_MC1_CMD		| PIN_INPUT_PULLUP,
	GPIO211_MC1_DAT0	| PIN_INPUT_PULLUP,
	GPIO212_MC1_DAT1	| PIN_INPUT_PULLUP,
	GPIO213_MC1_DAT2	| PIN_INPUT_PULLUP,
	GPIO214_MC1_DAT3	| PIN_INPUT_PULLUP,
);

static UX500_PINS(csndug_pins_sdi2,
#if 0
	GPIO128_MC2_CLKA,	
	GPIO129_MC2_CMD,	
	GPIO130_MC2_RSTN,	
	GPIO131_MC2_DAT0,	
	GPIO132_MC2_DAT1,	
	GPIO133_MC2_DAT2,	
	GPIO134_MC2_DAT3,	
	GPIO135_MC2_DAT4,	
	GPIO136_MC2_DAT5,	
	GPIO137_MC2_DAT6,	
	GPIO138_MC2_DAT7,	
#endif
);

static UX500_PINS(csndug_pins_sdi3,
#ifdef CONFIG_VIATELECOM_AP_SYNC_CBP
	
#else
	GPIO219_MC3_CLK		| PIN_OUTPUT_LOW,
#if !defined(CONFIG_MACH_DUMMY) && !defined(CONFIG_MACH_DUMMY)
	GPIO221_MC3_CMD		| PIN_INPUT_PULLUP,
	GPIO222_MC3_DAT0	| PIN_INPUT_PULLUP,
	GPIO223_MC3_DAT1	| PIN_INPUT_PULLUP,
	GPIO224_MC3_DAT2	| PIN_INPUT_PULLUP,
	GPIO225_MC3_DAT3	| PIN_INPUT_PULLUP,
#endif
#endif
);

static UX500_PINS(csndug_pins_usb,
	GPIO256_USB_NXT		| PIN_INPUT_PULLDOWN,
	GPIO257_USB_STP		| PIN_OUTPUT_LOW,
	GPIO258_USB_XCLK	| PIN_INPUT_PULLDOWN,
	GPIO259_USB_DIR		| PIN_INPUT_PULLDOWN,
	GPIO260_USB_DAT7	| PIN_OUTPUT_LOW,
	GPIO261_USB_DAT6	| PIN_OUTPUT_LOW,
	GPIO262_USB_DAT5	| PIN_OUTPUT_LOW,
	GPIO263_USB_DAT4	| PIN_OUTPUT_LOW,
	GPIO264_USB_DAT3	| PIN_OUTPUT_LOW,
	GPIO265_USB_DAT2	| PIN_OUTPUT_LOW,
	GPIO266_USB_DAT1	| PIN_OUTPUT_LOW,
	GPIO267_USB_DAT0	| PIN_OUTPUT_LOW,
);

static struct ux500_pin_lookup csndug_runtime_pins[] = {
	PIN_LOOKUP("uart0", &csndug_pins_uart0),
	PIN_LOOKUP("nmk-i2c.0", &csndug_pins_i2c0),
	PIN_LOOKUP("nmk-i2c.1", &csndug_pins_i2c1),
	PIN_LOOKUP("nmk-i2c.2", &csndug_pins_i2c2),
	PIN_LOOKUP("nmk-i2c.3", &csndug_pins_i2c3),
	
	
	PIN_LOOKUP("sdi2", &csndug_pins_sdi2),
	PIN_LOOKUP("sdi3", &csndug_pins_sdi3),
	#ifdef CONFIG_TOUCHSCREEN_SYNAPTICS_3K
	PIN_LOOKUP(SYNAPTICS_3200_NAME, &csndug_pins_touch),
	#endif
	#ifdef CONFIG_TOUCHSCREEN_ATMEL
	PIN_LOOKUP(ATMEL_QT602240_NAME, &csndug_pins_touch),
	#endif
	PIN_LOOKUP("ab8500-usb.0", &csndug_pins_usb),
};

static pin_cfg_t csndug_pins_common_power_save_bank0[] = {
	GPIO2_U0_RXD | PIN_SLPM_INPUT_PULLUP | PIN_SLPM_WAKEUP_DISABLE | PIN_SLPM_PDIS_DISABLED,
	GPIO3_U0_TXD | PIN_SLPM_OUTPUT_HIGH | PIN_SLPM_WAKEUP_DISABLE | PIN_SLPM_PDIS_DISABLED,
};

static pin_cfg_t csndug_pins_common_power_save_bank1[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank2[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank3[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank4[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank5[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank6[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank7[] = {
};

static pin_cfg_t csndug_pins_common_power_save_bank8[] = {
};

static void csndug_pins_suspend_force(void)
{
	
	
	
	
		sleep_pins_config_pm(csndug_pins_common_power_save_bank0,
			ARRAY_SIZE(csndug_pins_common_power_save_bank0));

	sleep_pins_config_pm(csndug_pins_common_power_save_bank1,
		ARRAY_SIZE(csndug_pins_common_power_save_bank1));

	
	
	
	
		sleep_pins_config_pm(csndug_pins_common_power_save_bank2,
			ARRAY_SIZE(csndug_pins_common_power_save_bank2));

	sleep_pins_config_pm(csndug_pins_common_power_save_bank3,
		ARRAY_SIZE(csndug_pins_common_power_save_bank3));


	
	
	
	
		sleep_pins_config_pm(csndug_pins_common_power_save_bank4,
			ARRAY_SIZE(csndug_pins_common_power_save_bank4));

	
	
	
	
		sleep_pins_config_pm(csndug_pins_common_power_save_bank5,
			ARRAY_SIZE(csndug_pins_common_power_save_bank5));

	
	
	
	
	
	
	
		sleep_pins_config_pm(csndug_pins_common_power_save_bank6,
			ARRAY_SIZE(csndug_pins_common_power_save_bank6));

	
	
	
	
	
	
	
		sleep_pins_config_pm(csndug_pins_common_power_save_bank7,
			ARRAY_SIZE(csndug_pins_common_power_save_bank7));

	sleep_pins_config_pm(csndug_pins_common_power_save_bank8,
		ARRAY_SIZE(csndug_pins_common_power_save_bank8));
}

static void csndug_pins_suspend_force_mux(void)
{
	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank0,
		ARRAY_SIZE(csndug_pins_common_power_save_bank0));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank1,
		ARRAY_SIZE(csndug_pins_common_power_save_bank1));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank2,
		ARRAY_SIZE(csndug_pins_common_power_save_bank2));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank3,
		ARRAY_SIZE(csndug_pins_common_power_save_bank3));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank4,
		ARRAY_SIZE(csndug_pins_common_power_save_bank4));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank5,
		ARRAY_SIZE(csndug_pins_common_power_save_bank5));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank6,
		ARRAY_SIZE(csndug_pins_common_power_save_bank6));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank7,
		ARRAY_SIZE(csndug_pins_common_power_save_bank7));

	sleep_pins_config_pm_mux(csndug_pins_common_power_save_bank8,
		ARRAY_SIZE(csndug_pins_common_power_save_bank8));
}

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
#if 0
static UX500_PINS(csndug_offchip_gpio_cfg,
	AB8500_PIN_GPIO(37) | PIN_OUTPUT_HIGH,
);
#endif
#if defined(CONFIG_MACH_DUMMY)
static pin_cfg_t cp2dcg_cbp_pins[] = {
	GPIO64_GPIO | PIN_INPUT_NOPULL,		
	GPIO65_GPIO | PIN_INPUT_NOPULL,		
	GPIO66_GPIO | PIN_INPUT_NOPULL,		
	GPIO67_GPIO | PIN_OUTPUT_LOW,		
	GPIO70_GPIO | PIN_OUTPUT_LOW,		

	GPIO71_GPIO | PIN_OUTPUT_LOW,		
	GPIO72_GPIO | PIN_OUTPUT_LOW,		

	GPIO73_GPIO | PIN_INPUT_NOPULL,		
	GPIO74_GPIO | PIN_INPUT_NOPULL,		
	GPIO75_GPIO | PIN_OUTPUT_LOW,		
	GPIO76_GPIO | PIN_INPUT_PULLUP,		

	GPIO77_GPIO | PIN_INPUT_NOPULL,		

	GPIO83_GPIO | PIN_OUTPUT_LOW,		
	GPIO84_GPIO | PIN_OUTPUT_LOW,		
	

	GPIO29_U2_RXD,		
	GPIO30_U2_TXD,		
	GPIO31_U2_CTSn,		
	GPIO32_U2_RTSn,		

	GPIO219_MC3_CLK,
	GPIO221_MC3_CMD | PIN_INPUT_PULLUP,
	GPIO222_MC3_DAT0 | PIN_INPUT_PULLUP,
	GPIO223_MC3_DAT1 | PIN_INPUT_PULLUP,
	GPIO224_MC3_DAT2 | PIN_INPUT_PULLUP,
	GPIO225_MC3_DAT3 | PIN_INPUT_PULLUP,
};
#endif

void __init csndug_pins_init(void)
{

	nmk_config_pins(csndug_pins_common,
				ARRAY_SIZE(csndug_pins_common));
	

	ux500_pins_add(csndug_runtime_pins, ARRAY_SIZE(csndug_runtime_pins));

	suspend_set_pins_force_fn(csndug_pins_suspend_force,
				  csndug_pins_suspend_force_mux);
}

static pin_cfg_t csndug_pins_emmc_suspend[] = {
	GPIO128_MC2_CLKA,	
	GPIO129_MC2_CMD,    
	GPIO130_MC2_RSTN,	
	GPIO131_MC2_DAT0,	
	GPIO132_MC2_DAT1,	
	GPIO133_MC2_DAT2,	
	GPIO134_MC2_DAT3,	
	GPIO135_MC2_DAT4,	
	GPIO136_MC2_DAT5,	
	GPIO137_MC2_DAT6,	
	GPIO138_MC2_DAT7,	
};

static pin_cfg_t csndug_pins_emmc_resume[] = {
	GPIO128_MC2_CLKA,	
	GPIO129_MC2_CMD,	
	GPIO130_MC2_RSTN,	
	GPIO131_MC2_DAT0,	
	GPIO132_MC2_DAT1,	
	GPIO133_MC2_DAT2,	
	GPIO134_MC2_DAT3,	
	GPIO135_MC2_DAT4,	
	GPIO136_MC2_DAT5,	
	GPIO137_MC2_DAT6,	
	GPIO138_MC2_DAT7,	
};

#if 0
static pin_cfg_t csndug_evm_pins_sd_suspend[] = {
	GPIO22_GPIO     | PIN_INPUT_NOPULL,	
	GPIO23_GPIO     | PIN_OUTPUT_LOW,	
	GPIO24_GPIO     | PIN_OUTPUT_LOW,	
	GPIO25_GPIO     | PIN_OUTPUT_LOW,	
	GPIO26_GPIO     | PIN_OUTPUT_LOW,	
	GPIO27_GPIO     | PIN_OUTPUT_LOW,	
	GPIO28_GPIO     | PIN_OUTPUT_LOW,	
	GPIO30_GPIO		| PIN_INPUT_PULLUP,	
};

static pin_cfg_t csndug_evm_pins_sd_resume[] = {
	GPIO22_MC0_FBCLK,					
	GPIO23_MC0_CLK,						
	GPIO24_MC0_CMD,						
	GPIO25_MC0_DAT0,					
	GPIO26_MC0_DAT1,					
	GPIO27_MC0_DAT2,					
	GPIO28_MC0_DAT3,					
	GPIO30_GPIO		| PIN_INPUT_PULLUP,	
};
#endif

static pin_cfg_t csndug_evt_pins_sd_suspend[] = {
	GPIO18_GPIO		| PIN_OUTPUT_LOW,	
	GPIO19_GPIO		| PIN_OUTPUT_LOW,	
	GPIO20_GPIO		| PIN_OUTPUT_LOW,	
	GPIO21_GPIO		| PIN_OUTPUT_LOW,	
	GPIO22_GPIO     | PIN_INPUT_PULLDOWN,	
	GPIO23_GPIO     | PIN_OUTPUT_LOW,	
	GPIO24_GPIO     | PIN_OUTPUT_LOW,	
	GPIO25_GPIO     | PIN_OUTPUT_LOW,	
	GPIO26_GPIO     | PIN_OUTPUT_LOW,	
	GPIO27_GPIO     | PIN_OUTPUT_LOW,	
	GPIO28_GPIO     | PIN_OUTPUT_LOW,	
	
};

static pin_cfg_t csndug_evt_pins_sd_resume[] = {
	GPIO18_MC0_CMDDIR,					
	GPIO19_MC0_DAT0DIR,					
	GPIO20_MC0_DAT2DIR,					
	GPIO21_GPIO| PIN_OUTPUT_LOW,		
	GPIO22_MC0_FBCLK,					
	GPIO23_MC0_CLK,						
	GPIO24_MC0_CMD,						
	GPIO25_MC0_DAT0,					
	GPIO26_MC0_DAT1,					
	GPIO27_MC0_DAT2,					
	GPIO28_MC0_DAT3,					
};

static unsigned long csndug_gsm_radio_on_table[] = {
	GPIO64_GPIO	| PIN_INPUT_PULLDOWN,	
	GPIO71_GPIO	| PIN_OUTPUT_LOW,	
	GPIO67_GPIO	| PIN_INPUT_PULLDOWN,	
	GPIO70_GPIO	| PIN_OUTPUT_LOW,	
	GPIO65_GPIO	| PIN_INPUT_PULLDOWN,	
	GPIO66_GPIO	| PIN_OUTPUT_LOW,	
	
	
};

static unsigned long csndug_gsm_radio_off_table[] = {
	GPIO64_GPIO	| PIN_INPUT_PULLDOWN,	
	GPIO71_GPIO	| PIN_OUTPUT_LOW,	
	GPIO67_GPIO	| PIN_INPUT_PULLDOWN,	
	GPIO70_GPIO	| PIN_OUTPUT_LOW,	
	GPIO65_GPIO	| PIN_INPUT_PULLDOWN,	
	GPIO66_GPIO	| PIN_OUTPUT_LOW,	
	GPIO84_GPIO	| PIN_OUTPUT_LOW,	
	GPIO83_GPIO	| PIN_OUTPUT_LOW,	
	
	GPIO31_GPIO | PIN_OUTPUT_LOW,
	GPIO32_GPIO | PIN_OUTPUT_LOW,
	GPIO29_GPIO | PIN_OUTPUT_LOW,
	GPIO30_GPIO | PIN_OUTPUT_LOW,
};

static unsigned long csndug_gsm_uart_suspend_table[] = {
	
	GPIO29_GPIO | PIN_INPUT_PULLUP,
	GPIO30_GPIO | PIN_OUTPUT_HIGH,
	GPIO31_GPIO | PIN_INPUT_PULLUP,
	GPIO32_GPIO | PIN_OUTPUT_HIGH,
};

static unsigned long csndug_gsm_uart_resume_table[] = {
	
	GPIO31_U2_CTSn   | PIN_INPUT_PULLUP,
	GPIO32_U2_RTSn   | PIN_OUTPUT_HIGH,
	GPIO29_U2_RXD    | PIN_INPUT_PULLUP,
	GPIO30_U2_TXD    | PIN_OUTPUT_HIGH,
};

void config_gsm_radio_suspend_table(int suspend)
{
	int ret = 0;

	if (suspend)
		ret = nmk_config_pins(csndug_gsm_uart_suspend_table, ARRAY_SIZE(csndug_gsm_uart_suspend_table));
	else
		ret = nmk_config_pins(csndug_gsm_uart_resume_table, ARRAY_SIZE(csndug_gsm_uart_resume_table));

	if(ret < 0)
		pr_err("[GSM_RADIO] Set GSM UART pin fail on %s\n", suspend ? "suspend" : "resume");
}
EXPORT_SYMBOL(config_gsm_radio_suspend_table);

void config_gsm_radio_table(int on)
{
	int ret = 0;

	if (on)
		ret = nmk_config_pins(csndug_gsm_radio_on_table, ARRAY_SIZE(csndug_gsm_radio_on_table));
	else
		ret = nmk_config_pins(csndug_gsm_radio_off_table, ARRAY_SIZE(csndug_gsm_radio_off_table));

	if(ret < 0)
		pr_err("[GSM_RADIO] Set modem %s pin fail\n", on ? "on" : "off");
}
EXPORT_SYMBOL(config_gsm_radio_table);

static pin_cfg_t csndug_evt_pins_msp0_suspend[] = {
	GPIO12_MSP0_TXD,    
	GPIO13_MSP0_TFS,    
	GPIO14_MSP0_TCK,    
	GPIO15_MSP0_RXD,    
};

static pin_cfg_t csndug_evt_pins_msp0_resume[] = {
	GPIO12_MSP0_TXD,    
	GPIO13_MSP0_TFS,    
	GPIO14_MSP0_TCK,    
	GPIO15_MSP0_RXD,    
};

static pin_cfg_t csndug_evt_pins_msp1_suspend[] = {
	GPIO33_MSP1_TXD,    
	GPIO34_MSP1_TFS,    
	GPIO35_MSP1_TCK,    
	GPIO36_MSP1_RXD,    
};

static pin_cfg_t csndug_evt_pins_msp1_resume[] = {
	GPIO33_MSP1_TXD,    
	GPIO34_MSP1_TFS,    
	GPIO35_MSP1_TCK,    
	GPIO36_MSP1_RXD,    
};

static pin_cfg_t csndug_evt_pins_msp2_suspend[] = {
	GPIO193_MSP2_TXD,   
	GPIO194_MSP2_TCK,   
	GPIO195_MSP2_TFS,   
	GPIO196_MSP2_RXD,   
};

static pin_cfg_t csndug_evt_pins_msp2_resume[] = {
	GPIO193_MSP2_TXD,   
	GPIO194_MSP2_TCK,   
	GPIO195_MSP2_TFS,   
	GPIO196_MSP2_RXD,   
};
static pin_cfg_t csndug_evt_pins_msp2_suspend_flight_mode[] = {
	GPIO193_GPIO | PIN_OUTPUT_LOW,   
	GPIO194_GPIO | PIN_OUTPUT_LOW,   
	GPIO195_GPIO | PIN_OUTPUT_LOW,   
	GPIO196_GPIO | PIN_OUTPUT_LOW,   
};

static pin_cfg_t csndug_evt_pins_msp2_resume_flight_mode[] = {
	GPIO193_GPIO | PIN_OUTPUT_LOW,   
	GPIO194_GPIO | PIN_OUTPUT_LOW,   
	GPIO195_GPIO | PIN_OUTPUT_LOW,   
	GPIO196_GPIO | PIN_OUTPUT_LOW,   
};

void pincfg_emmc_suspend(void)
{
	nmk_config_pins(csndug_pins_emmc_suspend, ARRAY_SIZE(csndug_pins_emmc_suspend));
}
EXPORT_SYMBOL(pincfg_emmc_suspend);

void pincfg_emmc_resume(void)
{
	nmk_config_pins(csndug_pins_emmc_resume, ARRAY_SIZE(csndug_pins_emmc_resume));
}
EXPORT_SYMBOL(pincfg_emmc_resume);


void pincfg_sd_suspend(void)
{
	nmk_config_pins(csndug_evt_pins_sd_suspend, ARRAY_SIZE(csndug_evt_pins_sd_suspend));
}
EXPORT_SYMBOL(pincfg_sd_suspend);

void pincfg_sd_resume(void)
{
	nmk_config_pins(csndug_evt_pins_sd_resume, ARRAY_SIZE(csndug_evt_pins_sd_resume));
}
EXPORT_SYMBOL(pincfg_sd_resume);

#ifdef CONFIG_VIATELECOM_AP_SYNC_CBP
static pin_cfg_t csndug_pins_cbp_sdio_suspend[] = {
	GPIO219_MC3_CLK,
	GPIO220_MC3_FBCLK,
	GPIO221_MC3_CMD | PIN_INPUT_PULLUP,
	GPIO222_MC3_DAT0 | PIN_INPUT_PULLUP,
	GPIO223_MC3_DAT1 | PIN_INPUT_PULLUP,
	GPIO224_MC3_DAT2 | PIN_INPUT_PULLUP,
	GPIO225_MC3_DAT3 | PIN_INPUT_PULLUP
};

static pin_cfg_t csndug_pins_cbp_sdio_resume[] = {
	GPIO219_MC3_CLK,
	GPIO220_MC3_FBCLK,
	GPIO221_MC3_CMD | PIN_INPUT_PULLUP,
	GPIO222_MC3_DAT0 | PIN_INPUT_PULLUP,
	GPIO223_MC3_DAT1 | PIN_INPUT_PULLUP,
	GPIO224_MC3_DAT2 | PIN_INPUT_PULLUP,
	GPIO225_MC3_DAT3 | PIN_INPUT_PULLUP
};

void pincfg_cbp_sdio_suspend(void)
{
	nmk_config_pins(csndug_pins_cbp_sdio_suspend, ARRAY_SIZE(csndug_pins_cbp_sdio_suspend));
}
EXPORT_SYMBOL(pincfg_cbp_sdio_suspend);

void pincfg_cbp_sdio_resume(void)
{
	nmk_config_pins(csndug_pins_cbp_sdio_resume, ARRAY_SIZE(csndug_pins_cbp_sdio_resume));
}
EXPORT_SYMBOL(pincfg_cbp_sdio_resume);
#endif

void pincfg_msp0_suspend(void)
{
	nmk_config_pins(csndug_evt_pins_msp0_suspend, ARRAY_SIZE(csndug_evt_pins_msp0_suspend));
}
EXPORT_SYMBOL(pincfg_msp0_suspend);

void pincfg_msp0_resume(void)
{
	nmk_config_pins(csndug_evt_pins_msp0_resume, ARRAY_SIZE(csndug_evt_pins_msp0_resume));
}
EXPORT_SYMBOL(pincfg_msp0_resume);

void pincfg_msp1_suspend(void)
{
	nmk_config_pins(csndug_evt_pins_msp1_suspend, ARRAY_SIZE(csndug_evt_pins_msp1_suspend));
}
EXPORT_SYMBOL(pincfg_msp1_suspend);

void pincfg_msp1_resume(void)
{
	nmk_config_pins(csndug_evt_pins_msp1_resume, ARRAY_SIZE(csndug_evt_pins_msp1_resume));
}
EXPORT_SYMBOL(pincfg_msp1_resume);

void pincfg_msp2_suspend(int flightmode)
{
	if(flightmode==0)
	{
	
	nmk_config_pins(csndug_evt_pins_msp2_suspend_flight_mode, ARRAY_SIZE(csndug_evt_pins_msp2_suspend_flight_mode));
	}
	else
	{
	
	nmk_config_pins(csndug_evt_pins_msp2_suspend, ARRAY_SIZE(csndug_evt_pins_msp2_suspend));
	}
}
EXPORT_SYMBOL(pincfg_msp2_suspend);

void pincfg_msp2_resume(int flightmode)
{
	if(flightmode==0)
	{
	    
	    nmk_config_pins(csndug_evt_pins_msp2_resume_flight_mode, ARRAY_SIZE(csndug_evt_pins_msp2_resume_flight_mode));
	}
	else
	{
	    
	    nmk_config_pins(csndug_evt_pins_msp2_resume, ARRAY_SIZE(csndug_evt_pins_msp2_resume));
	}
}
EXPORT_SYMBOL(pincfg_msp2_resume);


#ifdef CONFIG_VIATELECOM_AP_SYNC_CBP
static unsigned long ap_slp_cbp_on_evm_table[] = {
	
	
	
	
	GPIO72_GPIO | PIN_OUTPUT_LOW,
	GPIO73_GPIO | PIN_INPUT_NOPULL,
	GPIO74_GPIO | PIN_INPUT_NOPULL,
	GPIO75_GPIO | PIN_OUTPUT_LOW,
	GPIO77_GPIO | PIN_INPUT_NOPULL,

	GPIO83_GPIO | PIN_OUTPUT_HIGH,
	GPIO84_GPIO | PIN_OUTPUT_LOW,
	

	GPIO29_U2_RXD,
	GPIO30_U2_TXD,
	GPIO31_U2_CTSn,
	GPIO32_U2_RTSn,
};

static unsigned long ap_slp_cbp_on_evt_table[] = {
	
	
	
	
	GPIO72_GPIO | PIN_OUTPUT_LOW,
	GPIO73_GPIO | PIN_INPUT_NOPULL,
	GPIO74_GPIO | PIN_INPUT_NOPULL,
	GPIO75_GPIO | PIN_OUTPUT_LOW,
	GPIO77_GPIO | PIN_INPUT_NOPULL,

	GPIO80_GPIO | PIN_OUTPUT_HIGH,

	GPIO83_GPIO | PIN_OUTPUT_HIGH,
	GPIO84_GPIO | PIN_OUTPUT_LOW,
	
	GPIO209_GPIO | PIN_INPUT_PULLUP,

	GPIO29_U2_RXD,
	GPIO30_U2_TXD,
	GPIO31_U2_CTSn,
	GPIO32_U2_RTSn,
};

static unsigned long ap_stby_cbp_on_evm_table[] = {
	
	
	
	GPIO72_GPIO | PIN_OUTPUT_LOW,
	GPIO73_GPIO | PIN_INPUT_NOPULL,
	GPIO74_GPIO | PIN_INPUT_NOPULL,
	GPIO75_GPIO | PIN_OUTPUT_LOW,
	GPIO77_GPIO | PIN_INPUT_NOPULL,

	GPIO83_GPIO | PIN_OUTPUT_HIGH,
	GPIO84_GPIO | PIN_OUTPUT_LOW,
	

	GPIO29_U2_RXD,
	GPIO30_U2_TXD,
	GPIO31_U2_CTSn,
	GPIO32_U2_RTSn,
};

static unsigned long ap_stby_cbp_on_evt_table[] = {
	
	
	
	GPIO72_GPIO | PIN_OUTPUT_LOW,
	GPIO73_GPIO | PIN_INPUT_NOPULL,
	GPIO74_GPIO | PIN_INPUT_NOPULL,
	GPIO75_GPIO | PIN_OUTPUT_LOW,
	GPIO77_GPIO | PIN_INPUT_NOPULL,

	GPIO80_GPIO | PIN_OUTPUT_HIGH,
	GPIO83_GPIO | PIN_OUTPUT_HIGH,
	GPIO84_GPIO | PIN_OUTPUT_LOW,
	
	GPIO209_GPIO | PIN_INPUT_PULLUP,

	GPIO29_U2_RXD,
	GPIO30_U2_TXD,
	GPIO31_U2_CTSn,
	GPIO32_U2_RTSn,
};

void config_cbp_table(int status)
{
	int ret = 0;

	if (!status) {
		if (csndug_get_board_revision() == BOARD_EVM) {
			printk("%s @ evm board!\n", __func__);
			ret = nmk_config_pins(ap_slp_cbp_on_evm_table, ARRAY_SIZE(ap_slp_cbp_on_evm_table));
		} else {
			printk("%s @ evt board!\n", __func__);
			ret = nmk_config_pins(ap_slp_cbp_on_evt_table, ARRAY_SIZE(ap_slp_cbp_on_evt_table));
		}
	} else {
		if (csndug_get_board_revision() == BOARD_EVM) {
			printk("%s @ evm board!\n", __func__);
			ret = nmk_config_pins(ap_stby_cbp_on_evm_table, ARRAY_SIZE(ap_stby_cbp_on_evm_table));
		} else {
			printk("%s @ evt board!\n", __func__);
			ret = nmk_config_pins(ap_stby_cbp_on_evt_table, ARRAY_SIZE(ap_stby_cbp_on_evt_table));
		}
	}

	if(ret < 0)
		pr_err("[CBP_RADIO] Set cbp modem %s pin fail\n", status ? "suspend" : "resume");
}
EXPORT_SYMBOL(config_cbp_table);
#endif

static pin_cfg_t csndug_pins_usb_suspend[] = {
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

static pin_cfg_t csndug_pins_usb_resume[] = {
	GPIO256_USB_NXT | PIN_INPUT_NOPULL,
	GPIO257_USB_STP | PIN_OUTPUT_LOW,
	GPIO258_USB_XCLK | PIN_INPUT_NOPULL,
	GPIO259_USB_DIR | PIN_INPUT_NOPULL,
	GPIO260_USB_DAT7 | PIN_OUTPUT_LOW,
	GPIO261_USB_DAT6 | PIN_OUTPUT_LOW,
	GPIO262_USB_DAT5 | PIN_OUTPUT_LOW,
	GPIO263_USB_DAT4 | PIN_OUTPUT_LOW,
	GPIO264_USB_DAT3 | PIN_OUTPUT_LOW,
	GPIO265_USB_DAT2 | PIN_OUTPUT_LOW,
	GPIO266_USB_DAT1 | PIN_OUTPUT_LOW,
	GPIO267_USB_DAT0 | PIN_OUTPUT_LOW,
};

void cp2_pincfg_usb_suspend(void)
{
	printk(KERN_INFO "[USB] %s\n", __func__);
	nmk_config_pins(csndug_pins_usb_suspend, ARRAY_SIZE(csndug_pins_usb_suspend));
}
EXPORT_SYMBOL(cp2_pincfg_usb_suspend);

void cp2_pincfg_usb_resume(void)
{
	printk(KERN_INFO "[USB] %s\n", __func__);
	nmk_config_pins(csndug_pins_usb_resume, ARRAY_SIZE(csndug_pins_usb_resume));
}
EXPORT_SYMBOL(cp2_pincfg_usb_resume);

void  __init csndug_gps_init(void)
	{
	 	int err =0;
		err = gpio_request(AB8500_PIN_GPIO(13), "RF_VDDIO_1V8_EN");
		if (err) {
			pr_err("[GPS]Unable to get GPIO %d  err %d\n", AB8500_PIN_GPIO(13),err);
			gpio_free(AB8500_PIN_GPIO(13));
		}
		err = gpio_direction_output(AB8500_PIN_GPIO(13), 1);
		if (err) {
			pr_err("[GPS]Unable to set GPIO %d in output mode, err %d\n", AB8500_PIN_GPIO(13), err);
		}

		 
	}

static int __init csndug_offchip_gpio_init(void)
{
	
	

	return 0;
}
late_initcall(csndug_offchip_gpio_init);
