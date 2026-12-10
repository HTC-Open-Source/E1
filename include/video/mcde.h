/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * ST-Ericsson MCDE base driver
 *
 * Author: Marcus Lorentzon <marcus.xm.lorentzon@stericsson.com>
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */
#ifndef __MCDE__H__
#define __MCDE__H__


#include "nova_dsilink.h"


enum mcde_port_type {
	MCDE_PORTTYPE_DSI = 0,
	MCDE_PORTTYPE_DPI = 1,
};

enum mcde_port_mode {
	MCDE_PORTMODE_CMD = 0,
	MCDE_PORTMODE_VID = 1,
};

enum mcde_fifo {
	MCDE_FIFO_A  = 0,
	MCDE_FIFO_B  = 1,
	MCDE_FIFO_C0 = 2,
	MCDE_FIFO_C1 = 3,
};

enum mcde_chnl {
	MCDE_CHNL_A  = 0,
	MCDE_CHNL_B  = 1,
	MCDE_CHNL_C0 = 2,
	MCDE_CHNL_C1 = 3,
};

enum mcde_sync_src {
	MCDE_SYNCSRC_OFF = 0, 
	MCDE_SYNCSRC_TE0 = 1, 
	MCDE_SYNCSRC_TE1 = 2, 
	MCDE_SYNCSRC_BTA = 3, 
	MCDE_SYNCSRC_TE_POLLING = 4, 
};

enum mcde_trig_method {
	MCDE_TRIG_HW = 0, 
	MCDE_TRIG_SW = 1, 
};

enum mcde_port_pix_fmt {
	

	MCDE_PORTPIXFMT_DPI_16BPP_C1 =     0x21,
	MCDE_PORTPIXFMT_DPI_16BPP_C2 =     0x22,
	MCDE_PORTPIXFMT_DPI_16BPP_C3 =     0x23,
	MCDE_PORTPIXFMT_DPI_18BPP_C1 =     0x24,
	MCDE_PORTPIXFMT_DPI_18BPP_C2 =     0x25,
	MCDE_PORTPIXFMT_DPI_24BPP =        0x26,

	MCDE_PORTPIXFMT_DSI_16BPP =        0x31,
	MCDE_PORTPIXFMT_DSI_18BPP =        0x32,
	MCDE_PORTPIXFMT_DSI_18BPP_PACKED = 0x33,
	MCDE_PORTPIXFMT_DSI_24BPP =        0x34,

	
	MCDE_PORTPIXFMT_DSI_YCBCR422 =     0x40,
};

enum mcde_hdmi_sdtv_switch {
	HDMI_SWITCH,
	SDTV_SWITCH,
	DVI_SWITCH
};

enum mcde_col_convert {
	MCDE_CONVERT_RGB_2_RGB,
	MCDE_CONVERT_RGB_2_YCBCR,
	MCDE_CONVERT_YCBCR_2_RGB,
	MCDE_CONVERT_YCBCR_2_YCBCR,
};

struct mcde_col_transform {
	u16 matrix[3][3];
	u16 offset[3];
};

struct mcde_oled_transform {
	u16 matrix[3][3];
	u16 offset[3];
};

enum mcde_dsi_vid_mode {
	NON_BURST_MODE_WITH_SYNC_EVENT = 0,
	
	NON_BURST_MODE_WITH_SYNC_EVENT_TVG_ENABLED = 1,
	BURST_MODE_WITH_SYNC_EVENT  = 2,
	BURST_MODE_WITH_SYNC_PULSE  = 3,
};

enum mcde_vsync_polarity {
	VSYNC_ACTIVE_HIGH = 0,
	VSYNC_ACTIVE_LOW = 1,
};

#define MCDE_PORT_DPI_NO_CLOCK_DIV	0

#define DPI_ACT_HIGH_ALL	0 
#define DPI_ACT_LOW_HSYNC	1 
#define DPI_ACT_LOW_VSYNC	2 
#define DPI_ACT_LOW_DATA_ENABLE	4 
#define DPI_ACT_ON_FALLING_EDGE	8 

struct mcde_port {
	enum mcde_port_type type;
	enum mcde_port_mode mode;
	enum mcde_port_pix_fmt pixel_format;
	u8 ifc;
	u8 link;
	enum mcde_sync_src sync_src;
	enum mcde_trig_method frame_trig;
	enum mcde_vsync_polarity vsync_polarity;
	u8 vsync_clock_div;
	
