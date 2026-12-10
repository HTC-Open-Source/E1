/*
 * Copyright (C) ST-Ericsson SA 2011
 *
 * MCDE display DSI driver for AUO NT35512
 *
 *  for HTC
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <plat/pincfg.h>
#include <video/mcde_display.h>
#include <video/mcde_display-auo_nt35512_dsi.h>
#include <video/disp_log_prefix_overwrite.h>
#include <video/mcde_dss.h>
#include <plat/gpio-nomadik.h>

static struct mcde_display_device *mcde_disp_dev;

/*
 * Panel initial table
 */
struct panel_init_value {
	u8 reg;
	int len;
	u8 vals[MCDE_MAX_DCS_WRITE];
};

struct panel_init_value_u16 {
	u16 reg;
	int len;
	u8 vals[MCDE_MAX_DCS_WRITE];
};

static struct panel_init_value lg_nt35510_table[] = {
        { 0xF0, 5, { 0x55, 0xAA, 0x52, 0x08, 0x01 } },
        { 0xB0, 3, { 0x07, 0x07, 0x07 } },
        { 0xB6, 3, { 0x34, 0x34, 0x34 } },
        { 0xB1, 3, { 0x07, 0x07, 0x07 } },
        { 0xB7, 3, { 0x24, 0x24, 0x24 } },
        { 0xB2, 3, { 0x00, 0x00, 0x00 } },
        { 0xB8, 3, { 0x24, 0x24, 0x24 } },
        { 0xB3, 3, { 0x08, 0x08, 0x08 } },
        { 0xB4, 3, { 0x28, 0x28, 0x28 } },
        { 0xB9, 3, { 0x24, 0x24, 0x24 } },
        { 0xBF, 1, { 0x01 } },
        { 0xB5, 3, { 0x08, 0x08, 0x08 } },
        { 0xBA, 3, { 0x14, 0x14, 0x14 } },
        { 0xBC, 3, { 0x00, 0xC7, 0x00 } },
        { 0xBD, 3, { 0x00, 0xC7, 0x00 } },
        { 0xBE, 1, { 0x69 } },
        { 0x11, 0, { NULL } },
        { 0xF0, 5, { 0x55, 0xAA, 0x52, 0x08, 0x00 } },
        { 0xB1, 2, { 0xC8, 0x00 } },
        { 0xB5, 1, { 0x50 } },
        { 0xB6, 1, { 0x05 } },
        { 0xB7, 2, { 0x77, 0x77 } },
        { 0xB8, 4, { 0x01, 0x07, 0x07, 0x07 } },
        { 0xB9, 2, { 0x00, 0x40 } },
        { 0xBA, 1, { 0x05 } },
        { 0xBC, 3, { 0x00, 0x00, 0x00 } },
        { 0xBD, 5, { 0x01, 0x8C, 0x1C, 0x1C, 0x00 } },
        { 0xBE, 5, { 0x01, 0x8C, 0x1C, 0x1C, 0x00 } },
        { 0xBF, 5, { 0x01, 0x8C, 0x1C, 0x1C, 0x00 } },
        { 0xC9, 5, { 0xC2, 0x20, 0x20, 0x20, 0x20 } },
        { 0x36, 1, { 0x00 } },
        { 0x2A, 4, { 0x00, 0x00, 0x01, 0xDF } },
        { 0x2B, 4, { 0x00, 0x00, 0x03, 0x1F } },
        { 0x35, 1, { 0x00 } },
        { 0x51, 1, { 0xFF } },
        { 0x53, 1, { 0x2C } },
        { 0x2C, 0, { NULL } },
        { 0x13, 0, { NULL } },
        { 0x29, 0, { NULL } },
};

