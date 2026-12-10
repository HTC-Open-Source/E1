/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * ST-Ericsson MCDE display driver
 *
 * Author: Marcus Lorentzon <marcus.xm.lorentzon@stericsson.com>
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#include <linux/kernel.h>
#include <linux/device.h>

#include <video/mcde_display.h>


static void mcde_display_get_native_resolution_default(
	struct mcde_display_device *ddev, u16 *x_res, u16 *y_res)
{
	if (ddev->orientation == MCDE_DISPLAY_ROT_90_CCW ||
				ddev->orientation == MCDE_DISPLAY_ROT_90_CW) {
		if (x_res)
			*x_res = ddev->native_y_res;
		if (y_res)
			*y_res = ddev->native_x_res;
	} else {
		if (x_res)
			*x_res = ddev->native_x_res;
		if (y_res)
			*y_res = ddev->native_y_res;

	}
}

static enum mcde_ovly_pix_fmt mcde_display_get_default_pixel_format_default(
	struct mcde_display_device *ddev)
{
	return ddev->default_pixel_format;
}

static void mcde_display_get_physical_size_default(
	struct mcde_display_device *ddev, u16 *width, u16 *height)
{
	if (width)
		*width = ddev->physical_width;
	if (height)
		*height = ddev->physical_height;
}

static int mcde_display_set_power_mode_default(struct mcde_display_device *ddev,
	enum mcde_display_power_mode power_mode)
{
	int ret = 0;

	
	if (ddev->power_mode == MCDE_DISPLAY_PM_OFF &&
		power_mode != MCDE_DISPLAY_PM_OFF) {
		if (ddev->platform_enable) {
			ret = ddev->platform_enable(ddev);
			if (ret)
				return ret;
		}
		ddev->power_mode = MCDE_DISPLAY_PM_STANDBY;
		
		if (ddev->port->type == MCDE_PORTTYPE_DPI)
			ddev->update_flags = UPDATE_FLAG_VIDEO_MODE;
	}

	if (ddev->port->type == MCDE_PORTTYPE_DSI) {
		
		if (ddev->power_mode == MCDE_DISPLAY_PM_STANDBY &&
			power_mode == MCDE_DISPLAY_PM_ON) {
			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_EXIT_SLEEP_MODE, NULL, 0);
			if (ret)
				return ret;

			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_SET_DISPLAY_ON, NULL, 0);
			if (ret)
				return ret;

			ddev->power_mode = MCDE_DISPLAY_PM_ON;
		} else if (ddev->power_mode == MCDE_DISPLAY_PM_ON &&
			power_mode <= MCDE_DISPLAY_PM_STANDBY) {
			
			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_SET_DISPLAY_OFF, NULL, 0);
			if (ret)
				return ret;

			ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_ENTER_SLEEP_MODE, NULL, 0);
			if (ret)
				return ret;

			ddev->power_mode = MCDE_DISPLAY_PM_STANDBY;
		}
	} else if (ddev->port->type == MCDE_PORTTYPE_DPI) {
		ddev->power_mode = power_mode;
	} else if (ddev->power_mode != power_mode) {
		return -EINVAL;
	}

	
	if (ddev->power_mode == MCDE_DISPLAY_PM_STANDBY &&
		power_mode == MCDE_DISPLAY_PM_OFF) {
		if (ddev->platform_disable) {
			ret = ddev->platform_disable(ddev);
			if (ret)
				return ret;
		}
		ddev->power_mode = MCDE_DISPLAY_PM_OFF;
	}

	mcde_chnl_set_power_mode(ddev->chnl_state, ddev->power_mode);

	return ret;
}

static inline enum mcde_display_power_mode mcde_display_get_power_mode_default(
	struct mcde_display_device *ddev)
{
	return ddev->power_mode;
}

static inline int mcde_display_try_video_mode_default(
	struct mcde_display_device *ddev,
	struct mcde_video_mode *video_mode)
{
	u16 native_xres, native_yres;

