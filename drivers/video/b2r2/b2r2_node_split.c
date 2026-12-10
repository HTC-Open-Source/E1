/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * ST-Ericsson B2R2 node splitter
 *
 * Author: Fredrik Allansson <fredrik.allansson@stericsson.com>
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#include "b2r2_debug.h"
#include "b2r2_node_split.h"
#include "b2r2_internal.h"
#include "b2r2_hw_convert.h"
#include "b2r2_filters.h"
#include "b2r2_utils.h"

#include <linux/kernel.h>


#define INSTANCES_DEFAULT_SIZE 10
#define INSTANCES_GROW_SIZE 5

#define B2R2_UPSCALE_OVERLAP 8





static int analyze_fmt_conv(struct b2r2_control *cont,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		const u32 **vmx, u32 *node_count,
		bool fullrange);
static int analyze_color_fill(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count);
static int analyze_copy(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count);
static int analyze_scaling(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count);
static int analyze_rotate(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count);
static int analyze_transform(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count);
static int analyze_rot_scale(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count);
static int analyze_scale_factors(struct b2r2_control *cont,
		struct b2r2_node_split_job *this);

static void configure_src(struct b2r2_control *cont, struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_job *this);
static void configure_bg(struct b2r2_control *cont, struct b2r2_node *node,
		struct b2r2_node_split_buf *bg, bool swap_fg_bg);
static int configure_dst(struct b2r2_control *cont, struct b2r2_node *node,
		struct b2r2_node_split_buf *dst, struct b2r2_node **next);
static void configure_blend(struct b2r2_control *cont, struct b2r2_node *node,
		u32 flags, u32 global_alpha);
static void configure_clip(struct b2r2_control *cont, struct b2r2_node *node,
		struct b2r2_blt_rect *clip_rect);

static int configure_tile(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this);
static void configure_direct_fill(struct b2r2_control *cont,
		struct b2r2_node *node, u32 color,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next);
static int configure_fill(struct b2r2_control *cont,
		struct b2r2_node *node, u32 color,
		enum b2r2_blt_fmt fmt,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this);
static void configure_direct_copy(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next);
static int configure_copy(struct b2r2_control *cont,
		struct b2r2_node *node,	struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this);
static int configure_rotate(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this);
static int configure_scale(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		u16 h_rsf, u16 v_rsf,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this);
static int configure_rot_scale(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this);

static int check_rect(struct b2r2_control *cont,
		const struct b2r2_blt_img *img,
		const struct b2r2_blt_rect *rect,
		const struct b2r2_blt_rect *clip);
static void set_buf(struct b2r2_control *cont,
		struct b2r2_node_split_buf *buf,
		u32 addr, const struct b2r2_blt_img *img,
		const struct b2r2_blt_rect *rect, bool color_fill, u32 color);
static int setup_tmp_buf(struct b2r2_control *cont,
		struct b2r2_node_split_buf *this, u32 max_size,
		enum b2r2_blt_fmt pref_fmt, u32 pref_width, u32 pref_height);

static bool is_transform(const struct b2r2_blt_request *req);
static s32 rescale(struct b2r2_control *cont, s32 dim, u16 sf);
static s32 inv_rescale(s32 dim, u16 sf);