static struct panel_init_value auo_nt35512_table[] = {
	{ 0xF0, 5, { 0x55, 0xAA, 0x52, 0x08, 0x01 } },
	{ 0xB0, 1, { 0x12 } },
	{ 0xB1, 1, { 0x12 } },
	{ 0xB2, 1, { 0x00 } },
	{ 0xB3, 1, { 0x07 } },
	{ 0xB6, 1, { 0x14 } },
	{ 0xB7, 1, { 0x15 } },
	{ 0xB8, 1, { 0x24 } },
	{ 0xB9, 1, { 0x24 } },
	{ 0xBA, 1, { 0x14 } },
	{ 0xBF, 1, { 0x01 } },
	{ 0xC3, 1, { 0x06 } },
	{ 0xC2, 1, { 0x00 } },
	{ 0xC0, 2, { 0x00, 0x00 } },
	{ 0xBC, 3, { 0x00, 0x80, 0x00 } },
	{ 0xBD, 3, { 0x00, 0x80, 0x00 } },
	{ 0xF0, 5, { 0x55, 0xAA, 0x52, 0x08, 0x00 } },
	{ 0xB6, 1, { 0x03 } },
	{ 0xB7, 2, { 0x70, 0x70 } },
	{ 0xB8, 4, { 0x01, 0x06, 0x06, 0x06 } },
	{ 0xBC, 1, { 0x00 } },
	{ 0xB0, 5, { 0x00, 0x0A, 0x0E, 0x09, 0x04 } },
	{ 0xB1, 3, { 0x60, 0x00, 0x01 } },
	{ 0xB4, 1, { 0x10 } },
	{ 0xFF, 4, { 0xAA, 0x55, 0xA5, 0x80 } },
	{ 0xF7,15, { 0x63, 0x40, 0x00, 0x00, 0x00, 0x01, 0xC4, 0xA2, 0x00, 0x02, 0x64, 0x54, 0x48, 0x00, 0xD0 } },//should remove at cut 2
	//for optical CABC
	{ 0xE3,10, { 0xFF, 0xF7, 0xEF, 0xE7, 0xDF, 0xD7, 0xCF, 0xC7, 0xBF, 0xB7 } },
	//for optical vivid color
	{ 0xB4, 1, { 0x10 } },
	{ 0xFF, 4, { 0xAA, 0x55, 0xA5, 0x00 } },
};

