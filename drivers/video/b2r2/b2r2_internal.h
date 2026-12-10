/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * ST-Ericsson B2R2 internal definitions
 *
 * Author: Robert Fekete <robert.fekete@stericsson.com>
 * Author: Paul Wannback
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#ifndef _LINUX_DRIVERS_VIDEO_B2R2_INTERNAL_H_
#define _LINUX_DRIVERS_VIDEO_B2R2_INTERNAL_H_

#include <linux/device.h>
#include <linux/miscdevice.h>
#include <linux/ktime.h>
#include <video/b2r2_blt.h>
#include <linux/debugfs.h>

#include "b2r2_global.h"
#include "b2r2_hw.h"

#define B2R2_MAX_NBR_DEVICES 2

#define MAX_TMP_BUFS_NEEDED 2

#define CLUT_SIZE 1024

#define B2R2_ITS_MASK 0x0FFFF0FF

enum b2r2_op_type {
	B2R2_DIRECT_COPY,
	B2R2_DIRECT_FILL,
	B2R2_COPY,
	B2R2_FILL,
	B2R2_SCALE,
	B2R2_ROTATE,
	B2R2_SCALE_AND_ROTATE,
	B2R2_FLIP,
};

enum b2r2_fmt_type {
	B2R2_FMT_TYPE_RASTER,
	B2R2_FMT_TYPE_SEMI_PLANAR,
	B2R2_FMT_TYPE_PLANAR,
};

enum b2r2_fmt_conv {
	B2R2_FMT_CONV_NONE,
	B2R2_FMT_CONV_RGB_TO_YUV,
	B2R2_FMT_CONV_YUV_TO_RGB,
	B2R2_FMT_CONV_YUV_TO_YUV,
	B2R2_FMT_CONV_RGB_TO_BGR,
	B2R2_FMT_CONV_BGR_TO_RGB,
	B2R2_FMT_CONV_YUV_TO_BGR,
	B2R2_FMT_CONV_BGR_TO_YUV,
};

enum b2r2_core_queue {
	B2R2_CORE_QUEUE_AQ1 = 0,
	B2R2_CORE_QUEUE_AQ2,
	B2R2_CORE_QUEUE_AQ3,
	B2R2_CORE_QUEUE_AQ4,
	B2R2_CORE_QUEUE_CQ1,
	B2R2_CORE_QUEUE_CQ2,
	B2R2_CORE_QUEUE_NO_OF,
};

#define B2R2_NUM_APPLICATIONS_QUEUES 4

enum b2r2_core_job_state {
	B2R2_CORE_JOB_IDLE = 0,
	B2R2_CORE_JOB_QUEUED,
	B2R2_CORE_JOB_RUNNING,
	B2R2_CORE_JOB_DONE,
	B2R2_CORE_JOB_CANCELED,
};

struct b2r2_work_buf {
	u32 size;
	u32 phys_addr;
	void *virt_addr;
	u32 mem_handle;
};

struct tmp_buf {
	struct b2r2_work_buf buf;
	bool in_use;
};

struct b2r2_control_instance {
	struct mutex lock;
	int control_id;
	struct b2r2_control *control;

	
	struct list_head report_list;
	wait_queue_head_t report_list_waitq;

	
	u32 no_of_active_requests;
	bool synching;
	wait_queue_head_t synch_done_waitq;
};

struct b2r2_node {
	struct b2r2_node *next;
	u32 physical_address;

	int src_tmp_index;
	int dst_tmp_index;

	int src_index;

	
	struct b2r2_link_list node;
};

struct b2r2_resolved_buf {
	u32                   physical_address;
	void                 *virtual_address;
	bool                  is_pmem;
	struct hwmem_alloc   *hwmem_alloc;
	
	struct file          *filep;
	u32                   file_physical_start;
	u32                   file_virtual_start;
	u32                   file_len;
};

struct b2r2_node_split_buf {
	u32 addr;
	u32 chroma_addr;
	u32 chroma_cr_addr;

	enum b2r2_blt_fmt fmt;
	enum b2r2_fmt_type type;

	struct b2r2_blt_rect rect;
	struct b2r2_blt_rect win;

	s32 dx;
	s32 dy;

	u32 color;
	u16 pitch;
	u16 width;
	u16 height;

	enum b2r2_ty alpha_range;
	enum b2r2_ty hso;
	enum b2r2_ty vso;
	enum b2r2_ty endian;
	enum b2r2_tty dither;

	
	enum b2r2_tty plane_selection;

	
	enum b2r2_tty chroma_selection;

	int tmp_buf_index;
};

struct b2r2_node_split_job {
	enum b2r2_op_type type;

	const u32 *ivmx;
	const u32 *ovmx;

	bool blend;
	bool clip;
	bool rotation;
	bool scaling;
	bool fullrange;

	bool swap_fg_bg;

	u32 flags;
	u32 flag_param;
	u32 transform;
	u32 global_alpha;

	struct b2r2_blt_rect clip_rect;

	bool h_rescale;
	u16 h_rsf;

	bool v_rescale;
	u16 v_rsf;

	struct b2r2_node_split_buf src;
	struct b2r2_node_split_buf bg;
	struct b2r2_node_split_buf dst;

