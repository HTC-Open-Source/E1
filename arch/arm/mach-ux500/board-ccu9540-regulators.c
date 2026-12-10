/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * License Terms: GNU General Public License v2
 *
 * Authors: Alexandre Torgue <alexandre.torgue@stericsson.com>
 *
 *
 * CCU9540 board specific initialization for regulators
 */
#include <linux/kernel.h>
#include <asm/mach-types.h>
#include <mach/id.h> 
#include "board-ccu9540-regulators.h"

static struct regulator_consumer_supply ab9540_vaux1_consumers[] = {
	
	REGULATOR_SUPPLY("vddi", "mcde_disp_sony_acx424akp.0"),
	
	REGULATOR_SUPPLY("vdd1", "samsung_s6d16d0.0"),
	
	REGULATOR_SUPPLY("vdd1", "samsung_s6d16d0.1"),
	
	REGULATOR_SUPPLY("vdd1", "toshiba_dsi2lvds.0"),
	
	REGULATOR_SUPPLY("vddi", "himax_hx8392.0"),
	
	REGULATOR_SUPPLY("vcc", "gpio-keys.0"),
	
	REGULATOR_SUPPLY("vcc", "2-0029"),
	
	REGULATOR_SUPPLY("vdd", "lsm303dlh.0"),
	
	REGULATOR_SUPPLY("vdd", "lsm303dlh.1"),
	
	REGULATOR_SUPPLY("avdd", "3-005c"),
	REGULATOR_SUPPLY("avdd", "3-005d"),
	
	REGULATOR_SUPPLY("vdd", "3-004b"),
	
	REGULATOR_SUPPLY("vdd", "l3g4200d"),
	
	REGULATOR_SUPPLY("vdd", "sensor1p.0"),
	
	REGULATOR_SUPPLY("vdd", "3-0029"),
	
	REGULATOR_SUPPLY("vdd", "2-005c"),
	
	REGULATOR_SUPPLY("vcpin", "spi8.0"),
	
	REGULATOR_SUPPLY("vaux12v5", "mmio_camera"),
	REGULATOR_SUPPLY("vaux12v5", "mmio_camera_raw"),
	REGULATOR_SUPPLY("vaux12v5", "mmio_camera_yuv"),
};

static struct regulator_consumer_supply ab9540_vaux2_consumers[] = {
	
	REGULATOR_SUPPLY("vmmc", "sdi4"),
	
	REGULATOR_SUPPLY("vcc-N2158", "ab850x-codec.0"),
	
	REGULATOR_SUPPLY("vcc-N2158", "ab8500-acc-det.0"),
	
	REGULATOR_SUPPLY("vcc-N2158", "mcde_tv_ab8500.4"),
	
	REGULATOR_SUPPLY("vcc-N2158", "av8100_hdmi.3"),
};

static struct regulator_consumer_supply ab9540_vaux3_consumers[] = {
	REGULATOR_SUPPLY("v-SD-STM", "stm"),
	
	REGULATOR_SUPPLY("vmmc", "sdi0"),
};
static struct regulator_consumer_supply ab9540_vaux4_consumers[] = {
	
	REGULATOR_SUPPLY("vnfc-se", "st21nfca"),
};

static struct regulator_consumer_supply ab9540_vtvout_consumers[] = {
	
	REGULATOR_SUPPLY("vtvout", "ab8500-denc.0"),
	
	REGULATOR_SUPPLY("vddadc", "ab8500-gpadc.0"),
	
	REGULATOR_SUPPLY("vddadc", "ab8500-charger.0"),
	
	REGULATOR_SUPPLY("vddadc", "1-002c"),
	
	REGULATOR_SUPPLY("vtvout", "mcde_tv_ab8500.4"),
};

static struct regulator_consumer_supply ab9540_vaudio_consumers[] = {
	
	REGULATOR_SUPPLY("v-audio", NULL),
};

static struct regulator_consumer_supply ab9540_vamic1_consumers[] = {
	
	REGULATOR_SUPPLY("v-amic1", NULL),
};

static struct regulator_consumer_supply ab9540_vamic2_consumers[] = {
	
	REGULATOR_SUPPLY("v-amic2", NULL),
};

static struct regulator_consumer_supply ab9540_vdmic_consumers[] = {
	
	REGULATOR_SUPPLY("v-dmic", NULL),
};

static struct regulator_consumer_supply ab9540_vintcore_consumers[] = {
	
	REGULATOR_SUPPLY("v-intcore", NULL),
	
	REGULATOR_SUPPLY("vddulpivio18", "ab9540-usb.0"),
};

static struct regulator_consumer_supply ab9540_vana_consumers[] = {
	
	REGULATOR_SUPPLY("vdddsi1v2", "mcde"),
	REGULATOR_SUPPLY("vdddsi1v2", "dsilink.0"),
	REGULATOR_SUPPLY("vdddsi1v2", "dsilink.1"),
	REGULATOR_SUPPLY("vdddsi1v2", "dsilink.2"),
	