static struct panel_init_value auo_nt35512_gamma[] = {
	/* Gamut R P */
	{ 0xD1,52, { 0x00, 0x78, 0x00, 0x7B, 0x00, 0x87, 0x00, 0x92, 0x00, 0x9C, 0x00, 0xAE, 0x00, 0xC0, 0x00, 0xE0, \
		     0x00, 0xFC, 0x01, 0x2F, 0x01, 0x5C, 0x01, 0xA7, 0x01, 0xE8, 0x01, 0xEB, 0x02, 0x2B, 0x02, 0x71, \
		     0x02, 0x9C, 0x02, 0xDA, 0x02, 0xFC, 0x03, 0x2C, 0x03, 0x4D, 0x03, 0x6E, 0x03, 0x91, 0x03, 0xB6, \
		     0x03, 0xBF, 0x03, 0xF9 } },
	/* Gamut G P */
	{ 0xD2,52, { 0x00, 0xA0, 0x00, 0xA3, 0x00, 0xAD, 0x00, 0xB6, 0x00, 0xBE, 0x00, 0xCF, 0x00, 0xDE, 0x00, 0xFA, \
		     0x01, 0x14, 0x01, 0x44, 0x01, 0x6D, 0x01, 0xB4, 0x01, 0xF4, 0x01, 0xF5, 0x02, 0x33, 0x02, 0x76, \
		     0x02, 0xA1, 0x02, 0xDD, 0x02, 0xFE, 0x03, 0x2E, 0x03, 0x4D, 0x03, 0x6F, 0x03, 0x87, 0x03, 0xAA, \
		     0x03, 0xC0, 0x03, 0xF9 } },
	/* Gamut B P */
	{ 0xD3,52, { 0x00, 0x00, 0x00, 0x09, 0x00, 0x1D, 0x00, 0x2F, 0x00, 0x40, 0x00, 0x5C, 0x00, 0x75, 0x00, 0xA2, \
		     0x00, 0xC9, 0x01, 0x08, 0x01, 0x3E, 0x01, 0x95, 0x01, 0xDD, 0x01, 0xE3, 0x02, 0x23, 0x02, 0x6C, \
		     0x02, 0x98, 0x02, 0xD4, 0x02, 0xF5, 0x03, 0x2A, 0x03, 0x45, 0x03, 0x65, 0x03, 0x96, 0x03, 0xAD, \
		     0x03, 0xF9, 0x03, 0xF9 } },
	/* Gamut R N */
	{ 0xD4,52, { 0x00, 0x78, 0x00, 0x7B, 0x00, 0x87, 0x00, 0x92, 0x00, 0x9C, 0x00, 0xAE, 0x00, 0xC0, 0x00, 0xE0, \
		     0x00, 0xFC, 0x01, 0x2F, 0x01, 0x5C, 0x01, 0xA7, 0x01, 0xE8, 0x01, 0xEB, 0x02, 0x2B, 0x02, 0x71, \
		     0x02, 0x9C, 0x02, 0xDA, 0x02, 0xFC, 0x03, 0x2C, 0x03, 0x4D, 0x03, 0x6E, 0x03, 0x91, 0x03, 0xB6, \
		     0x03, 0xBF, 0x03, 0xF9 } },
	/* Gamut G N */
	{ 0xD5,52, { 0x00, 0xA0, 0x00, 0xA3, 0x00, 0xAD, 0x00, 0xB6, 0x00, 0xBE, 0x00, 0xCF, 0x00, 0xDE, 0x00, 0xFA, \
		     0x01, 0x14, 0x01, 0x44, 0x01, 0x6D, 0x01, 0xB4, 0x01, 0xF4, 0x01, 0xF5, 0x02, 0x33, 0x02, 0x76, \
		     0x02, 0xA1, 0x02, 0xDD, 0x02, 0xFE, 0x03, 0x2E, 0x03, 0x4D, 0x03, 0x6F, 0x03, 0x87, 0x03, 0xAA, \
		     0x03, 0xC0, 0x03, 0xF9 } },
	/* Gamut B N */
	{ 0xD6,52, { 0x00, 0x00, 0x00, 0x09, 0x00, 0x1D, 0x00, 0x2F, 0x00, 0x40, 0x00, 0x5C, 0x00, 0x75, 0x00, 0xA2, \
		     0x00, 0xC9, 0x01, 0x08, 0x01, 0x3E, 0x01, 0x95, 0x01, 0xDD, 0x01, 0xE3, 0x02, 0x23, 0x02, 0x6C, \
		     0x02, 0x98, 0x02, 0xD4, 0x02, 0xF5, 0x03, 0x2A, 0x03, 0x45, 0x03, 0x65, 0x03, 0x96, 0x03, 0xAD, \
		     0x03, 0xF9, 0x03, 0xF9 } },
};

static int nt35512_turn_on_display(struct mcde_display_device *ddev)
{
	int ret = 0;
	int item, tbl_cnt;
	struct panel_init_value *table = NULL;

	pr_info("Set AUO LCM initial sequence\n");

	table = &auo_nt35512_table[0];
	tbl_cnt = ARRAY_SIZE(auo_nt35512_table);

	if (table) {
		for (item = 0; item < tbl_cnt; item++, table++) {
			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				table->reg,
				&table->vals[0],
				table->len);
			if (ret) {
				pr_info("[DISP] gamma table setting fail reg=%d", table->reg);
				break;
			}
		}
	}

	mdelay(10);

	/* ret = mcde_dsi_dcs_write(ddev->chnl_state, 0xfd, NULL, 0);
	if (!ret)
		dev_dbg(&ddev->dev, "%s: MIPI mode: turn on peripheral\n", __func__);
	*/

	ret = mcde_dsi_dcs_write(ddev->chnl_state, DCS_CMD_EXIT_SLEEP_MODE, NULL, 0);
	if (!ret)
		dev_dbg(&ddev->dev, "%s: mcde_dsi_dcs_write DCS_CMD_EXIT_SLEEP_MODE success!\n", __func__);

	mdelay(120);

	return ret;
}