	mcde_display_get_native_resolution_default(ddev, &native_xres,
			&native_yres);
	if (video_mode->xres != native_xres || video_mode->yres != native_yres)
		return -EINVAL;

	return 0;
}

static int mcde_display_set_video_mode_default(struct mcde_display_device *ddev,
	struct mcde_video_mode *video_mode)
{
	int ret;
	struct mcde_video_mode chnl_video_mode;
	u16 native_xres, native_yres;

	if (!video_mode)
		return -EINVAL;

	mcde_display_get_native_resolution_default(ddev, &native_xres,
			&native_yres);
	if (video_mode->xres != native_xres || video_mode->yres != native_yres)
		return -EINVAL;

	ddev->video_mode = *video_mode;
	chnl_video_mode = ddev->video_mode;
	if (ddev->orientation == MCDE_DISPLAY_ROT_90_CCW ||
				ddev->orientation == MCDE_DISPLAY_ROT_90_CW) {
		chnl_video_mode.xres = ddev->video_mode.yres;
		chnl_video_mode.yres = ddev->video_mode.xres;
	}

	chnl_video_mode.xres_padding = ddev->xres_padding;
	chnl_video_mode.yres_padding = ddev->yres_padding;

	ret = mcde_chnl_set_video_mode(ddev->chnl_state, &chnl_video_mode);
	if (ret < 0) {
		dev_warn(&ddev->dev, "%s:Failed to set video mode\n", __func__);
		return ret;
	}

	ddev->update_flags |= UPDATE_FLAG_VIDEO_MODE;

	return 0;
}

static inline void mcde_display_get_video_mode_default(
	struct mcde_display_device *ddev, struct mcde_video_mode *video_mode)
{
	if (video_mode)
		*video_mode = ddev->video_mode;
}

static int mcde_display_set_pixel_format_default(
	struct mcde_display_device *ddev, enum mcde_ovly_pix_fmt format)
{
	int ret;

	ddev->pixel_format = format;
	ret = mcde_chnl_set_pixel_format(ddev->chnl_state,
						ddev->port->pixel_format);
	if (ret < 0) {
		dev_warn(&ddev->dev, "%s:Failed to set pixel format = %d\n",
							__func__, format);
		return ret;
	}

	return 0;
}

static inline enum mcde_ovly_pix_fmt mcde_display_get_pixel_format_default(
	struct mcde_display_device *ddev)
{
	return ddev->pixel_format;
}


static int mcde_display_set_rotation_default(struct mcde_display_device *ddev,
	enum mcde_display_rotation rotation)
{
	int ret;
	bool horizontal_display_flip = false;
	enum mcde_display_rotation final;
	enum mcde_hw_rotation final_hw_rot;

	final = (360 + rotation - ddev->orientation) % 360;

	switch (final) {
	case MCDE_DISPLAY_ROT_180:
		if (ddev->port->type != MCDE_PORTTYPE_DSI)
			return -EINVAL;
		final_hw_rot = MCDE_HW_ROT_VERT_MIRROR;
		horizontal_display_flip = true;
		break;
	case MCDE_DISPLAY_ROT_0:
		final_hw_rot = MCDE_HW_ROT_0;
		break;
	case MCDE_DISPLAY_ROT_90_CW:
		final_hw_rot = MCDE_HW_ROT_90_CW;
		break;
	case MCDE_DISPLAY_ROT_90_CCW:
		final_hw_rot = MCDE_HW_ROT_90_CCW;
		break;
	default:
		return -EINVAL;
	}

	ret = mcde_chnl_set_rotation(ddev->chnl_state, final_hw_rot);
	if (WARN_ON(ret))
		return ret;

	ddev->rotation = rotation;
	ddev->horizontal_display_flip = horizontal_display_flip;

	return 0;
}

static inline enum mcde_display_rotation mcde_display_get_rotation_default(
	struct mcde_display_device *ddev)
{
	return ddev->rotation;
}