	u16 vsync_min_duration;
	u16 vsync_max_duration;
	bool update_auto_trig;
	enum mcde_hdmi_sdtv_switch hdmi_sdtv_switch;
	union {
		struct dsilink_phy dsi;
		struct {
			u8 bus_width;
			bool tv_mode;
			u16 clock_div; 
			u32 polarity;    
			u32 lcd_freq;
		} dpi;
	} phy;
};

enum mcde_ovly_pix_fmt {
	MCDE_OVLYPIXFMT_RGB565   = 1,
	MCDE_OVLYPIXFMT_RGBA5551 = 2,
	MCDE_OVLYPIXFMT_RGBA4444 = 3,
	MCDE_OVLYPIXFMT_RGB888   = 4,
	MCDE_OVLYPIXFMT_RGBX8888 = 5,
	MCDE_OVLYPIXFMT_RGBA8888 = 6,
	MCDE_OVLYPIXFMT_YCbCr422 = 7,
};

enum mcde_display_power_mode {
	MCDE_DISPLAY_PM_OFF     = 0, 
	MCDE_DISPLAY_PM_STANDBY = 1, 
	MCDE_DISPLAY_PM_ON      = 2, 
};

enum mcde_hw_rotation {
	MCDE_HW_ROT_0 = 0,
	MCDE_HW_ROT_90_CCW,
	MCDE_HW_ROT_90_CW,
	MCDE_HW_ROT_VERT_MIRROR
};

enum mcde_display_rotation {
	MCDE_DISPLAY_ROT_0       = 0,
	MCDE_DISPLAY_ROT_90_CCW  = 90,
	MCDE_DISPLAY_ROT_180     = 180,
	MCDE_DISPLAY_ROT_270_CCW = 270,
	MCDE_DISPLAY_ROT_90_CW   = MCDE_DISPLAY_ROT_270_CCW,
	MCDE_DISPLAY_ROT_270_CW  = MCDE_DISPLAY_ROT_90_CCW,
};

u8 mcde_get_hw_alignment(void);

#define MCDE_MIN_WIDTH  16
#define MCDE_MIN_HEIGHT 16
#define MCDE_MAX_WIDTH  2048
#define MCDE_MAX_HEIGHT 2048
#define MCDE_BUF_START_ALIGMENT mcde_get_hw_alignment()
#define MCDE_BUF_LINE_ALIGMENT mcde_get_hw_alignment()

#define MCDE_CONFIG_TVOUT_BACKGROUND_LUMINANCE		0x83
#define MCDE_CONFIG_TVOUT_BACKGROUND_CHROMINANCE_CB	0x9C
#define MCDE_CONFIG_TVOUT_BACKGROUND_CHROMINANCE_CR	0x2C

#define MCDE_AUTO_SYNC_WATCHDOG 5

#define DSI_VIDEO_MODE	0
#define DSI_CMD_MODE	1

struct mcde_video_mode {
	u32 xres;
	u32 yres;
	u32 pixclock;	
	u32 hbp;	
	u32 hfp;	
	u32 hsw;	
	u32 vbp;	
	u32 vfp;	
	u32 vsw;	
	u32 xres_padding;
	u32 yres_padding;
	bool interlaced;
	bool force_update; 
};

struct mcde_overlay_info {
	u32 paddr;
	void *kaddr;
	u32 *vaddr;
	u16 stride; 
	enum mcde_ovly_pix_fmt fmt;

	u16 src_x;
	u16 src_y;
	u16 dst_x;
	u16 dst_y;
	u16 dst_z;
	u16 w;
	u16 h;
};

struct mcde_overlay {
	struct kobject kobj;
	struct list_head list; 

	struct mcde_display_device *ddev;
	struct mcde_overlay_info info;
	struct mcde_ovly_state *state;
};

struct mcde_palette_table {
	u16 (*map_col_ch0)(u8);
	u16 (*map_col_ch1)(u8);
	u16 (*map_col_ch2)(u8);
};

struct mcde_oled_palette_table {
	void *context;
	u16 (*map_col_ch0)(u8, u8, void *);
	u16 (*map_col_ch1)(u8, u8, void *);
	u16 (*map_col_ch2)(u8, u8, void *);
};