static int nt35512_config(struct mcde_display_device *ddev)
{
	int ret;
	u8 wrbuf[4] = {0};
	#if 0
	/* set_twolane */
	wrbuf[0] = 0x03;
	ret = mcde_dsi_dcs_write(ddev->chnl_state,
		DCS_CMD_SET_TWO_LANE, wrbuf, 1);
	if (ret)
		return ret;
	mdelay(10);

	/* set_width 540 - 1 */
	wrbuf[0] = 0x00;
	wrbuf[1] = 0x00;
	wrbuf[2] = 0x02;
	wrbuf[3] = 0x1B;
	ret = mcde_dsi_dcs_write(ddev->chnl_state,
		DCS_CMD_SET_WIDTH, wrbuf, 4);
	if (ret)
		return ret;
	mdelay(50);

	/* set_height 960- 1 */
	wrbuf[0] = 0x00;
	wrbuf[1] = 0x00;
	wrbuf[2] = 0x03;
	wrbuf[3] = 0xBF;
	ret = mcde_dsi_dcs_write(ddev->chnl_state,
		DCS_CMD_SET_HEIGHT, wrbuf, 4);
	if (ret)
		return ret;
	mdelay(50);
	#endif
	/* Backlight enable */
	//for optical CABC
	#if 1
	wrbuf[0] = 0x02;
	mcde_dsi_dcs_write(ddev->chnl_state,
	0x55, wrbuf, 1);

	wrbuf[0] = 0x06;
	mcde_dsi_dcs_write(ddev->chnl_state,
	0x5E, wrbuf, 1);

	wrbuf[0] = 0x2C;
	mcde_dsi_dcs_write(ddev->chnl_state,
	DCS_CMD_SET_LED_CTRL, wrbuf, 1);

	wrbuf[0] = 0xFF;
	mcde_dsi_dcs_write(ddev->chnl_state,
	DCS_CMD_SET_BRI, wrbuf, 1);
	#else
	wrbuf[0] = 0x2C;
	mcde_dsi_dcs_write(ddev->chnl_state,
	DCS_CMD_SET_LED_CTRL, wrbuf, 1);

	wrbuf[0] = 0xFF;
	mcde_dsi_dcs_write(ddev->chnl_state,
	DCS_CMD_SET_BRI, wrbuf, 1);
	#endif

	mdelay(10);
	#if 0
	/* set scanline 866 (0x362) */
	u8 scanline[2];
	scanline[0] = 0x62;
	scanline[1] = 0x3;
	ret = mcde_dsi_dcs_write(ddev->chnl_state,
		DCS_CMD_SET_TEAR_SCANLINE, scanline, 2);
	#endif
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

        pr_info("[DPI] %s, video res=%d,%d\n", __func__, video_mode->xres, video_mode->yres);

        if (ddev == NULL || video_mode == NULL) {
                dev_warn(&ddev->dev, "%s:ddev = NULL or video_mode = NULL\n",
                        __func__);
                return res;
        }

        video_mode->interlaced = false;
        video_mode->xres = 480;
        video_mode->yres = 800;

        video_mode->hbp = 60;
        video_mode->hfp = 60;
        video_mode->hsw = 4;
        video_mode->vbp = 30;
        video_mode->vfp = 30;
        video_mode->vsw = 3;
        video_mode->pixclock =  1000000 /
        ((video_mode->xres + video_mode->hbp + video_mode->hfp + video_mode->hsw) *
        (video_mode->yres + video_mode->vbp + video_mode->vfp + video_mode->vsw) *
       24 * 60 / (2 * 1000000));

        if(ddev->port->phy.dsi.vid_mode == BURST_MODE_WITH_SYNC_PULSE || ddev->port->phy.dsi.vid_mode == BURST_MODE_WITH_SYNC_EVENT)
                video_mode->pixclock = video_mode->pixclock + (video_mode->pixclock / 10);

        /*memcpy(&ddev->video_mode, video_mode,
                sizeof(struct mcde_video_mode));

        ddev->port->phy.dsi.vid_mode = NON_BURST_MODE_WITH_SYNC_EVENT;
        ddev->port->phy.dsi.vid_wakeup_time = 48;
        ddev->port->update_auto_trig = true;
                                        //TODO: Move UI to mcde_hw.c when clk_get_rate(dsi) is done 
        ddev->port->phy.dsi.ui = 12;*/

        print_vmode(video_mode);

        return 0;

}