	struct b2r2_work_buf work_bufs[MAX_TMP_BUFS_NEEDED];
	struct b2r2_node_split_buf tmp_bufs[MAX_TMP_BUFS_NEEDED];

	u32 buf_count;
	u32 node_count;
	u32 max_buf_size;
};

struct b2r2_core_job {
	u32 start_sentinel;

	
	int tag;
	int data;
	int prio;
	u32 first_node_address;
	u32 last_node_address;
	void (*callback)(struct b2r2_core_job *);
	int (*acquire_resources)(struct b2r2_core_job *,
		bool atomic);
	void (*release_resources)(struct b2r2_core_job *,
		bool atomic);
	void (*release)(struct b2r2_core_job *);

	
	int  job_id;
	enum b2r2_core_job_state job_state;
	unsigned long jiffies;

	

	
	u32 ref_count;

	
	struct list_head  list;
	wait_queue_head_t event;
	struct work_struct work;

	
	enum b2r2_core_queue queue;
	u32 control;
	u32 pace_control;
	u32 interrupt_context;

	
	struct timespec hw_ts_start;
	s64 nsec_active_in_hw;

	u32 end_sentinel;
};

struct b2r2_blt_request {
	struct b2r2_control_instance   *instance;
	struct list_head           list;
	struct b2r2_blt_req        user_req;
	struct b2r2_core_job       job;
	struct b2r2_node_split_job node_split_job;
	struct b2r2_node           *first_node;
	int                        request_id;
	u32                        core_mask;

	
	struct b2r2_resolved_buf src_resolved;
	struct b2r2_resolved_buf src_mask_resolved;
	struct b2r2_resolved_buf bg_resolved;
	struct b2r2_resolved_buf dst_resolved;

	
	struct b2r2_work_buf *bufs;
	u32 buf_count;

	
	void *clut;
	u32 clut_phys_addr;

	
	bool profile;
	struct timespec ts_start;
	s64 nsec_active_in_cpu;
	s64 total_time_nsec;
};

struct b2r2_mem_heap {
	dma_addr_t       start_phys_addr;
	void             *start_virt_ptr;
	u32              size;
	u32              align;
	struct list_head blocks;
	spinlock_t       heap_lock;
	u32              node_size;
	struct dma_pool *node_heap;
#ifdef CONFIG_DEBUG_FS
	struct dentry   *debugfs_root_dir;
	struct dentry   *debugfs_heap_stats;
	struct dentry   *debugfs_dir_blocks;
#endif
};

struct b2r2_mem_dump {
	struct dentry                 *debugfs_root_dir;
	enum b2r2_blt_fmt             src_filter;
	enum b2r2_blt_fmt             dst_filter;
	bool                          capture;
	struct mutex                  lock;
	bool                          buffers_valid;
	size_t                        src_size;
	unsigned char                 *src_buffer;
	struct debugfs_blob_wrapper   src_info;
	struct dentry                 *debugfs_src_file;
	struct dentry                 *debugfs_src_info;
	size_t                        dst_size;
	unsigned char                 *dst_buffer;
	struct debugfs_blob_wrapper   dst_info;
	struct dentry                 *debugfs_dst_file;
	struct dentry                 *debugfs_dst_info;
};

struct b2r2_control {
	struct device                   *dev;
	void                            *data;
	int                             id;
	struct kref                     ref;
	struct kref                     tmp_buf_ref;
	struct mutex                    tmp_buf_lock;
	bool                            enabled;
	bool                            bypass;
	struct tmp_buf                  tmp_bufs[MAX_TMP_BUFS_NEEDED];
	int                             filters_initialized;
	struct b2r2_mem_heap            mem_heap;
#ifdef CONFIG_DEBUG_FS
	struct b2r2_blt_request         debugfs_latest_request;
	struct dentry                   *debugfs_root_dir;
	struct dentry                   *debugfs_debug_root_dir;
#endif
	struct mutex                    stat_lock;
	unsigned long                   stat_n_jobs_added;
	unsigned long                   stat_n_jobs_released;
	unsigned long                   stat_n_jobs_in_report_list;
	unsigned long                   stat_n_in_blt;
	unsigned long                   stat_n_in_blt_synch;
	unsigned long                   stat_n_in_blt_add;
	unsigned long                   stat_n_in_blt_wait;
	unsigned long                   stat_n_in_synch_0;
	unsigned long                   stat_n_in_synch_job;
	unsigned long                   stat_n_in_query_cap;
	unsigned long                   stat_n_in_open;
	unsigned long                   stat_n_in_release;
	struct mutex                    last_job_lock;
	struct b2r2_node                *last_job;
	char                            *last_job_chars;
	int                             prev_node_count;
	struct b2r2_mem_dump            dump;
};


struct b2r2_node *b2r2_blt_alloc_nodes(struct b2r2_control *cont,
		int node_count);

void b2r2_blt_free_nodes(struct b2r2_control *cont,
		struct b2r2_node *first_node);

int b2r2_blt_module_init(struct b2r2_control *cont);

void b2r2_blt_module_exit(struct b2r2_control *cont);

void b2r2_blt_add_control(struct b2r2_control *cont);

void b2r2_blt_remove_control(struct b2r2_control *cont);

#endif