struct mcde_chnl_state;

struct mcde_chnl_state *mcde_chnl_get(enum mcde_chnl chnl_id,
			enum mcde_fifo fifo, const struct mcde_port *port);
int mcde_chnl_set_pixel_format(struct mcde_chnl_state *chnl,
					enum mcde_port_pix_fmt pix_fmt);
int mcde_chnl_set_palette(struct mcde_chnl_state *chnl,
					struct mcde_palette_table *palette);
int mcde_chnl_set_oled_palette(struct mcde_chnl_state *chnl,
					struct mcde_oled_palette_table *palette);
void mcde_chnl_set_col_convert(struct mcde_chnl_state *chnl,
					struct mcde_col_transform *transform,
					enum   mcde_col_convert    convert);
int mcde_chnl_set_video_mode(struct mcde_chnl_state *chnl,
					struct mcde_video_mode *vmode);
int mcde_chnl_set_rotation(struct mcde_chnl_state *chnl,
					enum mcde_hw_rotation hw_rot);
int mcde_chnl_set_power_mode(struct mcde_chnl_state *chnl,
				enum mcde_display_power_mode power_mode);

int mcde_chnl_apply(struct mcde_chnl_state *chnl);
int mcde_chnl_update(struct mcde_chnl_state *chnl);
int mcde_chnl_wait_for_next_vsync(struct mcde_chnl_state *chnl, s64 *timestamp);
void mcde_chnl_put(struct mcde_chnl_state *chnl);

void mcde_chnl_stop_flow(struct mcde_chnl_state *chnl);

void mcde_chnl_enable(struct mcde_chnl_state *chnl);
void mcde_chnl_disable(struct mcde_chnl_state *chnl);
void mcde_formatter_enable(struct mcde_chnl_state *chnl);

struct mcde_ovly_state;

struct mcde_ovly_state *mcde_ovly_get(struct mcde_chnl_state *chnl);
void mcde_ovly_set_source_buf(struct mcde_ovly_state *ovly,
	u32 paddr, void *kaddr);
void mcde_ovly_set_source_info(struct mcde_ovly_state *ovly,
	u32 stride, enum mcde_ovly_pix_fmt pix_fmt);
void mcde_ovly_set_source_area(struct mcde_ovly_state *ovly,
	u16 x, u16 y, u16 w, u16 h);
void mcde_ovly_set_dest_pos(struct mcde_ovly_state *ovly,
	u16 x, u16 y, u8 z);
void mcde_ovly_apply(struct mcde_ovly_state *ovly);
void mcde_ovly_put(struct mcde_ovly_state *ovly);


#define DCS_CMD_ENTER_IDLE_MODE       0x39
#define DCS_CMD_ENTER_INVERT_MODE     0x21
#define DCS_CMD_ENTER_NORMAL_MODE     0x13
#define DCS_CMD_ENTER_PARTIAL_MODE    0x12
#define DCS_CMD_ENTER_SLEEP_MODE      0x10
#define DCS_CMD_EXIT_IDLE_MODE        0x38
#define DCS_CMD_EXIT_INVERT_MODE      0x20
#define DCS_CMD_EXIT_SLEEP_MODE       0x11
#define DCS_CMD_GET_ADDRESS_MODE      0x0B
#define DCS_CMD_GET_BLUE_CHANNEL      0x08
#define DCS_CMD_GET_DIAGNOSTIC_RESULT 0x0F
#define DCS_CMD_GET_DISPLAY_MODE      0x0D
#define DCS_CMD_GET_GREEN_CHANNEL     0x07
#define DCS_CMD_GET_PIXEL_FORMAT      0x0C
#define DCS_CMD_GET_POWER_MODE        0x0A
#define DCS_CMD_GET_RED_CHANNEL       0x06
#define DCS_CMD_GET_SCANLINE          0x45
#define DCS_CMD_GET_SIGNAL_MODE       0x0E
#define DCS_CMD_NOP                   0x00
#define DCS_CMD_READ_DDB_CONTINUE     0xA8
#define DCS_CMD_READ_DDB_START        0xA1
#define DCS_CMD_READ_MEMORY_CONTINE   0x3E
#define DCS_CMD_READ_MEMORY_START     0x2E
#define DCS_CMD_SET_ADDRESS_MODE      0x36
#define DCS_CMD_SET_COLUMN_ADDRESS    0x2A
#define DCS_CMD_SET_DISPLAY_OFF       0x28
#define DCS_CMD_SET_DISPLAY_ON        0x29
#define DCS_CMD_SET_GAMMA_CURVE       0x26
#define DCS_CMD_SET_PAGE_ADDRESS      0x2B
#define DCS_CMD_SET_PARTIAL_AREA      0x30
#define DCS_CMD_SET_PIXEL_FORMAT      0x3A
#define DCS_CMD_SET_SCROLL_AREA       0x33
#define DCS_CMD_SET_SCROLL_START      0x37
#define DCS_CMD_SET_TEAR_OFF          0x34
#define DCS_CMD_SET_TEAR_ON           0x35
#define DCS_CMD_SET_TEAR_SCANLINE     0x44
#define DCS_CMD_SOFT_RESET            0x01
#define DCS_CMD_WRITE_LUT             0x2D
#define DCS_CMD_WRITE_CONTINUE        0x3C
#define DCS_CMD_WRITE_START           0x2C
#define DCS_CMD_SET_TWO_LANE	0xAE
#define DCS_CMD_SET_WIDTH	0x2A
#define DCS_CMD_SET_HEIGHT 0x2B
#define DCS_CMD_SET_LED_CTRL 0x53
#define DCS_CMD_SET_BRI 0x51
#define DCS_CMD_SET_CABC 0x55
#define DCS_CMD_SET_COLOR_ENHANCE 0xB4
#define MCDE_MAX_DCS_READ   4
#define MCDE_MAX_DSI_DIRECT_CMD_WRITE 160 