	REGULATOR_SUPPLY("vddcsi1v2", "mmio_camera"),
	REGULATOR_SUPPLY("vddcsi1v2", "mmio_camera_raw"),
	REGULATOR_SUPPLY("vddcsi1v2", "mmio_camera_yuv"),
};

static struct regulator_consumer_supply ab9540_sysclkreq_2_consumers[] = {
	
	REGULATOR_SUPPLY("gbf_1v8", "cg2900-uart.0"),
};

static struct regulator_consumer_supply ab9540_sysclkreq_4_consumers[] = {
	
	REGULATOR_SUPPLY("wlan_1v8", "cw1200_wlan.0"),
};

struct ab8500_regulator_reg_init
ab9540_regulator_reg_init[AB9540_NUM_REGULATOR_REGISTERS] = {
	INIT_REGULATOR_REGISTER(AB9540_REGUREQUESTCTRL2,       0xfc, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUREQUESTCTRL3,       0xff, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUREQUESTCTRL4,       0x07, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUSYSCLKREQ1HPVALID1, 0xff, 0x17),
	INIT_REGULATOR_REGISTER(AB9540_REGUSYSCLKREQ1HPVALID2, 0x70, 0x40),
	INIT_REGULATOR_REGISTER(AB9540_REGUHWHPREQ1VALID1,     0xe8, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUHWHPREQ1VALID2,     0x07, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUHWHPREQ2VALID1,     0xe8, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUHWHPREQ2VALID2,     0x07, 0x04),
	INIT_REGULATOR_REGISTER(AB9540_REGUSWHPREQVALID1,      0xa0, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUSWHPREQVALID2,      0x1f, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUSYSCLKREQVALID1,    0xfe, 0x2a),
	INIT_REGULATOR_REGISTER(AB9540_REGUSYSCLKREQVALID2,    0xfe, 0x20),
	INIT_REGULATOR_REGISTER(AB9540_REGUVAUX4REQVALID,      0x0f, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUMISC1,              0xfe, 0x10),
	INIT_REGULATOR_REGISTER(AB9540_VAUDIOSUPPLY,           0x1e, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUCTRL1VAMIC,         0x03, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_VSMPS1REGU,             0x0f, 0x06),
	INIT_REGULATOR_REGISTER(AB9540_VSMPS2REGU,             0x0f, 0x06),
	INIT_REGULATOR_REGISTER(AB9540_VPLLVANAREGU,           0x0f, 0x02),
	INIT_REGULATOR_REGISTER(AB9540_EXTSUPPLYREGU,          0xff, 0x1a),
	INIT_REGULATOR_REGISTER(AB9540_VAUX12REGU,             0x0f, 0x05),
	INIT_REGULATOR_REGISTER(AB9540_VRF1VAUX3REGU,          0x0f, 0x08),
	INIT_REGULATOR_REGISTER(AB9540_VSMPS1SEL1,             0x3f, 0x28),
	INIT_REGULATOR_REGISTER(AB9540_VAUX1SEL,               0x0f, 0x0C),
	INIT_REGULATOR_REGISTER(AB9540_VAUX2SEL,               0x0f, 0x0d),
	INIT_REGULATOR_REGISTER(AB9540_VRF1VAUX3SEL,           0x07, 0x07),
	INIT_REGULATOR_REGISTER(AB9540_REGUCTRL2SPARE,         0x01, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_VAUX4REQCTRL,           0x03, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_VAUX4REGU,              0x03, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_VAUX4SEL,               0x0f, 0x08),
	INIT_REGULATOR_REGISTER(AB9540_REGUCTRLDISCH,          0xfc, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUCTRLDISCH2,         0x16, 0x00),
	INIT_REGULATOR_REGISTER(AB9540_REGUCTRLDISCH3,         0x01, 0x00),
};

struct regulator_init_data ab9540_regulators[AB9540_NUM_REGULATORS] = {
	
	[AB9540_LDO_AUX1] = {
		.constraints = {
			.name = "V-DISPLAY",
			.min_uV = 2800000,
			.max_uV = 3300000,
			.valid_ops_mask = REGULATOR_CHANGE_VOLTAGE |
					  REGULATOR_CHANGE_STATUS,
			.boot_on = 1, 
			.always_on = 1,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vaux1_consumers),
		.consumer_supplies = ab9540_vaux1_consumers,
	},
	
	[AB9540_LDO_AUX2] = {
		.constraints = {
			.name = "V-eMMC1",
			.min_uV = 1100000,
			.max_uV = 3300000,
			.valid_ops_mask = REGULATOR_CHANGE_VOLTAGE |
					  REGULATOR_CHANGE_STATUS |
					  REGULATOR_CHANGE_MODE,
			.valid_modes_mask = REGULATOR_MODE_NORMAL |
					    REGULATOR_MODE_IDLE,
			
			.always_on = 1,
			.boot_on = 1,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vaux2_consumers),
		.consumer_supplies = ab9540_vaux2_consumers,
	},
	