static void set_target(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_direct_copy_target(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_src(struct b2r2_src_config *src, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_direct_copy_src(struct b2r2_src_config *src, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_src_1(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_src_2(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_src_3(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf);
static void set_ivmx(struct b2r2_node *node, const u32 *vmx_values);
static void set_ovmx(struct b2r2_node *node, const u32 *vmx_values);

static void reset_nodes(struct b2r2_node *node);

static bool bg_format_require_ivmx(enum b2r2_blt_fmt bg_fmt,
		enum b2r2_blt_fmt dst_fmt);
static bool is_scaling(struct b2r2_node_split_job *this);


int b2r2_node_split_analyze(const struct b2r2_blt_request *req,
		u32 max_buf_size, u32 *node_count, struct b2r2_work_buf **bufs,
		u32 *buf_count, struct b2r2_node_split_job *this)
{
	int ret;
	bool color_fill;
	struct b2r2_control *cont = req->instance->control;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	memset(this, 0, sizeof(*this));

	
	this->flags = req->user_req.flags;
	this->transform = req->user_req.transform;
	this->max_buf_size = max_buf_size;
	this->global_alpha = req->user_req.global_alpha;
	this->buf_count = 0;
	this->node_count = 0;

	if (this->flags & B2R2_BLT_FLAG_BLUR) {
		ret = -ENOSYS;
		goto unsupported;
	}

	
	switch (req->user_req.src_img.fmt) {
	case B2R2_BLT_FMT_24_BIT_YUV888:
	case B2R2_BLT_FMT_32_BIT_AYUV8888:
	case B2R2_BLT_FMT_24_BIT_VUY888:
	case B2R2_BLT_FMT_32_BIT_VUYA8888:
		if (b2r2_is_bgr_fmt(req->user_req.dst_img.fmt)) {
			ret = -ENOSYS;
			goto unsupported;
		}
		break;
	default:
		break;
	}

	
	switch (req->user_req.dst_img.fmt) {
	case B2R2_BLT_FMT_24_BIT_YUV888:
	case B2R2_BLT_FMT_32_BIT_AYUV8888:
	case B2R2_BLT_FMT_24_BIT_VUY888:
	case B2R2_BLT_FMT_32_BIT_VUYA8888:
		if (b2r2_is_bgr_fmt(req->user_req.src_img.fmt)) {
			ret = -ENOSYS;
			goto unsupported;
		}
		break;
	default:
		break;
	}

	
	if (this->flags & B2R2_BLT_FLAG_BG_BLEND)
		
		if (bg_format_require_ivmx(req->user_req.bg_img.fmt,
				req->user_req.dst_img.fmt)) {
			ret = -ENOSYS;
			goto unsupported;
		}

	if ((this->flags & B2R2_BLT_FLAG_SOURCE_COLOR_KEY) &&
			(b2r2_is_yuv_fmt(req->user_req.src_img.fmt) ||
			req->user_req.src_img.fmt == B2R2_BLT_FMT_1_BIT_A1 ||
			req->user_req.src_img.fmt == B2R2_BLT_FMT_8_BIT_A8)) {
		b2r2_log_warn(cont->dev, "%s: Unsupported: source color keying "
			"with YUV or pure alpha formats.\n", __func__);
		ret = -ENOSYS;
		goto unsupported;
	}

	if (this->flags & (B2R2_BLT_FLAG_DEST_COLOR_KEY |
			B2R2_BLT_FLAG_SOURCE_MASK)) {
		b2r2_log_warn(cont->dev, "%s: Unsupported: source mask, "
			"destination color keying.\n", __func__);
		ret = -ENOSYS;
		goto unsupported;
	}

	if ((req->user_req.flags & B2R2_BLT_FLAG_CLUT_COLOR_CORRECTION) &&
			req->user_req.clut == NULL) {
		b2r2_log_warn(cont->dev, "%s: Invalid request: no table "
			"specified for CLUT color correction.\n",
			__func__);
		return -EINVAL;
	}

	
	color_fill = (this->flags & (B2R2_BLT_FLAG_SOURCE_FILL |
		B2R2_BLT_FLAG_SOURCE_FILL_RAW)) != 0;

	
	set_buf(cont, &this->src, req->src_resolved.physical_address,
		&req->user_req.src_img, &req->user_req.src_rect,
		color_fill, req->user_req.src_color);

	if (this->flags & B2R2_BLT_FLAG_BG_BLEND) {
		set_buf(cont, &this->bg, req->bg_resolved.physical_address,
			&req->user_req.bg_img, &req->user_req.bg_rect,
			false, 0);
	}

	set_buf(cont, &this->dst, req->dst_resolved.physical_address,
			&req->user_req.dst_img, &req->user_req.dst_rect, false,
			0);

	b2r2_log_info(cont->dev, "%s:\n"
		"\t\tsrc.rect=(%4d, %4d, %4d, %4d)\t"
		"bg.rect=(%4d, %4d, %4d, %4d)\t"
		"dst.rect=(%4d, %4d, %4d, %4d)\n", __func__, this->src.rect.x,
		this->src.rect.y, this->src.rect.width, this->src.rect.height,
		this->bg.rect.x, this->bg.rect.y, this->bg.rect.width,
		this->bg.rect.height, this->dst.rect.x, this->dst.rect.y,
		this->dst.rect.width, this->dst.rect.height);

	if (this->flags & B2R2_BLT_FLAG_DITHER)
		this->dst.dither = B2R2_TTY_RGB_ROUND_DITHER;

	if (this->flags & B2R2_BLT_FLAG_SOURCE_COLOR_KEY)
		this->flag_param = req->user_req.src_color;

	
	if ((this->flags & B2R2_BLT_FLAG_GLOBAL_ALPHA_BLEND) &&
			(this->global_alpha != 255))
		this->blend = true;
	else if (this->flags & B2R2_BLT_FLAG_PER_PIXEL_ALPHA_BLEND)
		this->blend = (color_fill && b2r2_fmt_has_alpha(this->dst.fmt)) ||
				b2r2_fmt_has_alpha(this->src.fmt);
	else if (this->flags & B2R2_BLT_FLAG_BG_BLEND)
		this->blend = true;

	
	if (this->flags & B2R2_BLT_FLAG_FULL_RANGE_YUV)
		this->fullrange = true;

	if (this->blend && this->src.type == B2R2_FMT_TYPE_PLANAR) {
		b2r2_log_warn(cont->dev, "%s: Unsupported: blend with planar"
			" source\n", __func__);
		ret = -ENOSYS;
		goto unsupported;
	}

	
	this->clip = (this->flags & B2R2_BLT_FLAG_DESTINATION_CLIP) != 0;
	if (this->clip) {
		s32 l = req->user_req.dst_clip_rect.x;
		s32 r = l + req->user_req.dst_clip_rect.width;
		s32 t = req->user_req.dst_clip_rect.y;
		s32 b = t + req->user_req.dst_clip_rect.height;

		
		if (l < 0)
			l = 0;
		if (r > req->user_req.dst_img.width)
			r = req->user_req.dst_img.width;
		if (t < 0)
			t = 0;
		if (b > req->user_req.dst_img.height)
			b = req->user_req.dst_img.height;

		this->clip_rect.x = l;
		this->clip_rect.y = t;
		this->clip_rect.width = r - l;
		this->clip_rect.height = b - t;
	} else {
		
		this->clip_rect.x = 0;
		this->clip_rect.y = 0;
		this->clip_rect.width = req->user_req.dst_img.width;
		this->clip_rect.height = req->user_req.dst_img.height;
	}

	
	ret = check_rect(cont, &req->user_req.dst_img, &req->user_req.dst_rect,
			&this->clip_rect);
	if (ret < 0)
		goto error;

	
	if (!color_fill) {
		ret = check_rect(cont, &req->user_req.src_img,
					&req->user_req.src_rect, NULL);
		if (ret < 0)
			goto error;
	}

	
	if (this->flags & B2R2_BLT_FLAG_BG_BLEND) {
		ret = check_rect(cont, &req->user_req.bg_img,
					&req->user_req.bg_rect, NULL);
		if (ret < 0)
			goto error;
	}

	this->rotation = (this->transform & B2R2_BLT_TRANSFORM_CCW_ROT_90) != 0;

	this->scaling = is_scaling(this);

	
	if (color_fill) {
		ret = analyze_color_fill(this, req, &this->node_count);
	} else {

		bool upsample;
		bool downsample;

		upsample = this->src.type != B2R2_FMT_TYPE_RASTER &&
			b2r2_is_yuv_fmt(this->src.fmt);
		downsample = this->dst.type != B2R2_FMT_TYPE_RASTER &&
			b2r2_is_yuv_fmt(this->dst.fmt);

		if (is_transform(req) || upsample || downsample)
			ret = analyze_transform(this, req, &this->node_count,
						&this->buf_count);
		else
			ret = analyze_copy(this, req, &this->node_count,
						&this->buf_count);
	}

	if (this->blend) {
		if (this->flags & B2R2_BLT_FLAG_BG_BLEND) {
			if (req->user_req.bg_img.fmt ==
						B2R2_BLT_FMT_CB_Y_CR_Y &&
					req->user_req.src_img.fmt !=
						B2R2_BLT_FMT_CB_Y_CR_Y)
				this->swap_fg_bg = true;
		} else {
			if (req->user_req.dst_img.fmt ==
						B2R2_BLT_FMT_CB_Y_CR_Y &&
					req->user_req.src_img.fmt !=
						B2R2_BLT_FMT_CB_Y_CR_Y)
				this->swap_fg_bg = true;
		}

		if (this->scaling && this->swap_fg_bg) {
			b2r2_log_warn(cont->dev, "%s: No support for "
				"scaling foreground when blending on "
				"YUV422R!\n", __func__);
			ret = -ENOSYS;
		}
	}

	if (ret == -ENOSYS) {
		goto unsupported;
	} else if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Analysis failed!\n", __func__);
		goto error;
	}

	
	if (!this->dst.dx)
		this->dst.dx = this->dst.win.width;

	if (!this->dst.dy)
		this->dst.dy = this->dst.win.height;

	
	if (this->dst.hso == B2R2_TY_HSO_RIGHT_TO_LEFT) {
		this->dst.dx = -this->dst.dx;
		this->dst.win.x = this->dst.rect.x + this->dst.rect.width - 1;
	} else {
		this->dst.win.x = this->dst.rect.x;
	}
	if (this->dst.vso == B2R2_TY_VSO_BOTTOM_TO_TOP) {
		this->dst.dy = -this->dst.dy;
		this->dst.win.y = this->dst.rect.y + this->dst.rect.height - 1;
	} else {
		this->dst.win.y = this->dst.rect.y;
	}

	*buf_count = this->buf_count;
	*node_count = this->node_count;

	if (this->buf_count > 0)
		*bufs = &this->work_bufs[0];

	b2r2_log_info(cont->dev, "%s: dst.win=(%d, %d, %d, %d), "
		"dst.dx=%d, dst.dy=%d\n", __func__, this->dst.win.x,
		this->dst.win.y, this->dst.win.width, this->dst.win.height,
		this->dst.dx, this->dst.dy);
	if (this->buf_count > 0)
		b2r2_log_info(cont->dev, "%s: buf_count=%d, buf_size=%d, "
			"node_count=%d\n", __func__, *buf_count,
			bufs[0]->size, *node_count);
	else
		b2r2_log_info(cont->dev, "%s: buf_count=%d, node_count=%d\n",
			__func__, *buf_count, *node_count);

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
unsupported:
	return ret;
}

int b2r2_node_split_configure(struct b2r2_control *cont,
		struct b2r2_node_split_job *this, struct b2r2_node *first)
{
	int ret;

	struct b2r2_node_split_buf *dst = &this->dst;
	struct b2r2_node *node = first;

	u32 x_pixels = 0;
	u32 y_pixels = 0;

	reset_nodes(node);

	while (y_pixels < dst->rect.height) {
		s32 dst_x = dst->win.x;
		s32 dst_w = dst->win.width;

		
		if (dst->win.height > dst->rect.height - y_pixels)
			dst->win.height = dst->rect.height - y_pixels;

		while (x_pixels < dst->rect.width) {

			
			if (dst_w > dst->rect.width - x_pixels)
				dst->win.width = dst->rect.width - x_pixels;

			ret = configure_tile(cont, node, &node, this);
			if (ret < 0)
				goto error;

			
			if (x_pixels + dst->win.width == dst->rect.width) {
				b2r2_log_info(cont->dev,
					"%s: dst.rect.width covered.\n",
					__func__);
				break;
			}

			dst->win.x += dst->dx;
			x_pixels += max(dst->dx, -dst->dx);
			b2r2_log_info(cont->dev, "%s: x_pixels=%d\n",
				__func__, x_pixels);
		}

		
		if (y_pixels + dst->win.height == dst->rect.height) {
			b2r2_log_info(cont->dev,
					"%s: dst.rect.height covered.\n",
					__func__);
			break;
		}

		dst->win.y += dst->dy;
		y_pixels += max(dst->dy, -dst->dy);

		dst->win.x = dst_x;
		dst->win.width = dst_w;
		x_pixels = 0;

		b2r2_log_info(cont->dev, "%s: y_pixels=%d\n",
			__func__, y_pixels);
	}

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: error!\n", __func__);
	return ret;
}

int b2r2_node_split_assign_buffers(struct b2r2_control *cont,
		struct b2r2_node_split_job *this, struct b2r2_node *first,
		struct b2r2_work_buf *bufs, u32 buf_count)
{
	struct b2r2_node *node = first;

	while (node != NULL) {
		
		if (node->dst_tmp_index) {
			BUG_ON(node->dst_tmp_index > buf_count);

			b2r2_log_info(cont->dev, "%s: assigning buf %d as "
				"dst\n", __func__, node->dst_tmp_index);

			node->node.GROUP1.B2R2_TBA =
				bufs[node->dst_tmp_index - 1].phys_addr;
		}
		if (node->src_tmp_index) {
			u32 addr = bufs[node->src_tmp_index - 1].phys_addr;

			b2r2_log_info(cont->dev, "%s: assigning buf %d as src "
				"%d ", __func__, node->src_tmp_index,
				node->src_index);

			BUG_ON(node->src_tmp_index > buf_count);

			switch (node->src_index) {
			case 1:
				b2r2_log_info(cont->dev, "1\n");
				node->node.GROUP3.B2R2_SBA = addr;
				break;
			case 2:
				b2r2_log_info(cont->dev, "2\n");
				node->node.GROUP4.B2R2_SBA = addr;
				break;
			case 3:
				b2r2_log_info(cont->dev, "3\n");
				node->node.GROUP5.B2R2_SBA = addr;
				break;
			default:
				BUG_ON(1);
				break;
			}
		}

		b2r2_log_info(cont->dev, "%s: tba=%p\tsba=%p\n", __func__,
			(void *)node->node.GROUP1.B2R2_TBA,
			(void *)node->node.GROUP4.B2R2_SBA);

		node = node->next;
	}

	return 0;
}

void b2r2_node_split_unassign_buffers(struct b2r2_control *cont,
		struct b2r2_node_split_job *this, struct b2r2_node *first)
{
	return;
}

void b2r2_node_split_cancel(struct b2r2_control *cont,
		struct b2r2_node_split_job *this)
{
	memset(this, 0, sizeof(*this));

	return;
}

static bool is_scaling(struct b2r2_node_split_job *this)
{
	bool scaling;

	if (this->rotation)
		scaling = (this->src.rect.width != this->dst.rect.height) ||
			(this->src.rect.height != this->dst.rect.width);
	else
		scaling = (this->src.rect.width != this->dst.rect.width) ||
			(this->src.rect.height != this->dst.rect.height);

	
	scaling = scaling ||
			(this->src.type == B2R2_FMT_TYPE_SEMI_PLANAR) ||
			(this->src.type == B2R2_FMT_TYPE_PLANAR) ||
			(this->dst.type == B2R2_FMT_TYPE_SEMI_PLANAR) ||
			(this->dst.type == B2R2_FMT_TYPE_PLANAR);

	return scaling;
}

static int check_rect(struct b2r2_control *cont,
		const struct b2r2_blt_img *img,
		const struct b2r2_blt_rect *rect,
		const struct b2r2_blt_rect *clip)
{
	int ret;

	s32 l, r, b, t;

	
	if ((rect->width <= 0) || (rect->height <= 0)) {
		b2r2_log_warn(cont->dev, "%s: Illegal rect (%d, %d, %d, %d)\n",
				__func__, rect->x, rect->y, rect->width,
				rect->height);
		ret = -EINVAL;
		goto error;
	}

	if (clip) {
		l = max(rect->x, clip->x);
		t = max(rect->y, clip->y);
		r = min(rect->x + rect->width, clip->x + clip->width);
		b = min(rect->y + rect->height, clip->y + clip->height);
	} else {
		l = rect->x;
		t = rect->y;
		r = rect->x + rect->width;
		b = rect->y + rect->height;
	}

	
	if ((l < 0) || (t < 0) || (l >= img->width) || (t >= img->height)) {
		b2r2_log_warn(cont->dev, "%s: rect origin outside buffer\n",
			__func__);
		ret = -EINVAL;
		goto error;
	}

	if ((r > img->width) || (b > img->height)) {
		b2r2_log_warn(cont->dev, "%s: rect ends outside buffer\n",
			__func__);
		ret = -EINVAL;
		goto error;
	}

	
	if ((l == r) || (t == b)) {
		b2r2_log_warn(cont->dev,
			"%s: rect is empty (width or height zero)\n",
			__func__);
		ret = -EINVAL;
		goto error;
	}

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static bool bg_format_require_ivmx(enum b2r2_blt_fmt bg_fmt,
				enum b2r2_blt_fmt dst_fmt)
{
	if (b2r2_is_rgb_fmt(bg_fmt)) {
		if (b2r2_is_yvu_fmt(dst_fmt))
			return true;
		else if (dst_fmt == B2R2_BLT_FMT_24_BIT_YUV888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_AYUV8888 ||
				dst_fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_VUYA8888)
			return true;
		else if (b2r2_is_yuv_fmt(dst_fmt))
			return true;
		else if (b2r2_is_bgr_fmt(dst_fmt))
			return true;
	} else if (b2r2_is_yvu_fmt(bg_fmt)) {
		if (b2r2_is_rgb_fmt(dst_fmt))
			return true;
		else if (b2r2_is_bgr_fmt(dst_fmt))
			return true;
		else if (dst_fmt == B2R2_BLT_FMT_24_BIT_YUV888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_AYUV8888 ||
				dst_fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_VUYA8888)
			return true;
		else if (b2r2_is_yuv_fmt(dst_fmt) &&
				!b2r2_is_yvu_fmt(dst_fmt))
			return true;
	} else if (bg_fmt == B2R2_BLT_FMT_24_BIT_YUV888 ||
			bg_fmt == B2R2_BLT_FMT_32_BIT_AYUV8888 ||
			bg_fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
			bg_fmt == B2R2_BLT_FMT_32_BIT_VUYA8888) {
		if (b2r2_is_rgb_fmt(dst_fmt)) {
			return true;
		} else if (b2r2_is_yvu_fmt(dst_fmt)) {
			return true;
		} else if (b2r2_is_yuv_fmt(dst_fmt)) {
			switch (dst_fmt) {
			case B2R2_BLT_FMT_24_BIT_YUV888:
			case B2R2_BLT_FMT_32_BIT_AYUV8888:
			case B2R2_BLT_FMT_24_BIT_VUY888:
			case B2R2_BLT_FMT_32_BIT_VUYA8888:
				break;
			default:
				return true;
			}
		}
	} else if (b2r2_is_yuv_fmt(bg_fmt)) {
		if (b2r2_is_rgb_fmt(dst_fmt))
			return true;
		else if (b2r2_is_bgr_fmt(dst_fmt))
			return true;
		else if (dst_fmt == B2R2_BLT_FMT_24_BIT_YUV888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_AYUV8888 ||
				dst_fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_VUYA8888)
			return true;
		else if (b2r2_is_yvu_fmt(dst_fmt))
			return true;
	} else if (b2r2_is_bgr_fmt(bg_fmt)) {
		if (b2r2_is_rgb_fmt(dst_fmt))
			return true;
		else if (b2r2_is_yvu_fmt(dst_fmt))
			return true;
		else if (dst_fmt == B2R2_BLT_FMT_24_BIT_YUV888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_AYUV8888 ||
				dst_fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
				dst_fmt == B2R2_BLT_FMT_32_BIT_VUYA8888)
			return true;
		else if (b2r2_is_yuv_fmt(dst_fmt))
			return true;
	}

	return false;
}

static int analyze_fmt_conv(struct b2r2_control *cont,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		const u32 **vmx, u32 *node_count,
		bool fullrange)
{
	enum b2r2_color_conversion cc =
		b2r2_get_color_conversion(src->fmt, dst->fmt, fullrange);

	b2r2_log_info(cont->dev,
			"%s: Color conversion: %d\n",
			__func__, cc);

	b2r2_get_vmx(cc, vmx);

	if (node_count) {
		if (dst->type == B2R2_FMT_TYPE_RASTER)
			*node_count = 1;
		else if (dst->type == B2R2_FMT_TYPE_SEMI_PLANAR)
			*node_count = 2;
		else if (dst->type == B2R2_FMT_TYPE_PLANAR)
			*node_count = 3;
		else
			
			BUG_ON(1);
	}

	return 0;
}

static int analyze_color_fill(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count)
{
	int ret;
	struct b2r2_control *cont = req->instance->control;

	
	if (this->dst.type != B2R2_FMT_TYPE_RASTER) {
		b2r2_log_warn(cont->dev,
			"%s: fill requires raster destination\n",
			__func__);
		ret = -EINVAL;
		goto error;
	}

	
	memcpy(&this->dst.win, &this->dst.rect, sizeof(this->dst.win));

	
	if ((!this->blend) && ((this->flags & B2R2_BLT_FLAG_SOURCE_FILL_RAW) ||
			(this->dst.fmt == B2R2_BLT_FMT_32_BIT_ARGB8888) ||
			(this->dst.fmt == B2R2_BLT_FMT_32_BIT_ABGR8888) ||
			(this->dst.fmt == B2R2_BLT_FMT_32_BIT_AYUV8888) ||
			(this->dst.fmt == B2R2_BLT_FMT_32_BIT_VUYA8888))) {
		this->type = B2R2_DIRECT_FILL;

		
		this->src.fmt = this->dst.fmt;

		
		memcpy(&this->dst.win, &this->dst.rect,
			sizeof(this->dst.win));
		*node_count = 1;
	} else {
		this->type = B2R2_FILL;

		
		if (this->flags & B2R2_BLT_FLAG_SOURCE_FILL_RAW) {
			
			this->src.fmt = this->dst.fmt;
		} else {
			
			if (b2r2_is_yuv_fmt(this->dst.fmt)) {
				this->src.fmt =	B2R2_BLT_FMT_32_BIT_AYUV8888;
			} else if (b2r2_is_rgb_fmt(this->dst.fmt)) {
				this->src.fmt =	B2R2_BLT_FMT_32_BIT_ARGB8888;
			} else if (b2r2_is_bgr_fmt(this->dst.fmt)) {
				this->src.fmt =	B2R2_BLT_FMT_32_BIT_ARGB8888;
			} else {
				
				b2r2_log_warn(cont->dev, "%s: "
					"Illegal destination format for fill",
					__func__);
				ret = -EINVAL;
				goto error;
			}
		}

		
		if (((this->flags & B2R2_BLT_FLAG_PER_PIXEL_ALPHA_BLEND)
					!= 0) &&
				((this->flags & B2R2_BLT_FLAG_SOURCE_FILL_RAW)
					== 0) && b2r2_fmt_has_alpha(this->src.fmt)) {
			u8 pixel_alpha = b2r2_get_alpha(this->src.fmt,
							this->src.color);
			u32 new_global = pixel_alpha * this->global_alpha / 255;

			this->global_alpha = (u8)new_global;

			this->src.color = b2r2_set_alpha(this->src.fmt, 0xFF,
						this->src.color);
		}

		ret = analyze_fmt_conv(
			cont, &this->src, &this->dst, &this->ivmx,
			node_count, this->fullrange);
		if (ret < 0)
			goto error;
	}

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;

}

static int analyze_transform(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	int ret;
#ifdef CONFIG_B2R2_DEBUG
	struct b2r2_control *cont = req->instance->control;
#endif

	b2r2_log_info(cont->dev, "%s\n", __func__);

	
	if (this->rotation && (this->dst.type != B2R2_FMT_TYPE_RASTER ||
				this->dst.fmt == B2R2_BLT_FMT_CB_Y_CR_Y)) {
		b2r2_log_warn(cont->dev,
			"%s: Unsupported operation "
			"(rot && (!dst_raster || dst==422R))",
			__func__);
		ret = -ENOSYS;
		goto unsupported;
	}

	
	if (this->transform & B2R2_BLT_TRANSFORM_FLIP_H)
		this->dst.hso = B2R2_TY_HSO_RIGHT_TO_LEFT;
	if (this->transform & B2R2_BLT_TRANSFORM_FLIP_V)
		this->dst.vso = B2R2_TY_VSO_BOTTOM_TO_TOP;

	if (this->scaling && this->rotation && this->blend) {
		
		b2r2_log_info(cont->dev, "%s: Unsupported operation "
			"(rot+rescale+blend)\n", __func__);
		ret = -ENOSYS;
		goto unsupported;
	}

	
	if (this->scaling && this->rotation) {
		ret = analyze_rot_scale(this, req, node_count, buf_count);
		if (ret < 0)
			goto error;
	} else if (this->scaling) {
		ret = analyze_scaling(this, req, node_count, buf_count);
		if (ret < 0)
			goto error;
	} else if (this->rotation) {
		ret = analyze_rotate(this, req, node_count, buf_count);
		if (ret < 0)
			goto error;
	} else {
		
		ret = analyze_copy(this, req, node_count, buf_count);
		if (ret < 0)
			goto error;
		this->type = B2R2_FLIP;
	}

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: error!\n", __func__);
unsupported:
	return ret;
}

static bool is_direct_copy_rect_valid(struct b2r2_node_split_job *this)
{
	if ((this->dst.rect.x >= this->clip_rect.x) &&
		(this->dst.rect.y >= this->clip_rect.y) &&
		(this->dst.rect.x + this->dst.rect.width <=
			this->clip_rect.x + this->clip_rect.width) &&
		(this->dst.rect.y + this->dst.rect.height <=
			this->clip_rect.y + this->clip_rect.height))
		return true;
	else
		return false;
}

static bool is_direct_copy_alignment_valid(struct b2r2_node_split_job *this)
{
	int pixel_alignment = b2r2_get_fmt_pixel_alignment(this->src.fmt);

	if (b2r2_is_aligned(this->src.rect.x, pixel_alignment) &&
		b2r2_is_aligned(this->src.rect.width, pixel_alignment) &&
		b2r2_is_aligned(this->dst.rect.x, pixel_alignment) &&
		b2r2_is_aligned(this->dst.rect.width, pixel_alignment) &&
		b2r2_is_aligned(this->clip_rect.x, pixel_alignment) &&
		b2r2_is_aligned(this->clip_rect.width, pixel_alignment))
		return true;
	else
		return false;
}

static int analyze_copy(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	int ret;
	struct b2r2_control *cont = req->instance->control;

	memcpy(&this->dst.win, &this->dst.rect, sizeof(this->dst.win));

	if (!this->blend &&
			!(this->flags & B2R2_BLT_FLAG_CLUT_COLOR_CORRECTION) &&
			(this->src.fmt == this->dst.fmt) &&
			(this->src.type == B2R2_FMT_TYPE_RASTER) &&
			is_direct_copy_rect_valid(this) &&
			is_direct_copy_alignment_valid(this)) {
		this->type = B2R2_DIRECT_COPY;
		*node_count = 1;
	} else {
		u32 copy_count;

		this->type = B2R2_COPY;

		ret = analyze_fmt_conv(cont, &this->src, &this->dst,
			&this->ivmx, &copy_count, this->fullrange);
		if (ret < 0)
			goto error;

		*node_count = copy_count;
	}

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static int calc_rot_count(u32 width, u32 height)
{
	int count;

	count = width / B2R2_ROTATE_MAX_WIDTH;
	if (width % B2R2_ROTATE_MAX_WIDTH)
		count++;
	if (height > B2R2_ROTATE_MAX_WIDTH &&
			height % B2R2_ROTATE_MAX_WIDTH)
		count *= 2;

	return count;
}

static int calc_overlap(struct b2r2_control *cont,
			u32 win_size, u32 rect_size, u16 scale, int *src_ovlp)
{
	int ovlp = 0;

	if (scale >= (1 << 10))
		goto exit; 

	if (rect_size <= win_size)
		goto exit; 

	ovlp = rescale(cont, B2R2_UPSCALE_OVERLAP, scale);
	ovlp >>= 10;

	
	if (win_size < (ovlp * 2))
		ovlp = 0;

exit:
	if (src_ovlp)
		*src_ovlp = ovlp ? B2R2_UPSCALE_OVERLAP : 0;

	return ovlp;
}

static int calc_strip_count(s32 win_size, u32 step_size,
					s32 rect_size, u32 *remainder)
{
	u32 count, width_remain;

	for (count = 1, width_remain = (u32)rect_size;
				width_remain > win_size; count++)
		width_remain -= step_size;

	if (remainder) {
		if (width_remain == win_size) {
			*remainder = 0;
		} else {
			*remainder = width_remain;
			--count;
		}
	}

	return count;
}

static int analyze_rot_scale_downscale(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	int ret;
	struct b2r2_control *cont = req->instance->control;
	struct b2r2_node_split_buf *src = &this->src;
	struct b2r2_node_split_buf *dst = &this->dst;
	struct b2r2_node_split_buf *tmp = &this->tmp_bufs[0];

	u32 num_rows;
	u32 num_cols;
	u32 rot_count;
	u32 rescale_count;
	u32 nodes_per_rot;
	u32 nodes_per_rescale;
	u32 right_width;
	u32 bottom_height;
	const u32 *dummy_vmx;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	
	tmp->win.width = rescale(cont, B2R2_RESCALE_MAX_WIDTH - 1, this->h_rsf);
	tmp->win.width >>= 10;
	tmp->win.width = min(tmp->win.width, dst->rect.height);
	tmp->win.height = dst->rect.width;

	setup_tmp_buf(cont, tmp, this->max_buf_size, dst->fmt, tmp->win.width,
			tmp->win.height);
	tmp->tmp_buf_index = 1;
	this->work_bufs[0].size = tmp->pitch * tmp->height;

	tmp->win.width = tmp->rect.width;
	tmp->win.height = tmp->rect.height;

	tmp->dither = dst->dither;
	dst->dither = 0;

	
	dst->win.width = tmp->win.height;
	dst->win.height = tmp->win.width;

	/* The rotated stripes are written to the destination bottom-up */
	if (this->dst.vso == B2R2_TY_VSO_TOP_TO_BOTTOM)
		this->dst.vso = B2R2_TY_VSO_BOTTOM_TO_TOP;
	else
		this->dst.vso = B2R2_TY_VSO_TOP_TO_BOTTOM;

	ret = analyze_fmt_conv(cont, src, tmp, &this->ivmx, &nodes_per_rescale,
			this->fullrange);
	if (ret < 0)
		goto error;

	
	ret = analyze_fmt_conv(cont, tmp, dst, &dummy_vmx, &nodes_per_rot,
			this->fullrange);
	if (ret < 0)
		goto error;

	
	num_cols = dst->rect.width / dst->win.width;
	num_rows = dst->rect.height / dst->win.height;

	rescale_count = num_cols * num_rows;
	rot_count = calc_rot_count(dst->win.height, dst->win.width) *
		num_cols * num_rows;

	right_width = dst->rect.width % dst->win.width;
	bottom_height = dst->rect.height % dst->win.height;

	
	if (right_width) {
		u32 count = calc_rot_count(dst->win.height, right_width);

		rot_count += count * num_rows;
		rescale_count += num_rows;
		b2r2_log_info(cont->dev, "%s: rightmost: %d nodes\n", __func__,
			count*num_rows);
	}

	
	if (bottom_height) {
		u32 count = calc_rot_count(bottom_height, dst->win.width);

		rot_count += count * num_cols;
		rescale_count += num_cols;
		b2r2_log_info(cont->dev, "%s: bottom: %d nodes\n", __func__,
			count * num_cols);

	}

	
	if (right_width && bottom_height) {
		u32 count = calc_rot_count(bottom_height, right_width);

		rot_count += count;
		rescale_count++;
		b2r2_log_info(cont->dev, "%s: bottom right: %d nodes\n",
			__func__, count);

	}

	*node_count = rot_count * nodes_per_rot;
	*node_count += rescale_count * nodes_per_rescale;
	*buf_count = 1;

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: error!\n", __func__);
	return ret;
}

static int analyze_rot_scale_upscale(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	
	return analyze_rot_scale_downscale(this, req, node_count, buf_count);
}

static int analyze_rot_scale(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	int ret;
	bool upscale;
	struct b2r2_control *cont = req->instance->control;

	ret = analyze_scale_factors(cont, this);
	if (ret < 0)
		goto error;

	upscale = (u32)this->h_rsf * (u32)this->v_rsf < (1 << 20);

	if (upscale)
		ret = analyze_rot_scale_upscale(this, req, node_count,
			buf_count);
	else
		ret = analyze_rot_scale_downscale(this, req, node_count,
			buf_count);

	if (ret < 0)
		goto error;

	this->type = B2R2_SCALE_AND_ROTATE;

	return 0;

error:
	return ret;
}

static int analyze_scaling(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	int ret;
	u32 copy_count;
	u32 nbr_cols;
	s32 dst_w, ovlp;
	struct b2r2_control *cont = req->instance->control;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	ret = analyze_scale_factors(cont, this);
	if (ret < 0)
		goto error;

	
	ret = analyze_fmt_conv(cont, &this->src, &this->dst, &this->ivmx,
			&copy_count, this->fullrange);
	if (ret < 0)
		goto error;

	memcpy(&this->dst.win, &this->dst.rect, sizeof(this->dst.win));

	dst_w = rescale(cont, B2R2_RESCALE_MAX_WIDTH - 1, this->h_rsf);
	if (dst_w < (1 << 10))
		dst_w = 1;
	else
		dst_w >>= 10;

	b2r2_log_info(cont->dev, "%s: dst_w=%d dst.rect.width=%d\n",
		__func__, dst_w, this->dst.rect.width);

	this->dst.win.width = min(dst_w, this->dst.rect.width);

	
	ovlp = calc_overlap(cont, this->dst.win.width,
				this->dst.rect.width, this->h_rsf, NULL);

	this->dst.dx = this->dst.win.width - ovlp;

	b2r2_log_info(cont->dev, "%s: dst.win.width=%d\n",
				__func__, this->dst.win.width);

	b2r2_log_info(cont->dev, "%s: stripe_ovlp=%d\n",
					__func__, ovlp);

	nbr_cols = calc_strip_count(this->dst.win.width, this->dst.dx,
						this->dst.rect.width, NULL);

	*node_count = copy_count * nbr_cols;

	this->type = B2R2_SCALE;

	b2r2_log_info(cont->dev, "%s exit\n", __func__);

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;

}

static int analyze_rotate(struct b2r2_node_split_job *this,
		const struct b2r2_blt_request *req, u32 *node_count,
		u32 *buf_count)
{
	int ret;
	u32 nodes_per_tile;
	struct b2r2_control *cont = req->instance->control;

	
	ret = analyze_fmt_conv(cont, &this->src, &this->dst, &this->ivmx,
			&nodes_per_tile, this->fullrange);
	if (ret < 0)
		goto error;

	this->type = B2R2_ROTATE;

	/* The rotated stripes are written to the destination bottom-up */
	if (this->dst.vso == B2R2_TY_VSO_TOP_TO_BOTTOM)
		this->dst.vso = B2R2_TY_VSO_BOTTOM_TO_TOP;
	else
		this->dst.vso = B2R2_TY_VSO_TOP_TO_BOTTOM;

	memcpy(&this->dst.win, &this->dst.rect, sizeof(this->dst.win));

	this->dst.win.height = min(this->dst.win.height, B2R2_ROTATE_MAX_WIDTH);

	if (this->dst.win.width > 16)
		this->dst.win.width -= (this->dst.win.width % 16);

	
	if (this->blend) {
		struct b2r2_node_split_buf *tmp = &this->tmp_bufs[0];
		enum b2r2_blt_fmt tmp_fmt;

		if (b2r2_is_yuv_fmt(this->dst.fmt))
			tmp_fmt = B2R2_BLT_FMT_32_BIT_AYUV8888;
		else if (b2r2_is_bgr_fmt(this->dst.fmt))
			tmp_fmt = B2R2_BLT_FMT_32_BIT_ABGR8888;
		else
			tmp_fmt = B2R2_BLT_FMT_32_BIT_ARGB8888;

		setup_tmp_buf(cont, tmp, this->max_buf_size, tmp_fmt,
				this->dst.win.width, this->dst.win.height);

		tmp->tmp_buf_index = 1;

		tmp->vso = B2R2_TY_VSO_BOTTOM_TO_TOP;

		this->dst.win.width = tmp->rect.width;
		this->dst.win.height = tmp->rect.height;

		memcpy(&tmp->win, &tmp->rect, sizeof(tmp->win));

		*buf_count = 1;
		this->work_bufs[0].size = tmp->pitch * tmp->height;

		nodes_per_tile++;
	}

	
	*node_count = nodes_per_tile *
		calc_rot_count(this->src.rect.width, this->src.rect.height);

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static int analyze_scale_factors(struct b2r2_control *cont,
		struct b2r2_node_split_job *this)
{
	int ret;

	u16 hsf;
	u16 vsf;

	if (this->rotation) {
		ret = calculate_scale_factor(cont->dev, this->src.rect.width,
					this->dst.rect.height, &hsf);
		if (ret < 0)
			goto error;

		ret = calculate_scale_factor(cont->dev, this->src.rect.height,
					this->dst.rect.width, &vsf);
		if (ret < 0)
			goto error;
	} else {
		ret = calculate_scale_factor(cont->dev, this->src.rect.width,
					this->dst.rect.width, &hsf);
		if (ret < 0)
			goto error;

		ret = calculate_scale_factor(cont->dev, this->src.rect.height,
					this->dst.rect.height, &vsf);
		if (ret < 0)
			goto error;
	}

	this->h_rescale = hsf != (1 << 10);
	this->v_rescale = vsf != (1 << 10);

	this->h_rsf = hsf;
	this->v_rsf = vsf;

	b2r2_log_info(cont->dev, "%s: h_rsf=%.4x\n", __func__, this->h_rsf);
	b2r2_log_info(cont->dev, "%s: v_rsf=%.4x\n", __func__, this->v_rsf);

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static int configure_tile(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret = 0;

	struct b2r2_node *last;
	struct b2r2_node_split_buf *src = &this->src;
	struct b2r2_node_split_buf *dst = &this->dst;
	struct b2r2_node_split_buf *bg = &this->bg;

	struct b2r2_blt_rect dst_norm;
	struct b2r2_blt_rect src_norm;
	struct b2r2_blt_rect bg_norm;

	
	dst_norm.x = dst->win.x - dst->rect.x;
	dst_norm.y = dst->win.y - dst->rect.y;
	dst_norm.width = dst->win.width;
	dst_norm.height = dst->win.height;

	if (dst->vso == B2R2_TY_VSO_BOTTOM_TO_TOP) {
		
		dst_norm.y = dst->rect.height - (dst_norm.y + 1);
	}
	if (dst->hso == B2R2_TY_HSO_RIGHT_TO_LEFT) {
		
		dst_norm.x = dst->rect.width - (dst_norm.x + 1);
	}

	
	if (this->rotation) {
		src_norm.x = dst_norm.y;
		src_norm.y = dst_norm.x;
		src_norm.width = dst_norm.height;
		src_norm.height = dst_norm.width;
	} else {
		src_norm.x = dst_norm.x;
		src_norm.y = dst_norm.y;
		src_norm.width = dst_norm.width;
		src_norm.height = dst_norm.height;
	}

	
	src->win.x = src_norm.x + src->rect.x;
	src->win.y = src_norm.y + src->rect.y;
	src->win.width = src_norm.width;
	src->win.height = src_norm.height;

	
	bg_norm.x = dst->win.x - dst->rect.x;
	bg_norm.y = dst->win.y - dst->rect.y;
	bg_norm.width = dst->win.width;
	bg_norm.height = dst->win.height;

	
	bg->win.x = bg_norm.x + bg->rect.x;
	bg->win.y = bg_norm.y + bg->rect.y;
	bg->win.width = bg_norm.width;
	bg->win.height = bg_norm.height;
	bg->vso = dst->vso;
	bg->hso = dst->hso;

	
	switch (this->type) {
	case B2R2_DIRECT_FILL:
		configure_direct_fill(cont, node, this->src.color, dst, &last);
		break;

	case B2R2_DIRECT_COPY:
		configure_direct_copy(cont, node, src, dst, &last);
		break;

	case B2R2_FILL:
		ret = configure_fill(cont, node, src->color, src->fmt,
				dst, &last, this);
		break;

	case B2R2_FLIP: 
	case B2R2_COPY:
		ret = configure_copy(
			cont, node, src, dst, &last, this);
		break;

	case B2R2_ROTATE:
		{
			struct b2r2_node_split_buf *tmp = &this->tmp_bufs[0];

			if (this->blend) {
				b2r2_log_info(cont->dev, "%s: rotation + "
						"blend\n", __func__);

				tmp->win.x = 0;
				tmp->win.y = tmp->win.height - 1;
				tmp->win.width = dst->win.width;
				tmp->win.height = dst->win.height;

				
				ret = configure_rotate(cont, node, src, tmp,
						&node, NULL);
				if (ret < 0)
					goto error;

				
				ret = configure_copy(cont, node, tmp, dst,
						&last, this);
			} else {
				
				ret = configure_rotate(cont, node, src, dst,
						&last, this);
			}
		}
		break;

	case B2R2_SCALE:
		ret = configure_scale(cont, node, src, dst, this->h_rsf,
				this->v_rsf, &last, this);
		break;

	case B2R2_SCALE_AND_ROTATE:
		ret = configure_rot_scale(cont, node, &last, this);
		break;

	default:
		b2r2_log_warn(cont->dev, "%s: Unsupported request\n", __func__);
		ret = -ENOSYS;
		goto error;
		break;

	}

	if (ret < 0)
		goto error;

	
	if (this->type != B2R2_SCALE_AND_ROTATE) {

		
		do {
			if (node == NULL) {
				b2r2_log_warn(cont->dev, "%s: "
					"Internal error! Out of nodes!\n",
					__func__);
				ret = -ENOMEM;
				goto error;
			}

			if (this->blend) {
				if (this->flags & B2R2_BLT_FLAG_BG_BLEND)
					configure_bg(cont, node, bg,
							this->swap_fg_bg);
				else
					configure_bg(cont, node, dst,
							this->swap_fg_bg);
				configure_blend(cont, node, this->flags,
						this->global_alpha);
			}
			if (this->clip)
				configure_clip(cont, node, &this->clip_rect);

			node = node->next;

		} while (node != last);
	}

	
	*next = last;

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: Error!\n", __func__);
	return ret;
}

static int configure_sub_rot(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;

	struct b2r2_blt_rect src_win;
	struct b2r2_blt_rect dst_win;

	u32 y_pixels = 0;
	u32 x_pixels = 0;

	memcpy(&src_win, &src->win, sizeof(src_win));
	memcpy(&dst_win, &dst->win, sizeof(dst_win));

	b2r2_log_info(cont->dev, "%s: src_win=(%d, %d, %d, %d) "
			"dst_win=(%d, %d, %d, %d)\n", __func__,
			src_win.x, src_win.y, src_win.width, src_win.height,
			dst_win.x, dst_win.y, dst_win.width, dst_win.height);

	dst->win.height = B2R2_ROTATE_MAX_WIDTH;
	if (dst->win.width % B2R2_ROTATE_MAX_WIDTH)
		dst->win.width -= dst->win.width % B2R2_ROTATE_MAX_WIDTH;

	while (x_pixels < dst_win.width) {
		u32 src_x = src->win.x;
		u32 src_w = src->win.width;
		u32 dst_y = dst->win.y;
		u32 dst_h = dst->win.height;

		dst->win.width = min(dst->win.width, dst_win.width -
			(int)x_pixels);
		src->win.height = dst->win.width;

		b2r2_log_info(cont->dev, "%s: x_pixels=%d\n",
			__func__, x_pixels);

		while (y_pixels < dst_win.height) {
			dst->win.height = min(dst->win.height,
					dst_win.height - (int)y_pixels);
			src->win.width = dst->win.height;

			b2r2_log_info(cont->dev, "%s: y_pixels=%d\n",
				__func__, y_pixels);

			ret = configure_rotate(cont, node, src, dst, &node,
					this);
			if (ret < 0)
				goto error;

			src->win.x += (src->hso == B2R2_TY_HSO_LEFT_TO_RIGHT) ?
					src->win.width : -src->win.width;
			dst->win.y += (dst->vso == B2R2_TY_VSO_TOP_TO_BOTTOM) ?
					dst->win.height : -dst->win.height;

			y_pixels += dst->win.height;
		}

		src->win.x = src_x;
		src->win.y += (src->vso == B2R2_TY_VSO_TOP_TO_BOTTOM) ?
				src->win.height : -src->win.height;
		src->win.width = src_w;

		dst->win.x += (dst->hso == B2R2_TY_HSO_LEFT_TO_RIGHT) ?
				dst->win.width : -dst->win.width;
		dst->win.y = dst_y;
		dst->win.height = dst_h;

		x_pixels += dst->win.width;
		y_pixels = 0;

	}

	memcpy(&src->win, &src_win, sizeof(src->win));
	memcpy(&dst->win, &dst_win, sizeof(dst->win));

	*next = node;

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: error!\n", __func__);
	return ret;
}

static int configure_rot_downscale(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;

	struct b2r2_node_split_buf *src = &this->src;
	struct b2r2_node_split_buf *dst = &this->dst;
	struct b2r2_node_split_buf *tmp = &this->tmp_bufs[0];

	tmp->win.x = 0;
	tmp->win.y = 0;
	tmp->win.width = dst->win.height;
	tmp->win.height = dst->win.width;

	ret = configure_scale(cont, node, src, tmp, this->h_rsf, this->v_rsf,
			&node, this);
	if (ret < 0)
		goto error;

	ret = configure_sub_rot(cont, node, tmp, dst, &node, NULL);
	if (ret < 0)
		goto error;

	*next = node;

	return 0;

error:
	b2r2_log_info(cont->dev, "%s: error!\n", __func__);
	return ret;
}

static int configure_rot_upscale(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	
	return configure_rot_downscale(cont, node, next, this);
}

static int configure_rot_scale(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;

	bool upscale = (u32)this->h_rsf * (u32)this->v_rsf < (1 << 20);

	if (upscale)
		ret = configure_rot_upscale(cont, node, next, this);
	else
		ret = configure_rot_downscale(cont, node, next, this);

	if (ret < 0)
		goto error;

	return 0;

error:
	b2r2_log_warn(cont->dev, "%s: error!\n", __func__);
	return ret;
}

static void configure_direct_fill(
		struct b2r2_control *cont,
		struct b2r2_node *node,
		u32 color,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next)
{
	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_COLOR_FILL | B2R2_CIC_SOURCE_1;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_SOURCE_1_DIRECT_FILL;

	
	set_target(node, dst->addr, dst);

	

	
	node->node.GROUP3.B2R2_STY = b2r2_to_native_fmt(dst->fmt);
	node->node.GROUP2.B2R2_S1CF = color;
	node->node.GROUP2.B2R2_S2CF = 0;

	
	*next = node->next;
}

static void configure_direct_copy(
		struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next)
{
	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_1;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_SOURCE_1_DIRECT_COPY;

	set_direct_copy_src(&node->node.GROUP3, src->addr, src);
	set_direct_copy_target(node, dst->addr, dst);

	
	*next = node->next;
}

static int configure_fill(
		struct b2r2_control *cont,
		struct b2r2_node *node,
		u32 color,
		enum b2r2_blt_fmt fmt,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;
	struct b2r2_node *last;

	
	ret = configure_dst(cont, node, dst, &last);
	if (ret < 0)
		goto error;

	do {
		if (node == NULL) {
			b2r2_log_warn(cont->dev, "%s: "
			"Internal error! Out of nodes!\n", __func__);
			ret = -ENOMEM;
			goto error;
		}

		node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_2 |
							B2R2_CIC_COLOR_FILL;
		node->node.GROUP0.B2R2_INS |=
				B2R2_INS_SOURCE_2_COLOR_FILL_REGISTER;
		node->node.GROUP0.B2R2_ACK |= B2R2_ACK_MODE_BYPASS_S2_S3;

		node->node.GROUP2.B2R2_S1CF = 0;
		node->node.GROUP2.B2R2_S2CF = color;

		
		set_src_2(node, dst->addr, dst);
		node->node.GROUP4.B2R2_STY = b2r2_to_native_fmt(fmt);

		
		if (this != NULL && this->ivmx != NULL)
			set_ivmx(node, this->ivmx);

		if  ((dst->type == B2R2_FMT_TYPE_PLANAR) ||
				(dst->type == B2R2_FMT_TYPE_SEMI_PLANAR)) {

			node->node.GROUP0.B2R2_INS |=
				B2R2_INS_RESCALE2D_ENABLED;
			node->node.GROUP8.B2R2_FCTL =
				B2R2_FCTL_HF2D_MODE_ENABLE_RESIZER |
				B2R2_FCTL_VF2D_MODE_ENABLE_RESIZER |
				B2R2_FCTL_LUMA_HF2D_MODE_ENABLE_RESIZER |
				B2R2_FCTL_LUMA_VF2D_MODE_ENABLE_RESIZER;
			node->node.GROUP9.B2R2_RSF =
				(1 << (B2R2_RSF_HSRC_INC_SHIFT + 10)) |
				(1 << (B2R2_RSF_VSRC_INC_SHIFT + 10));
			node->node.GROUP9.B2R2_RZI =
				B2R2_RZI_DEFAULT_HNB_REPEAT |
				(2 << B2R2_RZI_VNB_REPEAT_SHIFT);

			node->node.GROUP10.B2R2_RSF =
				(1 << (B2R2_RSF_HSRC_INC_SHIFT + 10)) |
				(1 << (B2R2_RSF_VSRC_INC_SHIFT + 10));
			node->node.GROUP10.B2R2_RZI =
				B2R2_RZI_DEFAULT_HNB_REPEAT |
				(2 << B2R2_RZI_VNB_REPEAT_SHIFT);
		}

		node = node->next;

	} while (node != last);

	
	*next = node;

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static int configure_copy(
		struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;

	struct b2r2_node *last;

	
	if (this != NULL && this->swap_fg_bg) {
		
		ret = analyze_fmt_conv(cont, dst, src,
				&this->ivmx, NULL, this->fullrange);
		if (ret < 0)
			goto error;

		
		ret = analyze_fmt_conv(cont, src, dst,
				&this->ovmx, NULL, this->fullrange);
		if (ret < 0)
			goto error;
	}

	ret = configure_dst(cont, node, dst, &last);
	if (ret < 0)
		goto error;

	
	do {
		if (node == NULL) {
			b2r2_log_warn(cont->dev, "%s: "
				" Internal error! Out of nodes!\n",
				__func__);
			ret = -ENOMEM;
			goto error;
		}

		node->node.GROUP0.B2R2_ACK |= B2R2_ACK_MODE_BYPASS_S2_S3;
		if (this != NULL &&
				(this->flags & B2R2_BLT_FLAG_SOURCE_COLOR_KEY)
				!= 0) {
			u32 key_color = 0;

			node->node.GROUP0.B2R2_ACK |=
				B2R2_ACK_CKEY_SEL_SRC_AFTER_CLUT |
				B2R2_ACK_CKEY_RED_MATCH_IF_BETWEEN |
				B2R2_ACK_CKEY_GREEN_MATCH_IF_BETWEEN |
				B2R2_ACK_CKEY_BLUE_MATCH_IF_BETWEEN;
			node->node.GROUP0.B2R2_INS |= B2R2_INS_CKEY_ENABLED;
			node->node.GROUP0.B2R2_CIC |= B2R2_CIC_COLOR_KEY;

			key_color = b2r2_to_RGB888(this->flag_param, src->fmt);
			node->node.GROUP12.B2R2_KEY1 = key_color;
			node->node.GROUP12.B2R2_KEY2 = key_color;
		}

		if (this != NULL &&
				(this->flags &
				B2R2_BLT_FLAG_CLUT_COLOR_CORRECTION) != 0) {
			struct b2r2_blt_request *request =
				container_of(this, struct b2r2_blt_request,
						node_split_job);
			node->node.GROUP0.B2R2_INS |= B2R2_INS_CLUTOP_ENABLED;
			node->node.GROUP0.B2R2_CIC |= B2R2_CIC_CLUT;
			node->node.GROUP7.B2R2_CCO =
				B2R2_CCO_CLUT_COLOR_CORRECTION |
				B2R2_CCO_CLUT_UPDATE;
			node->node.GROUP7.B2R2_CML = request->clut_phys_addr;
		}
		
		configure_src(cont, node, src, this);

		node = node->next;
	} while (node != last);

	
	*next = node;

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static int configure_rotate(
		struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;

	struct b2r2_node *last;

	ret = configure_copy(cont, node, src, dst, &last, this);
	if (ret < 0)
		goto error;

	do {
		if (node == NULL) {
			b2r2_log_warn(cont->dev, "%s: "
				"Internal error! Out of nodes!\n",
				__func__);
			ret = -ENOMEM;
			goto error;
		}

		node->node.GROUP0.B2R2_INS |= B2R2_INS_ROTATION_ENABLED;

		b2r2_log_debug(cont->dev, "%s:\n"
				"\tB2R2_TXY:  %.8x\tB2R2_TSZ:  %.8x\n"
				"\tB2R2_S1XY: %.8x\tB2R2_S1SZ: %.8x\n"
				"\tB2R2_S2XY: %.8x\tB2R2_S2SZ: %.8x\n"
				"\tB2R2_S3XY: %.8x\tB2R2_S3SZ: %.8x\n"
				"-----------------------------------\n",
				__func__, node->node.GROUP1.B2R2_TXY,
				node->node.GROUP1.B2R2_TSZ,
				node->node.GROUP3.B2R2_SXY,
				node->node.GROUP3.B2R2_SSZ,
				node->node.GROUP4.B2R2_SXY,
				node->node.GROUP4.B2R2_SSZ,
				node->node.GROUP5.B2R2_SXY,
				node->node.GROUP5.B2R2_SSZ);

		node = node->next;

	} while (node != last);

	
	*next = node;

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: error!\n", __func__);
	return ret;
}

static int configure_scale(
		struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_buf *dst,
		u16 h_rsf, u16 v_rsf,
		struct b2r2_node **next,
		struct b2r2_node_split_job *this)
{
	int ret;

	struct b2r2_node *last;

	struct b2r2_filter_spec *hf = NULL;
	struct b2r2_filter_spec *vf = NULL;

	u32 fctl = 0;
	u32 rsf = 0;
	u32 rzi = 0;
	u32 hsrc_init = 0;
	u32 vsrc_init = 0;
	u32 hfp = 0;
	u32 vfp = 0;

	u16 luma_h_rsf = h_rsf;
	u16 luma_v_rsf = v_rsf;

	struct b2r2_filter_spec *luma_hf = NULL;
	struct b2r2_filter_spec *luma_vf = NULL;

	u32 luma_fctl = 0;
	u32 luma_rsf = 0;
	u32 luma_rzi = 0;
	u32 luma_hsrc_init = 0;
	u32 luma_vsrc_init = 0;
	u32 luma_hfp = 0;
	u32 luma_vfp = 0;

	s32 src_x;
	s32 src_y;
	s32 src_w;
	s32 src_h;

	bool upsample;
	bool downsample;

	struct b2r2_blt_rect tmp_win = src->win;
	bool src_raster = src->type == B2R2_FMT_TYPE_RASTER;
	bool dst_raster = dst->type == B2R2_FMT_TYPE_RASTER;

	
	src_x = inv_rescale(src->win.x - src->rect.x, luma_h_rsf);
	src_y = inv_rescale(src->win.y - src->rect.y, luma_v_rsf);
	src_w = inv_rescale(src->win.width, luma_h_rsf);
	src_h = inv_rescale(src->win.height, luma_v_rsf);

	
	src->win.x = (src_x >> 10) + src->rect.x;
	src->win.y = (src_y >> 10) + src->rect.y;

	src->win.width = ((src_x & 0x3ff) + src_w + 0x3ff) >> 10;
	src->win.height = ((src_y & 0x3ff) + src_h + 0x3ff) >> 10;

	luma_hsrc_init = src_x & 0x3ff;
	luma_vsrc_init = src_y & 0x3ff;

	
	upsample = !src_raster && !b2r2_is_yuv444_fmt(src->fmt);
	if (upsample) {
		h_rsf /= 2;

		if (b2r2_is_yuv420_fmt(src->fmt) ||
				b2r2_is_yvu420_fmt(src->fmt))
			v_rsf /= 2;
	}

	
	downsample = !dst_raster && !b2r2_is_yuv444_fmt(dst->fmt);
	if (downsample) {
		h_rsf *= 2;

		if (b2r2_is_yuv420_fmt(dst->fmt) ||
				b2r2_is_yvu420_fmt(dst->fmt))
			v_rsf *= 2;
	}

	src_x = inv_rescale(tmp_win.x - src->rect.x, h_rsf);
	src_y = inv_rescale(tmp_win.y - src->rect.y, v_rsf);
	hsrc_init = src_x & 0x3ff;
	vsrc_init = src_y & 0x3ff;

	
	fctl = B2R2_FCTL_HF2D_MODE_ENABLE_RESIZER |
			B2R2_FCTL_VF2D_MODE_ENABLE_RESIZER;
	luma_fctl = B2R2_FCTL_LUMA_HF2D_MODE_ENABLE_RESIZER |
			B2R2_FCTL_LUMA_VF2D_MODE_ENABLE_RESIZER;

	rsf =  (h_rsf << B2R2_RSF_HSRC_INC_SHIFT) |
			(v_rsf << B2R2_RSF_VSRC_INC_SHIFT);
	luma_rsf = (luma_h_rsf << B2R2_RSF_HSRC_INC_SHIFT) |
			(luma_v_rsf << B2R2_RSF_VSRC_INC_SHIFT);

	rzi = B2R2_RZI_DEFAULT_HNB_REPEAT |
			(2 << B2R2_RZI_VNB_REPEAT_SHIFT) |
			(hsrc_init << B2R2_RZI_HSRC_INIT_SHIFT) |
			(vsrc_init << B2R2_RZI_VSRC_INIT_SHIFT);
	luma_rzi = B2R2_RZI_DEFAULT_HNB_REPEAT |
			(2 << B2R2_RZI_VNB_REPEAT_SHIFT) |
			(luma_hsrc_init << B2R2_RZI_HSRC_INIT_SHIFT) |
			(luma_vsrc_init << B2R2_RZI_VSRC_INIT_SHIFT);

	if (luma_h_rsf != (1 << 10)) {
		hf = b2r2_filter_find(h_rsf);
		luma_hf = b2r2_filter_find(luma_h_rsf);
	}
	if (luma_v_rsf != (1 << 10)) {
		vf = b2r2_filter_find(v_rsf);
		luma_vf = b2r2_filter_find(luma_v_rsf);
	}

	if (hf) {
		fctl |= B2R2_FCTL_HF2D_MODE_ENABLE_COLOR_CHANNEL_FILTER;
		hfp = hf->h_coeffs_phys_addr;
	}

	if (vf) {
		fctl |= B2R2_FCTL_VF2D_MODE_ENABLE_COLOR_CHANNEL_FILTER;
		vfp = vf->v_coeffs_phys_addr;
	}

	if (luma_hf) {
		luma_fctl |= B2R2_FCTL_LUMA_HF2D_MODE_ENABLE_FILTER;
		luma_hfp = luma_hf->h_coeffs_phys_addr;
	}

	if (luma_vf) {
		luma_fctl |= B2R2_FCTL_LUMA_VF2D_MODE_ENABLE_FILTER;
		luma_vfp = luma_vf->v_coeffs_phys_addr;
	}

	ret = configure_copy(cont, node, src, dst, &last, this);
	if (ret < 0)
		goto error;

	do {
		bool chroma_rescale =
				(h_rsf != (1 << 10)) || (v_rsf != (1 << 10));
		bool luma_rescale =
				(luma_h_rsf != (1 << 10)) ||
				(luma_v_rsf != (1 << 10));
		bool dst_chroma = node->node.GROUP1.B2R2_TTY &
				B2R2_TTY_CHROMA_NOT_LUMA;
		bool dst_luma = !dst_chroma;

		if (node == NULL) {
			b2r2_log_warn(cont->dev, "%s: Internal error! Out "
					"of nodes!\n", __func__);
			ret = -ENOMEM;
			goto error;
		}

		node->node.GROUP0.B2R2_CIC |= B2R2_CIC_FILTER_CONTROL;


		if (!src_raster || (chroma_rescale &&
				(dst_raster || dst_chroma))) {
			
			node->node.GROUP0.B2R2_INS |=
					B2R2_INS_RESCALE2D_ENABLED;
			node->node.GROUP0.B2R2_CIC |= B2R2_CIC_RESIZE_CHROMA;
			node->node.GROUP8.B2R2_FCTL |= fctl;

			node->node.GROUP9.B2R2_RSF = rsf;
			node->node.GROUP9.B2R2_RZI = rzi;
			node->node.GROUP9.B2R2_HFP = hfp;
			node->node.GROUP9.B2R2_VFP = vfp;
		}

		if (!src_raster || (luma_rescale &&
				(dst_raster || dst_luma))) {
			
			node->node.GROUP0.B2R2_INS |=
					B2R2_INS_RESCALE2D_ENABLED;
			node->node.GROUP0.B2R2_CIC |= B2R2_CIC_RESIZE_LUMA;
			node->node.GROUP8.B2R2_FCTL |= luma_fctl;

			node->node.GROUP10.B2R2_RSF = luma_rsf;
			node->node.GROUP10.B2R2_RZI = luma_rzi;
			node->node.GROUP10.B2R2_HFP = luma_hfp;
			node->node.GROUP10.B2R2_VFP = luma_vfp;
			if (src_raster) {
				
				node->node.GROUP0.B2R2_CIC |=
					B2R2_CIC_RESIZE_CHROMA;
				node->node.GROUP8.B2R2_FCTL |= fctl;
				node->node.GROUP9.B2R2_RSF = luma_rsf;
				node->node.GROUP9.B2R2_RZI = luma_rzi;
				node->node.GROUP9.B2R2_HFP = luma_hfp;
				node->node.GROUP9.B2R2_VFP = luma_vfp;
			}
		}

		b2r2_log_info(cont->dev, "%s:\n"
				"\tB2R2_TXY:  %.8x\tB2R2_TSZ:  %.8x\n"
				"\tB2R2_S1XY: %.8x\tB2R2_S1SZ: %.8x\n"
				"\tB2R2_S2XY: %.8x\tB2R2_S2SZ: %.8x\n"
				"\tB2R2_S3XY: %.8x\tB2R2_S3SZ: %.8x\n"
				"----------------------------------\n",
				__func__, node->node.GROUP1.B2R2_TXY,
				node->node.GROUP1.B2R2_TSZ,
				node->node.GROUP3.B2R2_SXY,
				node->node.GROUP3.B2R2_SSZ,
				node->node.GROUP4.B2R2_SXY,
				node->node.GROUP4.B2R2_SSZ,
				node->node.GROUP5.B2R2_SXY,
				node->node.GROUP5.B2R2_SSZ);

		node = node->next;

	} while (node != last);



	
	*next = node;

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;
}

static void configure_src(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *src,
		struct b2r2_node_split_job *this)
{
	struct b2r2_node_split_buf tmp_buf;

	b2r2_log_info(cont->dev,
			"%s: src.win=(%d, %d, %d, %d)\n", __func__,
			src->win.x, src->win.y, src->win.width,
			src->win.height);

	
	switch (src->type) {
	case B2R2_FMT_TYPE_RASTER:
		if (this != NULL && this->swap_fg_bg)
			set_src_1(node, src->addr, src);
		else
			set_src_2(node, src->addr, src);
		break;
	case B2R2_FMT_TYPE_SEMI_PLANAR:
		memcpy(&tmp_buf, src, sizeof(tmp_buf));

		if (!b2r2_is_yuv444_fmt(src->fmt)) {
			tmp_buf.win.x >>= 1;
			tmp_buf.win.width = (tmp_buf.win.width + 1) / 2;

			if (b2r2_is_yuv420_fmt(src->fmt) ||
					b2r2_is_yvu420_fmt(src->fmt)) {
				tmp_buf.win.height =
						(tmp_buf.win.height + 1) / 2;
				tmp_buf.win.y >>= 1;
			}
		}

		set_src_3(node, src->addr, src);
		set_src_2(node, tmp_buf.chroma_addr, &tmp_buf);
		break;
	case B2R2_FMT_TYPE_PLANAR:
		memcpy(&tmp_buf, src, sizeof(tmp_buf));

		if (!b2r2_is_yuv444_fmt(src->fmt)) {
			tmp_buf.pitch = b2r2_get_chroma_pitch(src->pitch,
				src->fmt);

			
			tmp_buf.win.x >>= 1;
			tmp_buf.win.width = (tmp_buf.win.width + 1) / 2;

			if (b2r2_is_yuv420_fmt(src->fmt) ||
					b2r2_is_yvu420_fmt(src->fmt)) {
				tmp_buf.win.height =
						(tmp_buf.win.height + 1) / 2;
				tmp_buf.win.y >>= 1;
			}
		}

		set_src_3(node, src->addr, src);
		if (b2r2_is_yvu_fmt(src->fmt)) {
			set_src_1(node, tmp_buf.chroma_addr, &tmp_buf);
			set_src_2(node, tmp_buf.chroma_cr_addr, &tmp_buf);
		} else {
			set_src_2(node, tmp_buf.chroma_addr, &tmp_buf);
			set_src_1(node, tmp_buf.chroma_cr_addr, &tmp_buf);
		}

		break;
	default:
		
		BUG_ON(1);
		break;
	}

	
	if (this != NULL && this->ivmx != NULL)
		set_ivmx(node, this->ivmx);

	if (this != NULL && this->ovmx != NULL)
		set_ovmx(node, this->ovmx);
}

/**
 * configure_bg() - configures a background for the given node
 *
 * @cont         - the b2r2 core control
 * @node         - the node to configure
 * @bg           - the background buffer
 * @swap_fg_bg   - if true, fg will be on s1 instead of s2
 *
 * This operation will not consume any nodes.
 *
 * NOTE: This method should be called _AFTER_ the destination has been
 *       configured.
 *
 * WARNING: Take care when using this with semi-planar or planar sources since
 *          either S1 or S2 will be overwritten!
 */
static void configure_bg(struct b2r2_control *cont,
		struct b2r2_node *node,
		struct b2r2_node_split_buf *bg, bool swap_fg_bg)
{
	b2r2_log_info(cont->dev,
			"%s: bg.win=(%d, %d, %d, %d)\n", __func__,
			bg->win.x, bg->win.y, bg->win.width,
			bg->win.height);

	
	switch (bg->type) {
	case B2R2_FMT_TYPE_RASTER:
		if (swap_fg_bg) {
			node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_2;
			node->node.GROUP0.B2R2_INS |=
				B2R2_INS_SOURCE_2_FETCH_FROM_MEM;
			node->node.GROUP0.B2R2_ACK |= B2R2_ACK_SWAP_FG_BG;

			set_src(&node->node.GROUP4, bg->addr, bg);
		} else {
			node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_1;
			node->node.GROUP0.B2R2_INS |=
				B2R2_INS_SOURCE_1_FETCH_FROM_MEM;

			set_src(&node->node.GROUP3, bg->addr, bg);
		}
		break;
	default:
		
		BUG_ON(1);
		break;
	}
}

static int configure_dst(struct b2r2_control *cont, struct b2r2_node *node,
		struct b2r2_node_split_buf *dst, struct b2r2_node **next)
{
	int ret;
	int nbr_planes = 1;
	int i;

	struct b2r2_node_split_buf dst_planes[3];

	b2r2_log_info(cont->dev,
		"%s: dst.win=(%d, %d, %d, %d)\n", __func__,
		dst->win.x, dst->win.y, dst->win.width,
		dst->win.height);

	memcpy(&dst_planes[0], dst, sizeof(dst_planes[0]));

	if (dst->type != B2R2_FMT_TYPE_RASTER) {
		
		nbr_planes = 2;

		memcpy(&dst_planes[1], dst, sizeof(dst_planes[1]));

		dst_planes[1].addr = dst->chroma_addr;
		dst_planes[1].plane_selection = B2R2_TTY_CHROMA_NOT_LUMA;

		if (!b2r2_is_yuv444_fmt(dst->fmt)) {
			
			dst_planes[1].win.x /= 2;
			dst_planes[1].win.width =
				(dst_planes[1].win.width + 1) / 2;

			if (b2r2_is_yuv420_fmt(dst->fmt) ||
					b2r2_is_yvu420_fmt(dst->fmt)) {
				dst_planes[1].win.y /= 2;
				dst_planes[1].win.height =
					(dst_planes[1].win.height + 1) / 2;
			}
		}

		if (dst->type == B2R2_FMT_TYPE_PLANAR) {
			
			nbr_planes = 3;

			dst_planes[1].pitch = b2r2_get_chroma_pitch(
				dst->pitch, dst->fmt);

			memcpy(&dst_planes[2], &dst_planes[1],
				sizeof(dst_planes[2]));

			dst_planes[2].addr = dst->chroma_cr_addr;

			dst_planes[2].chroma_selection = B2R2_TTY_CB_NOT_CR;

			
			if (b2r2_is_yvu420_fmt(dst->fmt)) {
				dst_planes[2].addr = dst->chroma_addr;
				dst_planes[1].addr = dst->chroma_cr_addr;
			}
		}

	}

	
	for (i = 0; i < nbr_planes; i++) {

		if (node == NULL) {
			b2r2_log_warn(cont->dev, "%s: "
				"Internal error! Out of nodes!\n", __func__);
			ret = -ENOMEM;
			goto error;
		}

		if ((node->node.GROUP3.B2R2_STY & B2R2_NATIVE_YUV) &&
				(nbr_planes > 1)) {
			if (i != 0) {
				node->node.GROUP4.B2R2_STY |=
					B2R2_S3TY_ENABLE_BLANK_ACCESS;
			}
			if (i != 1) {
				node->node.GROUP0.B2R2_INS &=
					~B2R2_INS_SOURCE_2_FETCH_FROM_MEM;
				node->node.GROUP0.B2R2_INS |=
					B2R2_INS_SOURCE_2_COLOR_FILL_REGISTER;
			}
			if (i != 2) {
				node->node.GROUP0.B2R2_INS &=
					~B2R2_INS_SOURCE_1_FETCH_FROM_MEM;
				node->node.GROUP0.B2R2_INS |=
					B2R2_INS_SOURCE_1_COLOR_FILL_REGISTER;
			}
		} else if ((node->node.GROUP3.B2R2_STY &
					(B2R2_NATIVE_YCBCR42X_MBN |
						B2R2_NATIVE_YCBCR42X_R2B)) &&
				(nbr_planes > 1)) {
			if (i != 0) {
				node->node.GROUP4.B2R2_STY |=
					B2R2_S3TY_ENABLE_BLANK_ACCESS;
			}
		}

		set_target(node, dst_planes[i].addr, &dst_planes[i]);

		node = node->next;
	}

	
	*next = node;

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;

}

/**
 * configure_blend() - configures the given node for alpha blending
 *
 * @cont         - the b2r2 core control
 * @node         - the node to configure
 * @flags        - the flags passed in the blt_request
 * @global_alpha - the global alpha to use (if enabled in flags)
 *
 * This operation will not consume any nodes.
 *
 * NOTE: This method should be called _AFTER_ the destination has been
 *       configured.
 *
 * WARNING: Take care when using this with semi-planar or planar sources since
 *          either S1 or S2 will be overwritten!
 */
static void configure_blend(struct b2r2_control *cont,
		struct b2r2_node *node, u32 flags, u32 global_alpha)
{
	node->node.GROUP0.B2R2_ACK &= ~(B2R2_ACK_MODE_BYPASS_S2_S3);

	
	if ((flags & B2R2_BLT_FLAG_SRC_IS_NOT_PREMULT) != 0)
		node->node.GROUP0.B2R2_ACK |= B2R2_ACK_MODE_BLEND_NOT_PREMULT;
	else
		node->node.GROUP0.B2R2_ACK |= B2R2_ACK_MODE_BLEND_PREMULT;

	
	if (flags & B2R2_BLT_FLAG_GLOBAL_ALPHA_BLEND) {

		
		global_alpha = (global_alpha*128)/255;

		node->node.GROUP0.B2R2_ACK |=
			global_alpha <<	B2R2_ACK_GALPHA_ROPID_SHIFT;
	} else {
		node->node.GROUP0.B2R2_ACK |=
			(128 << B2R2_ACK_GALPHA_ROPID_SHIFT);
	}
}

static void configure_clip(struct b2r2_control *cont, struct b2r2_node *node,
		struct b2r2_blt_rect *clip_rect)
{
	s32 l = clip_rect->x;
	s32 r = clip_rect->x + clip_rect->width - 1;
	s32 t = clip_rect->y;
	s32 b = clip_rect->y + clip_rect->height - 1;

	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_CLIP_WINDOW;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_RECT_CLIP_ENABLED;

	
	node->node.GROUP6.B2R2_CWO =
			((t & 0x7FFF) << B2R2_CWO_Y_SHIFT) |
			((l & 0x7FFF) << B2R2_CWO_X_SHIFT);
	node->node.GROUP6.B2R2_CWS =
			((b & 0x7FFF) << B2R2_CWO_Y_SHIFT) |
			((r & 0x7FFF) << B2R2_CWO_X_SHIFT);
}

static void set_buf(struct b2r2_control *cont,
		struct b2r2_node_split_buf *buf,
		u32 addr,
		const struct b2r2_blt_img *img,
		const struct b2r2_blt_rect *rect,
		bool color_fill,
		u32 color)
{
	memset(buf, 0, sizeof(*buf));

	buf->fmt = img->fmt;
	buf->type = b2r2_get_fmt_type(img->fmt);

	if (color_fill) {
		buf->type = B2R2_FMT_TYPE_RASTER;
		buf->color = color;
	} else {
		buf->addr = addr;

		buf->alpha_range = b2r2_get_alpha_range(img->fmt);

		if (img->pitch == 0)
			buf->pitch = b2r2_fmt_byte_pitch(img->fmt, img->width);
		else
			buf->pitch = img->pitch;

		buf->height = img->height;
		buf->width = img->width;

		switch (buf->type) {
		case B2R2_FMT_TYPE_SEMI_PLANAR:
			b2r2_get_cb_cr_addr(buf->addr, buf->pitch, buf->height,
				buf->fmt, &buf->chroma_addr,
				&buf->chroma_addr);
			break;
		case B2R2_FMT_TYPE_PLANAR:
			b2r2_get_cb_cr_addr(buf->addr, buf->pitch, buf->height,
				buf->fmt, &buf->chroma_addr,
				&buf->chroma_cr_addr);
			break;
		default:
			break;
		}

		memcpy(&buf->rect, rect, sizeof(buf->rect));
	}
}

static int setup_tmp_buf(struct b2r2_control *cont,
		struct b2r2_node_split_buf *tmp,
		u32 max_size,
		enum b2r2_blt_fmt pref_fmt,
		u32 pref_width,
		u32 pref_height)
{
	int ret;

	enum b2r2_blt_fmt fmt;

	u32 width;
	u32 height;
	u32 pitch;
	u32 size;

	
	if (b2r2_is_rgb_fmt(pref_fmt)) {
		fmt = B2R2_BLT_FMT_32_BIT_ARGB8888;
	} else if (b2r2_is_bgr_fmt(pref_fmt)) {
		fmt = B2R2_BLT_FMT_32_BIT_ABGR8888;
	} else if (b2r2_is_yuv_fmt(pref_fmt)) {
		fmt = B2R2_BLT_FMT_32_BIT_AYUV8888;
	} else {
		
		b2r2_log_warn(cont->dev, "%s: "
			"Cannot create tmp buf from this fmt (%d)\n",
			__func__, pref_fmt);
		ret = -EINVAL;
		goto error;
	}

	
	width = pref_width;
	height = pref_height;
	pitch = b2r2_fmt_byte_pitch(fmt, width);
	size = pitch * height;

	if (size > max_size) {
		
		width = min(width, (u32) B2R2_RESCALE_MAX_WIDTH);
		pitch = b2r2_fmt_byte_pitch(fmt, width);
		height = min(height, max_size / pitch);
		size = pitch * height;
	}

	
	if (height == 0) {
		b2r2_log_warn(cont->dev, "%s: Not enough tmp mem!\n",
			__func__);
		ret = -ENOMEM;
		goto error;
	}

	memset(tmp, 0, sizeof(*tmp));

	tmp->fmt = fmt;
	tmp->type = B2R2_FMT_TYPE_RASTER;
	tmp->height = height;
	tmp->width = width;
	tmp->pitch = pitch;

	tmp->rect.width = width;
	tmp->rect.height = tmp->height;
	tmp->alpha_range = B2R2_TY_ALPHA_RANGE_255;

	return 0;
error:
	b2r2_log_warn(cont->dev, "%s: Exit...\n", __func__);
	return ret;

}

static bool is_transform(const struct b2r2_blt_request *req)
{
	return (req->user_req.transform != B2R2_BLT_TRANSFORM_NONE) ||
			(req->user_req.src_rect.width !=
				req->user_req.dst_rect.width) ||
			(req->user_req.src_rect.height !=
				req->user_req.dst_rect.height);
}

static s32 rescale(struct b2r2_control *cont, s32 dim, u16 sf)
{
	b2r2_log_info(cont->dev, "%s\n", __func__);

	if (sf == 0) {
		b2r2_log_err(cont->dev, "%s: Scale factor is 0!\n", __func__);
		BUG_ON(1);
	}

	return (dim << 20) / sf;
}

static s32 inv_rescale(s32 dim, u16 sf)
{
	if (sf == 0)
		return dim;

	return dim * sf;
}

static void set_target(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	s32 l;
	s32 r;
	s32 t;
	s32 b;

	if (buf->tmp_buf_index)
		node->dst_tmp_index = buf->tmp_buf_index;

	node->node.GROUP1.B2R2_TBA = addr;
	node->node.GROUP1.B2R2_TTY = buf->pitch | b2r2_to_native_fmt(buf->fmt) |
			buf->alpha_range | buf->chroma_selection | buf->hso |
			buf->vso | buf->dither | buf->plane_selection;

	if (buf->fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
			buf->fmt == B2R2_BLT_FMT_32_BIT_VUYA8888 ||
			buf->fmt == B2R2_BLT_FMT_YUV420_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YUV422_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YVU420_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YVU422_PACKED_SEMI_PLANAR)
		node->node.GROUP1.B2R2_TTY |= B2R2_TY_ENDIAN_BIG_NOT_LITTLE;

	node->node.GROUP1.B2R2_TSZ =
			((buf->win.width & 0xfff) << B2R2_SZ_WIDTH_SHIFT) |
			((buf->win.height & 0xfff) << B2R2_SZ_HEIGHT_SHIFT);
	node->node.GROUP1.B2R2_TXY =
			((buf->win.x & 0xffff) << B2R2_XY_X_SHIFT) |
			((buf->win.y & 0xffff) << B2R2_XY_Y_SHIFT);

	
	if (buf->vso == B2R2_TY_VSO_BOTTOM_TO_TOP)
		t = buf->win.y - (buf->win.height - 1);
	else
		t = buf->win.y;

	if (buf->hso == B2R2_TY_HSO_RIGHT_TO_LEFT)
		l = buf->win.x - (buf->win.width - 1);
	else
		l = buf->win.x;

	r = l + buf->win.width;
	b = t + buf->win.height;

	
	if ((l < 0) || (r > buf->width) || (t < 0) || (b > buf->height)) {
		
		l = max(l, 0);
		r = min(r, (s32) buf->width) - 1;
		t = max(t, 0);
		b = min(b, (s32) buf->height) - 1;

		node->node.GROUP0.B2R2_CIC |= B2R2_CIC_CLIP_WINDOW;
		node->node.GROUP0.B2R2_INS |= B2R2_INS_RECT_CLIP_ENABLED;
		node->node.GROUP6.B2R2_CWO =
			((l & 0x7FFF) << B2R2_CWS_X_SHIFT) |
			((t & 0x7FFF) << B2R2_CWS_Y_SHIFT);
		node->node.GROUP6.B2R2_CWS =
			((r & 0x7FFF) << B2R2_CWO_X_SHIFT) |
			((b & 0x7FFF) << B2R2_CWO_Y_SHIFT);
	}

}

static void set_direct_copy_target(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	s32 l;
	s32 r;
	s32 t;
	s32 b;

	if (buf->tmp_buf_index)
		node->dst_tmp_index = buf->tmp_buf_index;

	node->node.GROUP1.B2R2_TBA = addr;
	node->node.GROUP1.B2R2_TTY = buf->pitch |
			b2r2_to_direct_copy_native_fmt(buf->fmt) |
			buf->alpha_range | buf->hso | buf->vso;

	node->node.GROUP1.B2R2_TSZ =
			((buf->win.width & 0xfff) << B2R2_SZ_WIDTH_SHIFT) |
			((buf->win.height & 0xfff) << B2R2_SZ_HEIGHT_SHIFT);
	node->node.GROUP1.B2R2_TXY =
			((buf->win.x & 0xffff) << B2R2_XY_X_SHIFT) |
			((buf->win.y & 0xffff) << B2R2_XY_Y_SHIFT);

	
	if (buf->vso == B2R2_TY_VSO_BOTTOM_TO_TOP)
		t = buf->win.y - (buf->win.height - 1);
	else
		t = buf->win.y;

	if (buf->hso == B2R2_TY_HSO_RIGHT_TO_LEFT)
		l = buf->win.x - (buf->win.width - 1);
	else
		l = buf->win.x;

	r = l + buf->win.width;
	b = t + buf->win.height;

	
	if ((l < 0) || (r > buf->width) || (t < 0) || (b > buf->height)) {
		
		l = max(l, 0);
		r = min(r, (s32) buf->width) - 1;
		t = max(t, 0);
		b = min(b, (s32) buf->height) - 1;

		node->node.GROUP0.B2R2_CIC |= B2R2_CIC_CLIP_WINDOW;
		node->node.GROUP0.B2R2_INS |= B2R2_INS_RECT_CLIP_ENABLED;
		node->node.GROUP6.B2R2_CWO =
			((l & 0x7FFF) << B2R2_CWS_X_SHIFT) |
			((t & 0x7FFF) << B2R2_CWS_Y_SHIFT);
		node->node.GROUP6.B2R2_CWS =
			((r & 0x7FFF) << B2R2_CWO_X_SHIFT) |
			((b & 0x7FFF) << B2R2_CWO_Y_SHIFT);
	}

}

static void set_direct_copy_src(struct b2r2_src_config *src, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	src->B2R2_SBA = addr;
	src->B2R2_STY = buf->pitch |
			b2r2_to_direct_copy_native_fmt(buf->fmt) |
			buf->alpha_range | buf->hso | buf->vso;

	src->B2R2_SSZ =
			((buf->win.width & 0xfff) << B2R2_SZ_WIDTH_SHIFT) |
			((buf->win.height & 0xfff) << B2R2_SZ_HEIGHT_SHIFT);
	src->B2R2_SXY =
			((buf->win.x & 0xffff) << B2R2_XY_X_SHIFT) |
			((buf->win.y & 0xffff) << B2R2_XY_Y_SHIFT);

}
static void set_src(struct b2r2_src_config *src, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	src->B2R2_SBA = addr;
	src->B2R2_STY = buf->pitch | b2r2_to_native_fmt(buf->fmt) |
			buf->alpha_range | buf->hso | buf->vso;

	if (buf->fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
			buf->fmt == B2R2_BLT_FMT_32_BIT_VUYA8888 ||
			buf->fmt == B2R2_BLT_FMT_YUV420_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YUV422_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YVU420_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YVU422_PACKED_SEMI_PLANAR)
		src->B2R2_STY |= B2R2_TY_ENDIAN_BIG_NOT_LITTLE;

	src->B2R2_SSZ = ((buf->win.width & 0xfff) << B2R2_SZ_WIDTH_SHIFT) |
			((buf->win.height & 0xfff) << B2R2_SZ_HEIGHT_SHIFT);
	src->B2R2_SXY = ((buf->win.x & 0xffff) << B2R2_XY_X_SHIFT) |
			((buf->win.y & 0xffff) << B2R2_XY_Y_SHIFT);

}

static void set_src_1(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	if (buf->tmp_buf_index)
		node->src_tmp_index = buf->tmp_buf_index;

	node->src_index = 1;

	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_1;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_SOURCE_1_FETCH_FROM_MEM;

	node->node.GROUP3.B2R2_SBA = addr;
	node->node.GROUP3.B2R2_STY = buf->pitch | b2r2_to_native_fmt(buf->fmt) |
			buf->alpha_range | buf->hso | buf->vso;

	if (buf->fmt == B2R2_BLT_FMT_24_BIT_VUY888 ||
			buf->fmt == B2R2_BLT_FMT_32_BIT_VUYA8888 ||
			buf->fmt == B2R2_BLT_FMT_YUV420_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YUV422_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YVU420_PACKED_SEMI_PLANAR ||
			buf->fmt == B2R2_BLT_FMT_YVU422_PACKED_SEMI_PLANAR)
		node->node.GROUP3.B2R2_STY |= B2R2_TY_ENDIAN_BIG_NOT_LITTLE;

	node->node.GROUP3.B2R2_SXY =
			((buf->win.x & 0xffff) << B2R2_XY_X_SHIFT) |
			((buf->win.y & 0xffff) << B2R2_XY_Y_SHIFT);

	
}

static void set_src_2(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	if (buf->tmp_buf_index)
		node->src_tmp_index = buf->tmp_buf_index;

	node->src_index = 2;

	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_2;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_SOURCE_2_FETCH_FROM_MEM;

	set_src(&node->node.GROUP4, addr, buf);
}

static void set_src_3(struct b2r2_node *node, u32 addr,
		struct b2r2_node_split_buf *buf)
{
	if (buf->tmp_buf_index)
		node->src_tmp_index = buf->tmp_buf_index;

	node->src_index = 3;

	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_SOURCE_3;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_SOURCE_3_FETCH_FROM_MEM;

	set_src(&node->node.GROUP5, addr, buf);
}

static void set_ivmx(struct b2r2_node *node, const u32 *vmx_values)
{
	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_IVMX;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_IVMX_ENABLED;

	node->node.GROUP15.B2R2_VMX0 = vmx_values[0];
	node->node.GROUP15.B2R2_VMX1 = vmx_values[1];
	node->node.GROUP15.B2R2_VMX2 = vmx_values[2];
	node->node.GROUP15.B2R2_VMX3 = vmx_values[3];
}

static void set_ovmx(struct b2r2_node *node, const u32 *vmx_values)
{
	node->node.GROUP0.B2R2_CIC |= B2R2_CIC_OVMX;
	node->node.GROUP0.B2R2_INS |= B2R2_INS_OVMX_ENABLED;

	node->node.GROUP16.B2R2_VMX0 = vmx_values[0];
	node->node.GROUP16.B2R2_VMX1 = vmx_values[1];
	node->node.GROUP16.B2R2_VMX2 = vmx_values[2];
	node->node.GROUP16.B2R2_VMX3 = vmx_values[3];
}

static void reset_nodes(struct b2r2_node *node)
{
	while (node != NULL) {
		memset(&node->node, 0, sizeof(node->node));

		node->src_tmp_index = 0;
		node->dst_tmp_index = 0;

		
		node->node.GROUP0.B2R2_CIC = 0x7ffff;

		if (node->next != NULL)
			node->node.GROUP0.B2R2_NIP =
					node->next->physical_address;
		node = node->next;
	}
}

int b2r2_node_split_init(struct b2r2_control *cont)
{
	return 0;
}

void b2r2_node_split_exit(struct b2r2_control *cont)
{

}