static int set_video_mode(
        struct mcde_display_device *ddev, struct mcde_video_mode *video_mode)
{
        int res = -EINVAL;

        pr_info("Hank: %s\n", __func__);
        if (ddev == NULL || video_mode == NULL) {
                dev_warn(&ddev->dev, "%s:ddev = NULL or video_mode = NULL\n",
                        __func__);
                goto out;
        }

        ddev->video_mode = *video_mode;
        print_vmode(video_mode);

        //ddev->port->phy.dsi.vid_wakeup_time = 48;
        //ddev->port->update_auto_trig = true;
                                        /* TODO: Move UI to mcde_hw.c when clk_get_rate(dsi) is done */
        ddev->port->phy.dsi.ui = 12;
        ddev->native_x_res = video_mode->xres;
        ddev->native_y_res = video_mode->yres;
        res = 0;

        res = mcde_chnl_set_video_mode(ddev->chnl_state, &ddev->video_mode);
        if (res < 0) {
                dev_warn(&ddev->dev, "%s:Failed to set video mode on channel\n",
                        __func__);

                goto error;
        }
        /* notify mcde display driver about updated video mode */
        ddev->update_flags |= UPDATE_FLAG_VIDEO_MODE;

        return res;
out:
error:
        return res;
}

static pin_cfg_t fit_u_lcm_pins_suspend[] = {
        PIN_CFG(68, GPIO) | PIN_INPUT_PULLDOWN,
        PIN_CFG(157,GPIO) | PIN_OUTPUT_LOW,
        PIN_CFG(161,GPIO) | PIN_OUTPUT_LOW,
};

static pin_cfg_t fit_u_lcm_pins_resume[] = {
	PIN_CFG(68, ALT_A) | PIN_OUTPUT_LOW,
        PIN_CFG(157,GPIO) | PIN_INPUT_NOPULL,
        PIN_CFG(161,GPIO) | PIN_INPUT_NOPULL,
};

static int nt35512_platform_enable(struct mcde_display_device *dev)
{
	struct mcde_display_nt35512_platform_data *pdata =
		dev->dev.platform_data;

	dev_dbg(&dev->dev, "%s: Power on & reset AUO NT35512 display\n",
		__func__);

	/* cp2 evm */
	pr_info("%s (AUO_NT35512)\n", __func__);

	gpio_set_value(pdata->reset_gpio, 0);
	gpio_set_value(pdata->lcm_io_1v8, 1);
	gpio_set_value(pdata->lcm_3v, 1);
	mdelay(40);
	gpio_set_value(pdata->reset_gpio, 0);
	mdelay(1);
	gpio_set_value(pdata->reset_gpio, 1);
	mdelay(120);

	mcde_dsi_dcs_write(dev->chnl_state, DCS_CMD_EXIT_SLEEP_MODE, NULL, 0);

	nmk_config_pins(fit_u_lcm_pins_resume, ARRAY_SIZE(fit_u_lcm_pins_resume));

	return 0;

}

static int nt35512_platform_disable(struct mcde_display_device *dev)
{
	struct mcde_display_nt35512_platform_data *pdata =
		dev->dev.platform_data;

	dev_dbg(&dev->dev, "%s: Power off AUO NT35512 display\n",
		__func__);

	gpio_set_value(pdata->reset_gpio, 0);
	mdelay(1);

	gpio_set_value(pdata->lcm_3v, 0);
	mdelay(1);

	gpio_set_value(pdata->lcm_io_1v8, 0);
	mdelay(1);

	nmk_config_pins(fit_u_lcm_pins_suspend, ARRAY_SIZE(fit_u_lcm_pins_suspend));

	return 0;
}

/* We need to also enable back light and set resolution when enabling power */
static int nt35512_set_power_mode(struct mcde_display_device *ddev,
	enum mcde_display_power_mode power_mode)
{
	int ret;