int mcde_dsi_generic_write(struct mcde_chnl_state *chnl, u8* para, int len);
int mcde_dsi_dcs_write(struct mcde_chnl_state *chnl,
		u8 cmd, u8 *data, int len);
int mcde_dsi_dcs_read(struct mcde_chnl_state *chnl,
		u8 cmd, u32 *data, int *len);
int mcde_dsi_set_max_pkt_size(struct mcde_chnl_state *chnl);
int mcde_dsi_turn_on_peripheral(struct mcde_chnl_state *chnl);
int mcde_dsi_shut_down_peripheral(struct mcde_chnl_state *chnl);
void disable_mcde_hw_func(void);
#if defined(CONFIG_MACH_DUMMY) || defined(CONFIG_MACH_DUMMY) || defined(CONFIG_MACH_DUMMY)
void display_reinit(void);
void set_panel_init_value(int panel, int reg, int cmd, u8 val);
int htc_get_lcm_id(void);
#endif

#if defined(CONFIG_MACH_DUMMY)
int htc_get_lcm_id(void);
#endif


#define MCDE_IRQ     "MCDE IRQ"
#define MCDE_IO_AREA "MCDE I/O Area"

#define MCDE_PIXFETCH_WTRMRKLVL_OVL0 120		
#define MCDE_PIXFETCH_WTRMRKLVL_OVL1 112
#define MCDE_PIXFETCH_WTRMRKLVL_OVL2 128	
#define MCDE_PIXFETCH_WTRMRKLVL_OVL3 192	
#define MCDE_PIXFETCH_WTRMRKLVL_OVL4 16
#define MCDE_PIXFETCH_WTRMRKLVL_OVL5 16

struct mcde_opp_requirements {
	u8 num_vid_channels;
	u8 num_rot_channels;
	u8 num_overlays;
	u32 total_bw; 
};

struct mcde_platform_data {
	
	u8 outmux[5]; 
	u8 syncmux;   

	
	u32 rotbuf1;
	u32 rotbuf2;
	u32 rotbufsize;

	u32 pixelfetchwtrmrk[6];

	const char *regulator_vana_id;
	const char *regulator_mcde_epod_id;
	const char *regulator_esram_epod_id;
	const char *clock_dsi_id;
	const char *clock_dsi_lp_id;
	const char *clock_dpi_id;
	const char *clock_mcde_id;

	void (*update_opp)(struct device *dev,
					struct mcde_opp_requirements *reqs);
};

int mcde_init(void);
void mcde_exit(void);

extern int cp2_get_board_revision(void);
extern bool onchg_enabled;
extern bool onchg_enabled_2;

extern bool led_saved;
extern u8 led_value;

#endif 
