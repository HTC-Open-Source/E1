/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * ST-Ericsson B2R2 core driver
 *
 * Author: Robert Fekete <robert.fekete@stericsson.com>
 * Author: Paul Wannback
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#ifndef __B2R2_CORE_H__
#define __B2R2_CORE_H__

#include <linux/types.h>
#include <linux/spinlock.h>
#include <linux/wait.h>
#include <linux/workqueue.h>

#define B2R2_RESET_TIMEOUT_VALUE (1500)

#define B2R2_CLK_FLAG (0x125)

#define DEBUG_CHECK_ADDREF_RELEASE 1

#ifdef CONFIG_DEBUG_FS
#define HANDLE_TIMEOUTED_JOBS
#define JOB_TIMEOUT (HZ/2)
#endif


#define START_SENTINEL 0xBABEDEEA

#define END_SENTINEL 0xDADBDCDD

#define B2R2_CORE_LOWEST_PRIO -19
#define B2R2_CORE_HIGHEST_PRIO 20

#define B2R2_DOMAIN_DISABLE_TIMEOUT (HZ/100)

#define B2R2_TEMP_BUF_TIMEOUT ((HZ*12)/10)

#define B2R2_REGULATOR_RETRY_COUNT 10


#ifdef DEBUG_CHECK_ADDREF_RELEASE

struct addref_release {
	bool addref;
	struct b2r2_core_job *job;
	const char *caller;
	int ref_count;
};

#endif

struct b2r2_core {
	spinlock_t       lock;

	struct b2r2_memory_map *hw;

	u8 op_size;
	u8 ch_size;
	u8 pg_size;
	u8 mg_size;
	u16 min_req_time;
	int irq;

	char name[16];
	struct device *dev;

	struct list_head prio_queue;

	struct b2r2_core_job *active_jobs[B2R2_CORE_QUEUE_NO_OF];
	unsigned long    n_active_jobs;

	unsigned long    jiffies_last_active;
	unsigned long    jiffies_last_irq;
#ifdef HANDLE_TIMEOUTED_JOBS
	struct delayed_work     timeout_work;
#endif
	int              next_job_id;

	unsigned long    clock_request_count;
	struct timer_list clock_off_timer;

	struct workqueue_struct *work_queue;

	
	unsigned long    stat_n_irq_exit;
	unsigned long    stat_n_irq_skipped;
	unsigned long    stat_n_irq;
	unsigned long    stat_n_jobs_added;
	unsigned long    stat_n_jobs_removed;

	unsigned long    stat_n_jobs_in_prio_list;

#ifdef CONFIG_DEBUG_FS
	struct dentry *debugfs_root_dir;
	struct dentry *debugfs_core_root_dir;
	struct dentry *debugfs_regs_dir;
#endif

#ifdef DEBUG_CHECK_ADDREF_RELEASE
	
	struct addref_release ar[100];
	int ar_write;
	int ar_read;
#endif

	
	struct mutex domain_lock;
	struct delayed_work domain_disable_work;
	struct delayed_work tmp_buf_remove_work;

	bool domain_enabled;
	volatile bool valid;
	int domain_request_count;
	bool lockdown;

	struct clk *b2r2_clock;
	struct regulator *b2r2_reg;
	struct regulator *vana_reg;

	struct b2r2_control *control;
};

int b2r2_core_job_add(struct b2r2_control *control,
		struct b2r2_core_job *job);

int b2r2_core_job_wait(struct b2r2_core_job *job);

int b2r2_core_job_cancel(struct b2r2_core_job *job);

struct b2r2_core_job *b2r2_core_job_find(struct b2r2_control *control,
		int job_id);

struct b2r2_core_job *b2r2_core_job_find_first_with_tag(
		struct b2r2_control *control, int tag);

void b2r2_core_job_addref(struct b2r2_core_job *job, const char *caller);

void b2r2_core_job_release(struct b2r2_core_job *job, const char *caller);

void b2r2_core_print_stats(struct b2r2_core *core);

void b2r2_core_release(struct kref *control_ref);

#endif 