	/* OFF -> STANDBY */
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
		/* STANDBY -> ON */
		if (ddev->power_mode == MCDE_DISPLAY_PM_STANDBY &&
			power_mode == MCDE_DISPLAY_PM_ON) {

			dev_dbg(&ddev->dev, "%s: STANDBY -> ON\n", __func__);

			nt35512_turn_on_display(ddev);
			nt35512_config(ddev);

			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_SET_DISPLAY_ON, NULL, 0);
			if (ret)
				return ret;
			mdelay(100);

			u8 buf[4] = {0};
			int len = 1;
                        ret = mcde_dsi_dcs_read(ddev->chnl_state,
                                0x0a, buf, &len);
			printk("[DISP] Display power mode = 0x%x\n", buf[0]);

			buf[0] = 0x00;
                        ret = mcde_dsi_dcs_read(ddev->chnl_state,
                                0x0c, buf, &len);
                        printk("[DISP] Display pixel format = 0x%x\n", buf[0]);

			buf[0] = 0x00;
                        ret = mcde_dsi_dcs_read(ddev->chnl_state,
                                0x0d, buf, &len);
                        printk("[DISP] Display image mode = 0x%x\n", buf[0]);

	
			ddev->power_mode = MCDE_DISPLAY_PM_ON;
			ddev->update(ddev, false);
			printk(KERN_INFO "[DISP]panel on\n");
		}
		/* ON -> STANDBY */
		else if (ddev->power_mode == MCDE_DISPLAY_PM_ON &&
			power_mode <= MCDE_DISPLAY_PM_STANDBY) {

			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_SET_DISPLAY_OFF, NULL, 0);
			if (ret)
				return ret;

			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_ENTER_SLEEP_MODE, NULL, 0);
			if (ret)
				return ret;

			mdelay(120);

			ddev->power_mode = MCDE_DISPLAY_PM_STANDBY;
		}
	} else if (ddev->port->type == MCDE_PORTTYPE_DPI)
		ddev->power_mode = power_mode;
	else if (ddev->power_mode != power_mode)
		return -EINVAL;

	/* SLEEP -> OFF */
	if (ddev->power_mode == MCDE_DISPLAY_PM_STANDBY &&
		power_mode == MCDE_DISPLAY_PM_OFF) {
		//mcde_dsi_dcs_write(ddev->chnl_state, 0xfe, NULL, 0);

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
static int nt35512_turn_on(struct mcde_display_device *ddev)
{
	printk("[Chris] nt35512_turn_on()\n");
	mcde_dss_enable_display(ddev);
	ddev->update(ddev, false);
	return 0;
}
static int nt35512_turn_off(struct mcde_display_device *ddev)
{
	printk("[Chris] nt35512_turn_off()\n");
	mcde_dss_disable_display(ddev);
	return 0;
}

static int nt35512_update(struct mcde_display_device *ddev, bool tripple_buffer)
{
        int ret = 0;

        if (ddev->power_mode != MCDE_DISPLAY_PM_ON && ddev->set_power_mode) {
                ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_ON);
                if (ret < 0) {
                        dev_warn(&ddev->dev,"%s:Failed to set power mode to on\n",__func__);
                        return ret;
                }
        }

        ret = mcde_chnl_update(ddev->chnl_state, &ddev->update_area, tripple_buffer);

        if (ret < 0) {
                dev_warn(&ddev->dev, "%s:Failed to update channel\n", __func__);
                return ret;
        }

        dev_vdbg(&ddev->dev, "Overlay updated, chnl=%d\n", ddev->chnl_id);

        return 0;
}