	[AB9540_LDO_AUX3] = {
		.constraints = {
			.name = "V-MMC-SD",
			.min_uV = 1100000,
			.max_uV = 3300000,
			.valid_ops_mask = REGULATOR_CHANGE_VOLTAGE |
					  REGULATOR_CHANGE_STATUS |
					  REGULATOR_CHANGE_MODE,
			.valid_modes_mask = REGULATOR_MODE_NORMAL |
					    REGULATOR_MODE_IDLE,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vaux3_consumers),
		.consumer_supplies = ab9540_vaux3_consumers,
	},
	
	[AB9540_LDO_AUX4] = {
		.constraints = {
			.name = "V-NFC-SE",
			.min_uV = 1100000,
			.max_uV = 3300000,
			.valid_ops_mask = REGULATOR_CHANGE_VOLTAGE |
					  REGULATOR_CHANGE_STATUS |
					  REGULATOR_CHANGE_MODE,
			.valid_modes_mask = REGULATOR_MODE_NORMAL |
					    REGULATOR_MODE_IDLE,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vaux4_consumers),
		.consumer_supplies = ab9540_vaux4_consumers,
	},
	
	[AB9540_LDO_TVOUT] = {
		.constraints = {
			.name = "V-TVOUT",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vtvout_consumers),
		.consumer_supplies = ab9540_vtvout_consumers,
	},
	
	[AB9540_LDO_AUDIO] = {
		.constraints = {
			.name = "V-AUD",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vaudio_consumers),
		.consumer_supplies = ab9540_vaudio_consumers,
	},
	
	[AB9540_LDO_ANAMIC1] = {
		.constraints = {
			.name = "V-AMIC1",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vamic1_consumers),
		.consumer_supplies = ab9540_vamic1_consumers,
	},
	
	[AB9540_LDO_ANAMIC2] = {
		.constraints = {
			.name = "V-AMIC2",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vamic2_consumers),
		.consumer_supplies = ab9540_vamic2_consumers,
	},
	
	[AB9540_LDO_DMIC] = {
		.constraints = {
			.name = "V-DMIC",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vdmic_consumers),
		.consumer_supplies = ab9540_vdmic_consumers,
	},
	
	[AB9540_LDO_INTCORE] = {
		.constraints = {
			.name = "V-INTCORE",
			.min_uV = 1250000,
			.max_uV = 1350000,
			.input_uV = 1800000,
			.valid_ops_mask = REGULATOR_CHANGE_VOLTAGE |
					  REGULATOR_CHANGE_STATUS |
					  REGULATOR_CHANGE_MODE |
					  REGULATOR_CHANGE_DRMS,
			.valid_modes_mask = REGULATOR_MODE_NORMAL |
					    REGULATOR_MODE_IDLE,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vintcore_consumers),
		.consumer_supplies = ab9540_vintcore_consumers,
	},
	
	[AB9540_LDO_ANA] = {
		.constraints = {
			.name = "V-CSI-DSI",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies = ARRAY_SIZE(ab9540_vana_consumers),
		.consumer_supplies = ab9540_vana_consumers,
	},
	
	[AB9540_SYSCLKREQ_2] = {
		.constraints = {
			.name = "V-SYSCLKREQ-2",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies =
			ARRAY_SIZE(ab9540_sysclkreq_2_consumers),
		.consumer_supplies = ab9540_sysclkreq_2_consumers,
	},
	
	[AB9540_SYSCLKREQ_4] = {
		.constraints = {
			.name = "V-SYSCLKREQ-4",
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
		},
		.num_consumer_supplies =
			ARRAY_SIZE(ab9540_sysclkreq_4_consumers),
		.consumer_supplies = ab9540_sysclkreq_4_consumers,
	},
};


static struct regulator_init_data ab9540_ext_regulators[] = {

	[AB8500_EXT_SUPPLY1] = {
		.constraints = {
			.name = "ab8500-ext-supply1",
			.min_uV = 4500000,
			.max_uV = 4500000,
			.initial_mode = REGULATOR_MODE_IDLE,
			.boot_on = 1,
			.always_on = 1,
		},
	},
	
	[AB8500_EXT_SUPPLY2] = {
		.constraints = {
			.name = "ab8500-ext-supply2",
		},
	},

	[AB8500_EXT_SUPPLY3] = {
		.constraints = {
			.name = "ab8500-ext-supply3",
			.min_uV = 3300000,
			.max_uV = 3300000,
			.valid_ops_mask = REGULATOR_CHANGE_STATUS,
			.boot_on = 1,
		},
	},
};

struct ab8500_regulator_platform_data ab9540_regulator_plat_data = {
	.reg_init               = ab9540_regulator_reg_init,
	.num_reg_init           = ARRAY_SIZE(ab9540_regulator_reg_init),
	.regulator              = ab9540_regulators,
	 .num_regulator          = ARRAY_SIZE(ab9540_regulators),
	.ext_regulator          = ab9540_ext_regulators,
	.num_ext_regulator      = ARRAY_SIZE(ab9540_ext_regulators),
};


