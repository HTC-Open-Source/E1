/*
 * Copyright (C) ST-Ericsson SA 2011
 *
 * MCDE display DSI driver for Sony ACX433AKM
 *
 *  for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <plat/pincfg.h>
#include <video/mcde_display.h>
#include <video/mcde_display_lg4573c_dsi.h>
#include <video/disp_log_prefix_overwrite.h>
#include <video/mcde_dss.h>
#include <plat/gpio-nomadik.h>

#define VID_MODE_REFRESH_RATE 60
#define DCS_CMD_SET_LED_CTRL		0x53
#define DCS_CMD_SET_BRI			0x51
#define DCS_CMD_SET_LED_CTRL_VALUE	0x24

#define DCS_CMD_DISP_OFF			0x28
#define DCS_CMD_SLEEP_IN			0x10
#define MAX_COMMAND_SIZE			54

static struct mcde_display_device *mcde_disp_dev;

enum {
	LG_4573C,
	SHARP_ORISE,
} lcm_vendor;

struct panel_init_value {
	u8 reg;
	int len;
	u8 vals[MAX_COMMAND_SIZE];
};


static struct panel_init_value lg_4573c_table[] = {
	{ 0x20, 0, { NULL } },
	{ 0x36, 1, { 0x00, 0xFF, 0xFF } },
	{ 0x3A, 1, { 0x70, 0xFF, 0xFF } },
	{ 0xB2, 2, { 0x20, 0xC8, 0xFF} },
	{ 0xB3, 1, { 0x00, 0xFF, 0xFF } },
	{ 0xB4, 1, { 0x04, 0xFF, 0xFF } },
	{ 0xB5, 3, { 0x20, 0x10, 0x10 } },
	{ 0xB6, 6, { 0x03, 0x0F, 0x02, 0x40, 0x10, 0xE8, 0xFF } },
	{ 0xC0, 2, { 0x01, 0x18, 0xFF } },
	{ 0xC1, 1, { 0x08, 0xFF, 0xFF } },
	{ 0xC2, 1, { 0x00, 0xFF, 0xFF } },
	{ 0xC3, 5, { 0x07, 0x05, 0x05, 0x05, 0x07, 0xFF, 0xFF } },
	{ 0xC4, 6, { 0x12, 0x24, 0x12, 0x12, 0x05, 0x4C, 0xFF } },
	{ 0xF9, 1, { 0x40, 0xFF, 0xFF } },
	{ 0xC6, 3, { 0x41, 0x63, 0x03 } },
	{ 0xD0, 9, { 0x30, 0x03, 0x60, 0x32, 0x1F, 0x00, 0x73, 0x25, 0x04, 0xFF, 0xFF } },
	{ 0xD1, 9, { 0x30, 0x03, 0x60, 0x32, 0x1F, 0x00, 0x73, 0x25, 0x04, 0xFF, 0xFF } },
	{ 0xD2, 9, { 0x30, 0x03, 0x60, 0x32, 0x1F, 0x00, 0x73, 0x25, 0x04, 0xFF, 0xFF } },
	{ 0xD3, 9, { 0x30, 0x03, 0x60, 0x32, 0x1F, 0x00, 0x73, 0x25, 0x04, 0xFF, 0xFF } },
	{ 0xD4, 9, { 0x03, 0x10, 0x73, 0x07, 0x00, 0x01, 0x50, 0x13, 0x02, 0xFF, 0xFF } },
	{ 0xD5, 9, { 0x03, 0x10, 0x73, 0x07, 0x00, 0x02, 0x50, 0x13, 0x02, 0xFF, 0xFF } },
	{ 0xC8, 2, { 0x11, 0x03, 0xFF } },
	{ 0x11, 0, { NULL } },   
	{ 0x29, 0, { NULL } },
};
u8 lg4573_disable_timeout[2]={0x03,0x00};


static struct panel_init_value sharp_panel_table[] = {
	{0x11, 0, {NULL}},							
	{0xff, 4, {0x80, 0x09, 0x01, 0x01}},		
	{0x00, 1, {0x80}},							
	{0xff, 2, {0x80, 0x09}},					
	{0x00, 1, {0x97}},							
	{0xce, 1, {0x26}},							
	{0x00, 1, {0x9a}},							
	{0xce, 1, {0x27}},							
	{0x00, 1, {0xc7}},							
	{0xcf, 1, {0x88}}, 							
	{0x00, 1, {0xb1}}, 							
	{0xc6, 1, {0x0a}}, 							
	{0x00, 1, {0x00}}, 							
	{0xE1, 18, {0x00, 0x0a, 0x11, 0x0f, 0x09, 0x11, 0x0d, 0x0b, 0x02, 0x06, 0x06, 0x03, 0x10, 0x14, 0x10, 0x06, 0x00, 0x00}},
	{0xE2, 18, {0x00, 0x0a, 0x11, 0x0f, 0x09, 0x11, 0x0d, 0x0b, 0x02, 0x06, 0x06, 0x03, 0x10, 0x14, 0x10, 0x06, 0x00, 0x00}},
	{0xEC, 33, {
		0x30, 0x53, 0x53, 0x55, 0x34, 0x33, 0x43, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44,
		0x44, 0x44, 0x34, 0x44, 0x34, 0x44, 0x43, 0x54, 0x44, 0x33, 0x43, 0x33, 0x44, 0x54, 0x55, 0x34, 0x44, 0x44}
	},
	{0xED, 33, {
		0x40, 0x44, 0x54, 0x55, 0x44, 0x33, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44,
		0x44, 0x44, 0x44, 0x44, 0x43, 0x44, 0x44, 0x44, 0x44, 0x34, 0x44, 0x44, 0x34, 0x55, 0x44, 0x44, 0x44, 0x44}
	},
	{0xEE, 33, {
		0x30, 0x53, 0x55, 0x54, 0x44, 0x33, 0x43, 0x44, 0x54, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44,
		0x44, 0x44, 0x44, 0x44, 0x43, 0x43, 0x44, 0x45, 0x43, 0x44, 0x44, 0x44, 0x43, 0x55, 0x44, 0x44, 0x34, 0x44}
	},

	{0x55, 1, {0x01}},							
	{0x29, 0, {NULL}},							
};

#if defined(CONFIG_MACH_DUMMY)
int htc_get_lcm_id(void){
	return lcm_vendor;
}
EXPORT_SYMBOL(htc_get_lcm_id);
#endif

static int lg4573c_turn_on_display(struct mcde_display_device *ddev)
{
	int ret = 0;
	int item, tbl_cnt;
	struct panel_init_value *table = NULL;

	if (cp2_get_board_revision() >= 1) {
		if (lcm_vendor == LG_4573C) {
			pr_info("Set LG_4573C LCM initial sequence\n");

			table = &lg_4573c_table[0];
			tbl_cnt = ARRAY_SIZE(lg_4573c_table);
		} else if (lcm_vendor == SHARP_ORISE) {
			pr_info("Set SHARP_ORISE LCM initial sequence\n");

			table = &sharp_panel_table[0];
			tbl_cnt = ARRAY_SIZE(sharp_panel_table);
		} else {
			pr_info("unknown panel vendor for initial table!\n");
			return -1;
		}

		if (table) {
			
			if(lcm_vendor == LG_4573C) {
				mcde_dsi_generic_write(ddev->chnl_state,&lg4573_disable_timeout[0],2);
				for (item = 0; item < tbl_cnt; item++, table++) {
					ret = mcde_dsi_dcs_write(ddev->chnl_state,
						table->reg,
						&table->vals[0],
						table->len);
					if(table->reg == 0x11)
						hr_msleep(100);
					if (ret) {
						pr_info("[DISP] initial table setting fail reg=%d", table->reg);
						break;
					}
				}
			} else if (lcm_vendor == SHARP_ORISE) {
				for (item = 0; item < tbl_cnt; item++, table++) {
					ret = mcde_dsi_dcs_write(ddev->chnl_state,
											table->reg,
											&table->vals[0],
											table->len);
					if(table->reg == 0x11)
						hr_msleep(120);
					if (ret) {
						pr_info("[DISP] initial table setting fail reg=%d", table->reg);
						break;
					}
				}
			}
		}
	}


	return ret;
}

static bool first_boot = true;
static int lg4573c_config(struct mcde_display_device *ddev)
{
	int ret;
	u8 wrbuf[4] = {0};
	
	static bool is_init = false;

	if (cp2_get_board_revision() >= 1) {

		
		
		wrbuf[0] = DCS_CMD_SET_LED_CTRL_VALUE; 
		mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_LED_CTRL, wrbuf, 1);

		
		if (!is_init){
			is_init = true;
			hr_msleep(100);
		}
		

		
		extern int board_mfg_mode(void);
		if( board_mfg_mode() == 2 ) 
			first_boot = true;
		

		if (first_boot){
			wrbuf[0] =  0xFF;
			mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_SET_BRI, wrbuf, 1);
			first_boot = false;
		} else {
			if (led_saved) {
				wrbuf[0] =  led_value;
				mcde_dsi_dcs_write(ddev->chnl_state,
					DCS_CMD_SET_BRI, wrbuf, 1);
				printk("[DISP] acx433akm_config: write back backlight %d\n", led_value);
			}
		}

		hr_msleep(10);
	} else {
		
		wrbuf[0] = 0x03;
		ret = mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_TWO_LANE, wrbuf, 1);
		if (ret)
			return ret;
		hr_msleep(10);

		
		wrbuf[0] = 0x00;
		wrbuf[1] = 0x00;
		wrbuf[2] = 0x02;
		wrbuf[3] = 0x1B;
		ret = mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_WIDTH, wrbuf, 4);
		if (ret)
			return ret;
		hr_msleep(50);

		
		wrbuf[0] = 0x00;
		wrbuf[1] = 0x00;
		wrbuf[2] = 0x03;
		wrbuf[3] = 0xBF;
		ret = mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_HEIGHT, wrbuf, 4);
		if (ret)
			return ret;
		hr_msleep(50);

		
		
		wrbuf[0] = 0x24; 
		mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_LED_CTRL, wrbuf, 1);

		wrbuf[0] = led_value;
		mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_BRI, wrbuf, 1);

		hr_msleep(10);

		
		u8 scanline[2];
		scanline[0] = 0x62;
		scanline[1] = 0x3;
		ret = mcde_dsi_dcs_write(ddev->chnl_state,
			DCS_CMD_SET_TEAR_SCANLINE, scanline, 2);
	}

	return 0;
}

static void print_vmode(struct mcde_video_mode *vmode)
{
        pr_info("resolution: %dx%d\n", vmode->xres, vmode->yres);
        pr_info("  pixclock: %d\n",    vmode->pixclock);
        pr_info("       hbp: %d\n",    vmode->hbp);
        pr_info("       hfp: %d\n",    vmode->hfp);
        pr_info("       hsw: %d\n",    vmode->hsw);
        pr_info("       vbp: %d\n",    vmode->vbp);
        pr_info("       vfp: %d\n",    vmode->vfp);
        pr_info("       vsw: %d\n",    vmode->vsw);
        pr_info("interlaced: %s\n", vmode->interlaced ? "true" : "false");
}

static int try_video_mode(
        struct mcde_display_device *ddev, struct mcde_video_mode *video_mode)
{
        int res = -EINVAL;
	u32 pclk;

	dev_dbg(&ddev->dev, "[DPI] %s, video res=%d, %d\n", __func__, video_mode->xres, video_mode->yres);

        if (ddev == NULL || video_mode == NULL) {
                dev_warn(&ddev->dev, "%s:ddev = NULL or video_mode = NULL\n",
                        __func__);
                return res;
        }

        video_mode->interlaced = false;
        video_mode->xres = 480;
        video_mode->yres = 800;

	
        video_mode->hbp = 36;
        video_mode->hfp = 36;
        video_mode->hsw = 4;
        video_mode->vbp = 14;
        video_mode->vfp = 14;
        video_mode->vsw = 3;

	pclk = 1000000000 / VID_MODE_REFRESH_RATE;
	pclk /= video_mode->xres + video_mode->hsw + video_mode->hbp +
								video_mode->hfp;
	pclk *= 1000;
	pclk /= video_mode->yres + video_mode->vsw + video_mode->vbp +
								video_mode->vfp;
	video_mode->pixclock = pclk;

        return 0;

}

static int set_video_mode(
        struct mcde_display_device *ddev, struct mcde_video_mode *video_mode)
{
        int res = -EINVAL;

        if (ddev == NULL || video_mode == NULL) {
                dev_warn(&ddev->dev, "%s:ddev = NULL or video_mode = NULL\n",
                        __func__);
                goto error;
        }

        ddev->video_mode = *video_mode;
        print_vmode(video_mode);

	res = mcde_chnl_set_video_mode(ddev->chnl_state, &ddev->video_mode);
	if (res < 0) {
		dev_warn(&ddev->dev, "%s:Failed to set video mode on channel\n",
			__func__);
		goto error;
	}

	
	ddev->update_flags |= UPDATE_FLAG_VIDEO_MODE;

error:
        return res;
}

static pin_cfg_t lcm_pins_suspend[] = {
	PIN_CFG(68, GPIO) | PIN_INPUT_PULLDOWN,
	PIN_CFG(157,GPIO) | PIN_OUTPUT_LOW,
	PIN_CFG(161,GPIO) | PIN_OUTPUT_LOW,
};

static pin_cfg_t lcm_pins_resume[] = {
	PIN_CFG(68, ALT_A) | PIN_OUTPUT_LOW,
	PIN_CFG(157,GPIO) | PIN_INPUT_NOPULL,
	PIN_CFG(161,GPIO) | PIN_INPUT_NOPULL,
};

static int lg4573c_platform_enable(struct mcde_display_device *dev)
{
	struct mcde_display_lg4573c_platform_data *pdata =
		dev->dev.platform_data;

	if (cp2_get_board_revision() >= 1) {
		if (lcm_vendor == LG_4573C){
			
			dev_dbg(&dev->dev, "%s: Power on & reset LG_4573C display\n",__func__);
			pr_info("%s (LG_4573C)\n", __func__);
			gpio_set_value(pdata->reset_gpio, 0);
			gpio_set_value(pdata->lcm_io_1v8, 1);
			gpio_set_value(pdata->lcm_3v, 1);
			hr_msleep(2);
			gpio_set_value(pdata->reset_gpio, 1);
			hr_msleep(20);
		} else if (lcm_vendor == SHARP_ORISE) {
			dev_dbg(&dev->dev, "%s: Power on & reset SHARP_ORISE display\n", __func__);
			pr_info("%s (SHARP_ORISE)\n", __func__);
			gpio_set_value(pdata->reset_gpio, 0);
			gpio_set_value(pdata->lcm_3v, 1);
			gpio_set_value(pdata->lcm_io_1v8, 1);
			hr_msleep(15);
			gpio_set_value(pdata->reset_gpio, 1);
			hr_msleep(1);
			gpio_set_value(pdata->reset_gpio, 0);
			hr_msleep(1);
			gpio_set_value(pdata->reset_gpio, 1);
			hr_msleep(25);
		} else {
			pr_info("%s unknown panel for platform enable!\n", __func__);
		}
	}

	nmk_config_pins(lcm_pins_resume, ARRAY_SIZE(lcm_pins_resume));

	return 0;

}

static int lg4573c_platform_disable(struct mcde_display_device *dev)
{
	u8 wrbuf[2]={0};
	struct mcde_display_lg4573c_platform_data *pdata =
		dev->dev.platform_data;

	if (cp2_get_board_revision() >= 1) {
		if (lcm_vendor == LG_4573C) {
			
			dev_dbg(&dev->dev, "%s: Power off LG 4573C display\n",__func__);

			gpio_set_value(pdata->reset_gpio, 0);
			hr_msleep(2);

			gpio_set_value(pdata->lcm_io_1v8, 0);
			gpio_set_value(pdata->lcm_3v, 0);
			hr_msleep(1);
		} else if (lcm_vendor == SHARP_ORISE) {
			dev_dbg(&dev->dev, "%s: Power off SHARP_ORISE display\n",__func__);

			gpio_set_value(pdata->reset_gpio, 0);
			hr_msleep(12);

			gpio_set_value(pdata->lcm_3v, 0);
			hr_msleep(1);

			gpio_set_value(pdata->lcm_io_1v8, 0);
			hr_msleep(1);
		} else {
			pr_info("%s unknown panel for patform disable!\n", __func__);
		}
	}

	nmk_config_pins(lcm_pins_suspend, ARRAY_SIZE(lcm_pins_suspend));

	return 0;
}

static int lg4573c_set_power_mode(struct mcde_display_device *ddev,
	enum mcde_display_power_mode power_mode)
{
	int ret;
	u8 wrbuf[2]={0};

	printk("[DISP] lg4573c_set_power_mode: %d->%d\n", ddev->power_mode, power_mode);
	
	if (ddev->power_mode == MCDE_DISPLAY_PM_OFF &&
		power_mode != MCDE_DISPLAY_PM_OFF) {
		if (ddev->platform_enable) {
			ret = ddev->platform_enable(ddev);
			if (ret)
				return ret;
		}
		ddev->power_mode = MCDE_DISPLAY_PM_STANDBY;
	}

	if (ddev->port->type == MCDE_PORTTYPE_DSI) {
		
		if (ddev->power_mode == MCDE_DISPLAY_PM_STANDBY &&
			power_mode == MCDE_DISPLAY_PM_ON) {

			dev_dbg(&ddev->dev, "%s: STANDBY -> ON\n", __func__);
			if (cp2_get_board_revision() >= 1) {
				u8 buf[4] = {0};
				int len = 1;

				lg4573c_turn_on_display(ddev);

				
				
				

				
				
				

				
				
				
				ddev->power_mode = MCDE_DISPLAY_PM_ON;
				ddev->update(ddev);
				lg4573c_config(ddev);
			} else {
				ret = mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_EXIT_SLEEP_MODE, NULL, 0);
				if (!ret)
					dev_dbg(&ddev->dev, "%s: mcde_dsi_dcs_write DCS_CMD_EXIT_SLEEP_MODE success!\n", __func__);

				hr_msleep(100);
				lg4573c_turn_on_display(ddev);
				lg4573c_config(ddev);

				ret = mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_SET_DISPLAY_ON, NULL, 0);
				if (ret)
					return ret;

				ddev->power_mode = MCDE_DISPLAY_PM_ON;
				ddev->update(ddev);
			}
			printk(KERN_INFO "[DISP]panel on\n");
		}
		
		else if (ddev->power_mode == MCDE_DISPLAY_PM_ON &&
			power_mode <= MCDE_DISPLAY_PM_STANDBY) {
			if (cp2_get_board_revision() >= 1) {
				u8 val[4] = {0};
				val[0] = 0x00;

				ret = mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_SET_LED_CTRL, val, 1);
				if (ret)
					return ret;
				hr_msleep(1);

				
				if (lcm_vendor == LG_4573C) {
					wrbuf[0] = 0x00;
					mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_DISP_OFF, wrbuf, 1);
					hr_msleep(25);
					mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_SLEEP_IN, wrbuf, 1);
					hr_msleep(1);
				} else if (lcm_vendor == SHARP_ORISE) {
					wrbuf[0] = 0x00;
					mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_DISP_OFF, wrbuf, 1);
					mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_SLEEP_IN, wrbuf, 1);
					hr_msleep(110);
				} else {
					pr_info("%s unknown panel from ON to STANDBY!\n", __func__);
				}

				mcde_chnl_disable(ddev->chnl_state);
				hr_msleep(1);
			} else {
				ret = mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_SET_DISPLAY_OFF, NULL, 0);
				if (ret)
					return ret;

				ret = mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_ENTER_SLEEP_MODE, NULL, 0);
				if (ret)
					return ret;
			}

			ddev->power_mode = MCDE_DISPLAY_PM_STANDBY;
		}
	} else if (ddev->port->type == MCDE_PORTTYPE_DPI)
		ddev->power_mode = power_mode;
	else if (ddev->power_mode != power_mode)
		return -EINVAL;

	
	if (ddev->power_mode == MCDE_DISPLAY_PM_STANDBY &&
		power_mode == MCDE_DISPLAY_PM_OFF) {
		if (ddev->platform_disable) {
			ret = ddev->platform_disable(ddev);
			if (ret)
				return ret;
		}
		ddev->power_mode = MCDE_DISPLAY_PM_OFF;
		printk(KERN_INFO "[DISP]panel off\n");
	}

	mcde_chnl_set_power_mode(ddev->chnl_state, ddev->power_mode);

	return ret;
}
static int lg4573c_turn_on(struct mcde_display_device *ddev)
{
	mcde_dss_enable_display(ddev);
	ddev->update(ddev);
	return 0;
}
static int lg4573c_turn_off(struct mcde_display_device *ddev)
{
	mcde_dss_disable_display(ddev);
	return 0;
}

static int nt35512_update(struct mcde_display_device *ddev, bool tripple_buffer)
{
        int ret = 0;

        if (ddev->power_mode != MCDE_DISPLAY_PM_ON && ddev->set_power_mode) {
                
                if (onchg_enabled_2) hr_msleep(500);
                ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_ON);
                if (ret < 0) {
                        dev_warn(&ddev->dev,"%s:Failed to set power mode to on\n",__func__);
                        return ret;
                }
        }

        ret = mcde_chnl_update(ddev->chnl_state);

        if (ret < 0) {
                dev_warn(&ddev->dev, "%s:Failed to update channel\n", __func__);
                return ret;
        }

        dev_vdbg(&ddev->dev, "Overlay updated, chnl=%d\n", ddev->chnl_id);

        return 0;
}

static int __devinit lg4573c_probe(struct mcde_display_device *dev)
{
	int ret = 0;
	int lcm_id0, lcm_id1;

	struct mcde_display_lg4573c_platform_data *pdata =
		dev->dev.platform_data;


	if (pdata == NULL) {
		dev_err(&dev->dev, "%s:Platform data missing\n", __func__);
		return -EINVAL;
	}

	if (dev->port->type != MCDE_PORTTYPE_DSI) {
		dev_err(&dev->dev,
			"%s:Invalid port type %d\n",
			__func__, dev->port->type);
		return -EINVAL;
	}

	mcde_disp_dev = dev;

	if (gpio_request(pdata->reset_gpio, dev->name))
		dev_err(&dev->dev, "%s:Failed to request gpio %d\n",
			__func__, pdata->reset_gpio);

	if (gpio_request(pdata->lcm_3v, dev->name))
		dev_err(&dev->dev, "%s:Failed to request gpio %d\n",
			__func__, pdata->lcm_3v);

	if (gpio_request(pdata->lcm_id0_im1, dev->name))
		dev_err(&dev->dev, "%s:Failed to request gpio %d\n",
			__func__, pdata->lcm_id0_im1);

	if (gpio_request(pdata->lcm_id1_im1, dev->name))
		dev_err(&dev->dev, "%s:Failed to request gpio %d\n",
			__func__, pdata->lcm_id1_im1);

	if (gpio_request(pdata->lcm_io_1v8, dev->name))
		dev_err(&dev->dev, "%s:Failed to request gpio %d\n",
			__func__, pdata->lcm_io_1v8);

	if (cp2_get_board_revision() >= 1) {
		gpio_set_value(pdata->reset_gpio, 0);
		gpio_set_value(pdata->lcm_io_1v8, 1);
		gpio_set_value(pdata->lcm_3v, 1);
		hr_msleep(2);
		gpio_set_value(pdata->reset_gpio, 1);
		hr_msleep(20);

		gpio_direction_input(pdata->lcm_id0_im1);
		gpio_direction_input(pdata->lcm_id1_im1);
		lcm_id0 = gpio_get_value(pdata->lcm_id0_im1);
		lcm_id1 = gpio_get_value(pdata->lcm_id1_im1);

		gpio_set_value(pdata->reset_gpio, 0);
		gpio_set_value(pdata->lcm_io_1v8, 0);
		gpio_set_value(pdata->lcm_3v, 0);

		if ((lcm_id0 == 0) && (lcm_id1 == 0))
		{
			lcm_vendor = LG_4573C;
			pr_info("%s (LG_4573C)\n", __func__);
		} else if ((lcm_id0 == 0) && (lcm_id1 == 1))
		{
			lcm_vendor = SHARP_ORISE;
			pr_info("%s (SHARP_ORISE)\n", __func__);
		}
		else {
			pr_info("%s unknown panel vendor for probe!\n", __func__);
		}
	}

	
	gpio_direction_output(pdata->lcm_id0_im1, 0);
	gpio_set_value(pdata->lcm_id0_im1, 0);
	gpio_direction_output(pdata->lcm_id1_im1, 0);
	gpio_set_value(pdata->lcm_id1_im1, 0);

	if (cp2_get_board_revision() >= 1) {
		dev->power_mode = MCDE_DISPLAY_PM_OFF;
	} else {
		
		dev->power_mode = MCDE_DISPLAY_PM_STANDBY;
	}


	dev->platform_enable = lg4573c_platform_enable;
	dev->platform_disable = lg4573c_platform_disable;
	dev->set_power_mode = lg4573c_set_power_mode;

	if (cp2_get_board_revision() >= 1) {
		dev->try_video_mode = try_video_mode,
		dev->set_video_mode = set_video_mode,
		dev->update = nt35512_update;
	}

	if (cp2_get_board_revision() >= 1) {
		if (lcm_vendor == LG_4573C)
			pr_info("LG_4573C display panel probed\n");
		else if (lcm_vendor == SHARP_ORISE)
			pr_info("SHARP_ORISE display panel probed\n");
		else
			pr_info("No valid type display probed\n");
	}

	goto out;

out:
	return ret;
}

static int __devexit lg4573c_remove(struct mcde_display_device *dev)
{
	struct mcde_display_lg4573c_platform_data *pdata =
		dev->dev.platform_data;

	dev->set_power_mode(dev, MCDE_DISPLAY_PM_OFF);

	

	
	gpio_direction_input(pdata->lcm_io_1v8);
	gpio_free(pdata->lcm_io_1v8);

	
	gpio_direction_input(pdata->lcm_3v);
	gpio_free(pdata->lcm_3v);

	
	gpio_direction_input(pdata->reset_gpio);
	gpio_free(pdata->reset_gpio);

	
	gpio_direction_input(pdata->lcm_id1_im1);
	gpio_free(pdata->lcm_id1_im1);

	
	gpio_direction_input(pdata->lcm_id0_im1);
	gpio_free(pdata->lcm_id0_im1);
	return 0;
}

#if !defined(CONFIG_HAS_EARLYSUSPEND) && defined(CONFIG_PM)
static int lg4573c_resume(struct mcde_display_device *ddev)
{
	int ret;

	
	ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_STANDBY);
	if (ret < 0)
		dev_warn(&ddev->dev, "%s:Failed to resume display\n"
			, __func__);

	if (cp2_get_board_revision() < 1) {
		ddev->set_synchronized_update(ddev,
					ddev->get_synchronized_update(ddev));
	}

	ddev->update(ddev);
	return ret;
}

static int lg4573c_suspend(struct mcde_display_device *ddev, pm_message_t state)
{
	int ret;

	
	ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_OFF);
	if (ret < 0)
		dev_warn(&ddev->dev, "%s:Failed to suspend display\n"
			, __func__);
	return ret;
}
#endif

static struct mcde_display_driver lg4573c_driver = {
	.probe	= lg4573c_probe,
	.remove = lg4573c_remove,
#if !defined(CONFIG_HAS_EARLYSUSPEND) && defined(CONFIG_PM)
	.suspend = lg4573c_suspend,
	.resume = lg4573c_resume,
#else
	.suspend = NULL,
	.resume = NULL,
#endif
	.driver = {
		.name	= "mcde_disp_lg4573c",
	},
};

static int __init mcde_display_lg4573c_init(void)
{
	pr_info("%s\n", __func__);

	return mcde_display_driver_register(&lg4573c_driver);
}
module_init(mcde_display_lg4573c_init);

static void __exit mcde_display_lg4573c_exit(void)
{
	pr_info("%s\n", __func__);

	mcde_display_driver_unregister(&lg4573c_driver);
}
module_exit(mcde_display_lg4573c_exit);

MODULE_AUTHOR("Snaku Lee<Snaku_Lee@htc.com>");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ST-Ericsson MCDE DSI LG4573C display driver");