static int __devinit nt35512_probe(struct mcde_display_device *dev)
{
	int ret = 0;

	struct mcde_display_nt35512_platform_data *pdata =
		dev->dev.platform_data;

	dev_dbg(&dev->dev, "%s: Probe AUO NT35512 display\n",
		__func__);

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

	pr_info("%s (AUO_NOVATEK)\n", __func__);

	gpio_direction_output(pdata->lcm_id1_im1, 0);

	gpio_direction_output(pdata->reset_gpio, 0);
	gpio_direction_output(pdata->lcm_io_1v8, 1);
	gpio_direction_output(pdata->lcm_3v, 1);
	mdelay(40);
	gpio_direction_output(pdata->reset_gpio, 1);
	gpio_direction_output(pdata->reset_gpio, 0);
	mdelay(1);
	gpio_direction_output(pdata->reset_gpio, 1);
	mdelay(120);

	/* Save state that power is now on */
	dev->power_mode = MCDE_DISPLAY_PM_STANDBY;

	dev->platform_enable = nt35512_platform_enable,
	dev->platform_disable = nt35512_platform_disable,
	dev->set_power_mode = nt35512_set_power_mode,
	dev->panel_turn_off_display = nt35512_turn_off,
	dev->panel_turn_on_display = nt35512_turn_on,
	dev->try_video_mode = try_video_mode;
	dev->set_video_mode = set_video_mode;
	dev->update = nt35512_update;

	pr_info("AUO NT35512 display probed\n");

	dev_info(&dev->dev, "AUO NT35512 display probed\n");

	goto out;

out:
	return ret;
}

static int __devexit nt35512_remove(struct mcde_display_device *dev)
{
	struct mcde_display_nt35512_platform_data *pdata =
		dev->dev.platform_data;

	dev->set_power_mode(dev, MCDE_DISPLAY_PM_OFF);

	/* Release all GPIOs */

	/* 1.8V control */
	gpio_direction_input(pdata->lcm_io_1v8);
	gpio_free(pdata->lcm_io_1v8);

	/* 3V control */
	gpio_direction_input(pdata->lcm_3v);
	gpio_free(pdata->lcm_3v);

	/* Reset GPIO */
	gpio_direction_input(pdata->reset_gpio);
	gpio_free(pdata->reset_gpio);

	/* IM1 */
	gpio_direction_input(pdata->lcm_id1_im1);
	gpio_free(pdata->lcm_id1_im1);

	/*ID0*/
	gpio_direction_input(pdata->lcm_id0_im1);
	gpio_free(pdata->lcm_id0_im1);
	return 0;
}

#if !defined(CONFIG_HAS_EARLYSUSPEND) && defined(CONFIG_PM)
static int nt35512_resume(struct mcde_display_device *ddev)
{
	int ret;

	/* set_power_mode will handle call platform_enable */
	ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_STANDBY);
	if (ret < 0)
		dev_warn(&ddev->dev, "%s:Failed to resume display\n"
			, __func__);
	#if 0
	ddev->set_synchronized_update(ddev,
					ddev->get_synchronized_update(ddev));
	#endif
	ddev->update(ddev);
	return ret;
}

static int nt35512_suspend(struct mcde_display_device *ddev, pm_message_t state)
{
	int ret;

	/* set_power_mode will handle call platform_disable */
	ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_OFF);
	if (ret < 0)
		dev_warn(&ddev->dev, "%s:Failed to suspend display\n"
			, __func__);
	return ret;
}
#endif

static struct mcde_display_driver nt35512_driver = {
	.probe	= nt35512_probe,
	.remove = nt35512_remove,
#if !defined(CONFIG_HAS_EARLYSUSPEND) && defined(CONFIG_PM)
	.suspend = nt35512_suspend,
	.resume = nt35512_resume,
#else
	.suspend = NULL,
	.resume = NULL,
#endif
	.driver = {
		.name	= "mcde_disp_nt35512",
	},
};

/* Module init */
static int __init mcde_display_nt35512_init(void)
{
	pr_info("%s\n", __func__);

	return mcde_display_driver_register(&nt35512_driver);
}
module_init(mcde_display_nt35512_init);

static void __exit mcde_display_nt35512_exit(void)
{
	pr_info("%s\n", __func__);

	mcde_display_driver_unregister(&nt35512_driver);
}
module_exit(mcde_display_nt35512_exit);

MODULE_AUTHOR("Snaku Lee<Snaku_Lee@htc.com>");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ST-Ericsson MCDE DSI AUO NT35512 display driver");