static int mcde_display_wait_for_vsync_default(
	struct mcde_display_device *ddev, s64 *timestamp)
{
	return mcde_chnl_wait_for_next_vsync(ddev->chnl_state, timestamp);
}

static int mcde_display_apply_config_default(struct mcde_display_device *ddev)
{
	int ret;

	ret = mcde_chnl_apply(ddev->chnl_state);
	if (ret < 0) {
		dev_warn(&ddev->dev, "%s:Failed to apply to channel\n",
							__func__);
		return ret;
	}

	ddev->first_update = true;

	return 0;
}

static int mcde_display_update_default(struct mcde_display_device *ddev)
{
	int ret = 0;

	

	if (ddev->update_flags & UPDATE_FLAG_VIDEO_MODE)
		mcde_chnl_stop_flow(ddev->chnl_state);

	if (ddev->horizontal_display_flip !=
			ddev->prev_horizontal_display_flip) {
		u8 adress_mode = 0x00; 

		if (ddev->horizontal_display_flip)
			adress_mode = 0x40; 

		mcde_chnl_stop_flow(ddev->chnl_state);

		ret = mcde_dsi_dcs_write(ddev->chnl_state,
				DCS_CMD_SET_ADDRESS_MODE, &adress_mode, 1);
		if (ret < 0) {
			dev_warn(&ddev->dev, "%s:Failed to flip display\n",
					__func__);
			return ret;
		}
		ddev->prev_horizontal_display_flip =
				ddev->horizontal_display_flip;
	}
	ddev->update_flags = 0;

	ret = mcde_chnl_update(ddev->chnl_state);

	if (ret < 0) {
		dev_warn(&ddev->dev, "%s:Failed to update channel\n", __func__);
		return ret;
	}
	if (ddev->first_update && ddev->on_first_update)
		ddev->on_first_update(ddev);

	if (ddev->power_mode != MCDE_DISPLAY_PM_ON && ddev->set_power_mode) {
		ret = ddev->set_power_mode(ddev, MCDE_DISPLAY_PM_ON);
		if (ret < 0) {
			dev_warn(&ddev->dev,
				"%s:Failed to set power mode to on\n",
				__func__);
			return ret;
		}
	}

	dev_vdbg(&ddev->dev, "Display updated, chnl=%d\n", ddev->chnl_id);

	return 0;
}

static inline int mcde_display_on_first_update_default(
					struct mcde_display_device *ddev)
{
	ddev->first_update = false;
	return 0;
}

static inline bool mcde_display_secure_output_default(void)
{
	return true;
}

void mcde_display_init_device(struct mcde_display_device *ddev)
{
	
	ddev->get_native_resolution =
				mcde_display_get_native_resolution_default;
	ddev->get_default_pixel_format =
				mcde_display_get_default_pixel_format_default;
	ddev->get_physical_size = mcde_display_get_physical_size_default;
	ddev->set_power_mode = mcde_display_set_power_mode_default;
	ddev->get_power_mode = mcde_display_get_power_mode_default;
	ddev->try_video_mode = mcde_display_try_video_mode_default;
	ddev->set_video_mode = mcde_display_set_video_mode_default;
	ddev->get_video_mode = mcde_display_get_video_mode_default;
	ddev->set_pixel_format = mcde_display_set_pixel_format_default;
	ddev->get_pixel_format = mcde_display_get_pixel_format_default;
	ddev->set_rotation = mcde_display_set_rotation_default;
	ddev->get_rotation = mcde_display_get_rotation_default;
	ddev->wait_for_vsync = mcde_display_wait_for_vsync_default;
	ddev->apply_config = mcde_display_apply_config_default;
	ddev->update = mcde_display_update_default;
	ddev->on_first_update = mcde_display_on_first_update_default;
	ddev->secure_output = mcde_display_secure_output_default;

	mutex_init(&ddev->display_lock);
	mutex_init(&ddev->vsync_lock);
}
