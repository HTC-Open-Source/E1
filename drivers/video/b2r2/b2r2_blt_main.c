/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * ST-Ericsson B2R2 Blitter module
 *
 * Author: Robert Fekete <robert.fekete@stericsson.com>
 * Author: Paul Wannback
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */


#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/device.h>
#include <linux/miscdevice.h>
#include <linux/list.h>
#ifdef CONFIG_ANDROID_PMEM
#include <linux/android_pmem.h>
#endif
#include <linux/fb.h>
#include <linux/uaccess.h>
#ifdef CONFIG_DEBUG_FS
#include <linux/debugfs.h>
#endif
#include <asm/cacheflush.h>
#include <linux/smp.h>
#include <linux/dma-mapping.h>
#include <linux/sched.h>
#include <linux/err.h>
#include <linux/hwmem.h>
#include <linux/ktime.h>

#include "b2r2_internal.h"
#include "b2r2_control.h"
#include "b2r2_node_split.h"
#include "b2r2_generic.h"
#include "b2r2_mem_alloc.h"
#include "b2r2_profiler_socket.h"
#include "b2r2_timing.h"
#include "b2r2_debug.h"
#include "b2r2_utils.h"
#include "b2r2_input_validation.h"
#include "b2r2_core.h"
#include "b2r2_filters.h"

#define B2R2_HEAP_SIZE (4 * PAGE_SIZE)
#define MAX_TMP_BUF_SIZE (128 * PAGE_SIZE)


static void inc_stat(struct b2r2_control *cont, unsigned long *stat);
static void dec_stat(struct b2r2_control *cont, unsigned long *stat);

#ifndef CONFIG_B2R2_GENERIC_ONLY
static void job_callback(struct b2r2_core_job *job);
static void job_release(struct b2r2_core_job *job);
static int job_acquire_resources(struct b2r2_core_job *job, bool atomic);
static void job_release_resources(struct b2r2_core_job *job, bool atomic);
#endif

#ifdef CONFIG_B2R2_GENERIC
static void job_callback_gen(struct b2r2_core_job *job);
static void job_release_gen(struct b2r2_core_job *job);
static int job_acquire_resources_gen(struct b2r2_core_job *job, bool atomic);
static void job_release_resources_gen(struct b2r2_core_job *job, bool atomic);
static void tile_job_callback_gen(struct b2r2_core_job *job);
static void tile_job_release_gen(struct b2r2_core_job *job);
#endif


static int resolve_buf(struct b2r2_control *cont,
		struct b2r2_blt_img *img, struct b2r2_blt_rect *rect_2b_used,
		bool is_dst, struct b2r2_resolved_buf *resolved);
static void unresolve_buf(struct b2r2_control *cont,
		struct b2r2_blt_buf *buf, struct b2r2_resolved_buf *resolved);
static void sync_buf(struct b2r2_control *cont, struct b2r2_blt_img *img,
		struct b2r2_resolved_buf *resolved, bool is_dst,
		struct b2r2_blt_rect *rect);
static bool is_report_list_empty(struct b2r2_control_instance *instance);
static bool is_synching(struct b2r2_control_instance *instance);
static void get_actual_dst_rect(struct b2r2_blt_req *req,
		struct b2r2_blt_rect *actual_dst_rect);
static void set_up_hwmem_region(struct b2r2_control *cont,
		struct b2r2_blt_img *img, struct b2r2_blt_rect *rect,
		struct hwmem_region *region);
static int resolve_hwmem(struct b2r2_control *cont, struct b2r2_blt_img *img,
		struct b2r2_blt_rect *rect_2b_used, bool is_dst,
		struct b2r2_resolved_buf *resolved_buf);
static void unresolve_hwmem(struct b2r2_resolved_buf *resolved_buf);

static void init_tmp_bufs(struct b2r2_control *cont,
		enum hwmem_mem_type mem_type);

struct sync_args {
	unsigned long start;
	unsigned long end;
};
static inline void flush_l1_cache_range_curr_cpu(void *arg)
{
	struct sync_args *sa = (struct sync_args *)arg;

	dmac_flush_range((void *)sa->start, (void *)sa->end);
}

#ifdef CONFIG_SMP
static void flush_l1_cache_range_all_cpus(struct sync_args *sa)
{
	on_each_cpu(flush_l1_cache_range_curr_cpu, sa, 1);
}
#endif

/**
 * clean_l1_cache_range_curr_cpu() - Cleans L1 cache on current CPU
 *
 * Ensures that data is written out from the CPU:s L1 cache,
 * it will still be in the cache.
 *
 * @arg: Pointer to sync_args structure
 */
static inline void clean_l1_cache_range_curr_cpu(void *arg)
{
	struct sync_args *sa = (struct sync_args *)arg;

	dmac_map_area((void *)sa->start,
		(void *)sa->end - (void *)sa->start,
		DMA_TO_DEVICE);
}

#ifdef CONFIG_SMP
/**
 * clean_l1_cache_range_all_cpus() - Cleans L1 cache on all CPU:s
 *
 * Ensures that data is written out from all CPU:s L1 cache,
 * it will still be in the cache.
 *
 * @sa: Pointer to sync_args structure
 */
static void clean_l1_cache_range_all_cpus(struct sync_args *sa)
{
	on_each_cpu(clean_l1_cache_range_curr_cpu, sa, 1);
}
#endif

int b2r2_control_open(struct b2r2_control_instance *instance)
{
	int ret = 0;
	struct b2r2_control *cont = instance->control;

	b2r2_log_info(cont->dev, "%s\n", __func__);
	inc_stat(cont, &cont->stat_n_in_open);

	INIT_LIST_HEAD(&instance->report_list);
	mutex_init(&instance->lock);
	init_waitqueue_head(&instance->report_list_waitq);
	init_waitqueue_head(&instance->synch_done_waitq);
	dec_stat(cont, &cont->stat_n_in_open);

	return ret;
}

int b2r2_control_release(struct b2r2_control_instance *instance)
{
	int ret;
	struct b2r2_control *cont = instance->control;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	inc_stat(cont, &cont->stat_n_in_release);

	
	ret = b2r2_control_synch(instance, 0);
	if (ret < 0)
		b2r2_log_warn(cont->dev, "%s: b2r2_blt_sync failed with %d\n",
			__func__, ret);

	
	if (instance->no_of_active_requests) {
		struct b2r2_core_job *job;

		b2r2_log_warn(cont->dev, "%s: %d active requests\n", __func__,
			instance->no_of_active_requests);

		
		job = b2r2_core_job_find_first_with_tag(cont,
			(int) instance);
		while (job) {
			b2r2_core_job_cancel(job);
			
			b2r2_core_job_release(job, __func__);
			job = b2r2_core_job_find_first_with_tag(cont,
				(int) instance);
		}

		b2r2_log_warn(cont->dev, "%s: %d active requests after "
			"cancel\n", __func__, instance->no_of_active_requests);
	}

	
	mutex_lock(&instance->lock);
	while (!list_empty(&instance->report_list)) {
		struct b2r2_blt_request *request = list_first_entry(
			&instance->report_list,
			struct b2r2_blt_request,
			list);
		list_del_init(&request->list);
		mutex_unlock(&instance->lock);
		b2r2_core_job_release(&request->job, __func__);
		mutex_lock(&instance->lock);
	}
	mutex_unlock(&instance->lock);

	dec_stat(cont, &cont->stat_n_in_release);

	return 0;
}

size_t b2r2_control_read(struct b2r2_control_instance *instance,
		struct b2r2_blt_request **request_out, bool block)
{
	struct b2r2_blt_request *request = NULL;
#ifdef CONFIG_B2R2_DEBUG
	struct b2r2_control *cont = instance->control;
#endif

	b2r2_log_info(cont->dev, "%s\n", __func__);

	mutex_lock(&instance->lock);
	while (list_empty(&instance->report_list)) {
		mutex_unlock(&instance->lock);

		
		if (!block)
			return -EAGAIN;

		b2r2_log_info(cont->dev, "%s - Going to sleep\n", __func__);
		if (wait_event_interruptible(
				instance->report_list_waitq,
				!is_report_list_empty(instance)))
			
			return -ERESTARTSYS;

		
		mutex_lock(&instance->lock);
	}

	if (!list_empty(&instance->report_list))
		request = list_first_entry(
			&instance->report_list, struct b2r2_blt_request, list);

	if (request) {
		
		list_del_init(&request->list);

		*request_out = request;
	}
	mutex_unlock(&instance->lock);

	if (request)
		return 1;

	
	return 0;
}

size_t b2r2_control_read_id(struct b2r2_control_instance *instance,
		struct b2r2_blt_request **request_out, bool block,
		int request_id)
{
	struct b2r2_blt_request *request = NULL;
#ifdef CONFIG_B2R2_DEBUG
	struct b2r2_control *cont = instance->control;
#endif

	b2r2_log_info(cont->dev, "%s\n", __func__);

	mutex_lock(&instance->lock);
	while (list_empty(&instance->report_list)) {
		mutex_unlock(&instance->lock);

		
		if (!block)
			return -EAGAIN;

		b2r2_log_info(cont->dev, "%s - Going to sleep\n", __func__);
		if (wait_event_interruptible(
				instance->report_list_waitq,
				!is_report_list_empty(instance)))
			
			return -ERESTARTSYS;

		
		mutex_lock(&instance->lock);
	}

	if (!list_empty(&instance->report_list)) {
		struct b2r2_blt_request *pos;
		list_for_each_entry(pos, &instance->report_list, list) {
			if (pos->request_id)
				request = pos;
		}
	}

	if (request) {
		
		list_del_init(&request->list);
		*request_out = request;
	}
	mutex_unlock(&instance->lock);

	if (request)
		return 1;

	
	return 0;
}

#ifndef CONFIG_B2R2_GENERIC_ONLY
int b2r2_control_blt(struct b2r2_blt_request *request)
{
	int ret = 0;
	struct b2r2_blt_rect actual_dst_rect;
	int request_id = 0;
	struct b2r2_node *last_node = request->first_node;
	int node_count;
	struct b2r2_control_instance *instance = request->instance;
	struct b2r2_control *cont = instance->control;
	enum hwmem_mem_type mem_type = HWMEM_MEM_CONTIGUOUS_SYS;
	enum hwmem_access access;

	unsigned long long thread_runtime_at_start = 0;

	if (request->profile) {
		ktime_get_ts(&request->ts_start);
		thread_runtime_at_start = task_sched_runtime(current);
	}

	b2r2_log_info(cont->dev, "%s\n", __func__);

	inc_stat(cont, &cont->stat_n_in_blt);

	
	b2r2_log_info(cont->dev,
		"src.fmt=%#010x src.buf={%d,%d,%d} "
		"src.w,h={%d,%d} src.rect={%d,%d,%d,%d}\n",
		request->user_req.src_img.fmt,
		request->user_req.src_img.buf.type,
		request->user_req.src_img.buf.fd,
		request->user_req.src_img.buf.offset,
		request->user_req.src_img.width,
		request->user_req.src_img.height,
		request->user_req.src_rect.x,
		request->user_req.src_rect.y,
		request->user_req.src_rect.width,
		request->user_req.src_rect.height);

	if (request->user_req.flags & B2R2_BLT_FLAG_BG_BLEND)
		b2r2_log_info(cont->dev,
			"bg.fmt=%#010x bg.buf={%d,%d,%d} "
			"bg.w,h={%d,%d} bg.rect={%d,%d,%d,%d}\n",
			request->user_req.bg_img.fmt,
			request->user_req.bg_img.buf.type,
			request->user_req.bg_img.buf.fd,
			request->user_req.bg_img.buf.offset,
			request->user_req.bg_img.width,
			request->user_req.bg_img.height,
			request->user_req.bg_rect.x,
			request->user_req.bg_rect.y,
			request->user_req.bg_rect.width,
			request->user_req.bg_rect.height);

	b2r2_log_info(cont->dev,
		"dst.fmt=%#010x dst.buf={%d,%d,%d} "
		"dst.w,h={%d,%d} dst.rect={%d,%d,%d,%d}\n",
		request->user_req.dst_img.fmt,
		request->user_req.dst_img.buf.type,
		request->user_req.dst_img.buf.fd,
		request->user_req.dst_img.buf.offset,
		request->user_req.dst_img.width,
		request->user_req.dst_img.height,
		request->user_req.dst_rect.x,
		request->user_req.dst_rect.y,
		request->user_req.dst_rect.width,
		request->user_req.dst_rect.height);

	inc_stat(cont, &cont->stat_n_in_blt_synch);

	
	ret = wait_event_interruptible(instance->synch_done_waitq,
			!is_synching(instance));
	if (ret) {
		b2r2_log_warn(cont->dev, "%s: Sync wait interrupted, %d\n",
			__func__, ret);
		ret = -EAGAIN;
		dec_stat(cont, &cont->stat_n_in_blt_synch);
		goto synch_interrupted;
	}

	dec_stat(cont, &cont->stat_n_in_blt_synch);

	

	
	ret = resolve_buf(cont, &request->user_req.src_img,
		&request->user_req.src_rect,
		false, &request->src_resolved);
	if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Resolve src buf failed, %d\n",
				__func__, ret);
		ret = -EAGAIN;
		goto resolve_src_buf_failed;
	}

	
	if (request->user_req.flags & B2R2_BLT_FLAG_BG_BLEND) {
		ret = resolve_buf(cont, &request->user_req.bg_img,
			&request->user_req.bg_rect,
			false, &request->bg_resolved);
		if (ret < 0) {
			b2r2_log_warn(cont->dev, "%s: Resolve bg buf failed,"
				" %d\n", __func__, ret);
			ret = -EAGAIN;
			goto resolve_bg_buf_failed;
		}
	}

	
	ret = resolve_buf(cont, &request->user_req.src_mask,
			&request->user_req.src_rect, false,
			&request->src_mask_resolved);
	if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Resolve src mask buf failed,"
			" %d\n", __func__, ret);
		ret = -EAGAIN;
		goto resolve_src_mask_buf_failed;
	}

	
	get_actual_dst_rect(&request->user_req, &actual_dst_rect);
	ret = resolve_buf(cont, &request->user_req.dst_img, &actual_dst_rect,
		true, &request->dst_resolved);
	if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Resolve dst buf failed, %d\n",
			__func__, ret);
		ret = -EAGAIN;
		goto resolve_dst_buf_failed;
	}

	
	b2r2_log_info(cont->dev, "src.rbuf={%X,%p,%d} {%p,%X,%X,%d}\n",
		request->src_resolved.physical_address,
		request->src_resolved.virtual_address,
		request->src_resolved.is_pmem,
		request->src_resolved.filep,
		request->src_resolved.file_physical_start,
		request->src_resolved.file_virtual_start,
		request->src_resolved.file_len);

	if (request->user_req.flags & B2R2_BLT_FLAG_BG_BLEND)
		b2r2_log_info(cont->dev, "bg.rbuf={%X,%p,%d} {%p,%X,%X,%d}\n",
			request->bg_resolved.physical_address,
			request->bg_resolved.virtual_address,
			request->bg_resolved.is_pmem,
			request->bg_resolved.filep,
			request->bg_resolved.file_physical_start,
			request->bg_resolved.file_virtual_start,
			request->bg_resolved.file_len);

	b2r2_log_info(cont->dev, "dst.rbuf={%X,%p,%d} {%p,%X,%X,%d}\n",
		request->dst_resolved.physical_address,
		request->dst_resolved.virtual_address,
		request->dst_resolved.is_pmem,
		request->dst_resolved.filep,
		request->dst_resolved.file_physical_start,
		request->dst_resolved.file_virtual_start,
		request->dst_resolved.file_len);

	
	mutex_lock(&cont->tmp_buf_lock);
	if (cont->tmp_bufs[0].buf.size == 0) {
		if (!IS_ERR_OR_NULL(request->dst_resolved.hwmem_alloc)) {
			hwmem_get_info(request->dst_resolved.hwmem_alloc,
						&request->dst_resolved.file_len,
						&mem_type, &access);
		}
		init_tmp_bufs(cont, mem_type);
	}
	mutex_unlock(&cont->tmp_buf_lock);

	
	ret = b2r2_node_split_analyze(request, MAX_TMP_BUF_SIZE, &node_count,
		&request->bufs, &request->buf_count,
		&request->node_split_job);
	if (ret == -ENOSYS) {
		
		b2r2_log_info(cont->dev, "%s: No optimized path for request\n",
			__func__);
		goto no_optimized_path;

	} else if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Failed to analyze request,"
			" ret = %d\n", __func__, ret);
#ifdef CONFIG_DEBUG_FS
		{
			
			char *Buf = kmalloc(sizeof(char) * 4096, GFP_KERNEL);

			b2r2_log_info(cont->dev, "%s: Analyze failed for:\n",
				__func__);
			if (Buf != NULL) {
				sprintf_req(request, Buf, sizeof(char) * 4096);
				b2r2_log_info(cont->dev, "%s", Buf);
				kfree(Buf);
			} else {
				b2r2_log_info(cont->dev, "Unable to print the"
					" request. Message buffer"
					" allocation failed.\n");
			}
		}
#endif
		goto generate_nodes_failed;
	}

	
#ifdef B2R2_USE_NODE_GEN
	request->first_node = b2r2_blt_alloc_nodes(cont,
		node_count);
	if (request->first_node == NULL) {
		b2r2_log_warn(cont->dev, "%s: Failed to allocate nodes,"
			" ret = %d\n", __func__, ret);
		goto generate_nodes_failed;
	}
#else
	ret = b2r2_node_alloc(cont, node_count, &(request->first_node));
	if (ret < 0 || request->first_node == NULL) {
		b2r2_log_warn(cont->dev,
			"%s: Failed to allocate nodes, ret = %d\n",
			__func__, ret);
		goto generate_nodes_failed;
	}
#endif

	
	ret = b2r2_node_split_configure(cont, &request->node_split_job,
			request->first_node);

	if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s:"
			" Failed to perform node split, ret = %d\n",
			__func__, ret);
		goto generate_nodes_failed;
	}

	if (request->user_req.flags & B2R2_BLT_FLAG_DRY_RUN || cont->bypass)
		goto exit_dry_run;

	
	last_node = request->first_node;
	while (last_node && last_node->next)
		last_node = last_node->next;

	request->job.tag = (int) instance;
	request->job.data = (int) cont->data;
	request->job.prio = request->user_req.prio;
	request->job.first_node_address =
		request->first_node->physical_address;
	request->job.last_node_address =
		last_node->physical_address;
	request->job.callback = job_callback;
	request->job.release = job_release;
	request->job.acquire_resources = job_acquire_resources;
	request->job.release_resources = job_release_resources;

	

	
	if (!(request->user_req.flags &
				B2R2_BLT_FLAG_SRC_NO_CACHE_FLUSH) &&
			(request->user_req.src_img.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.src_img.fmt))
		
		sync_buf(cont, &request->user_req.src_img,
			&request->src_resolved, false,
			&request->user_req.src_rect);

	
	if ((request->user_req.flags & B2R2_BLT_FLAG_BG_BLEND) &&
			!(request->user_req.flags &
				B2R2_BLT_FLAG_BG_NO_CACHE_FLUSH) &&
			(request->user_req.bg_img.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.bg_img.fmt))
		
		sync_buf(cont, &request->user_req.bg_img,
			&request->bg_resolved, false,
			&request->user_req.bg_rect);

	
	if (!(request->user_req.flags &
				B2R2_BLT_FLAG_SRC_MASK_NO_CACHE_FLUSH) &&
			(request->user_req.src_mask.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.src_mask.fmt))
		
		sync_buf(cont, &request->user_req.src_mask,
			&request->src_mask_resolved, false, NULL);

	
	if (!(request->user_req.flags &
				B2R2_BLT_FLAG_DST_NO_CACHE_FLUSH) &&
			(request->user_req.dst_img.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.dst_img.fmt))
		
		sync_buf(cont, &request->user_req.dst_img,
			&request->dst_resolved, true,
			&request->user_req.dst_rect);

#ifdef CONFIG_DEBUG_FS
	
	cont->debugfs_latest_request = *request;
#endif

	
	b2r2_log_info(cont->dev, "%s: Submitting job\n", __func__);

	inc_stat(cont, &cont->stat_n_in_blt_add);

	if (request->profile)
		request->nsec_active_in_cpu =
			(s64)(task_sched_runtime(current) -
					thread_runtime_at_start);

	mutex_lock(&instance->lock);

	
	request_id = b2r2_core_job_add(cont, &request->job);
	request->request_id = request_id;

	dec_stat(cont, &cont->stat_n_in_blt_add);

	if (request_id < 0) {
		b2r2_log_warn(cont->dev, "%s: Failed to add job, ret = %d\n",
			__func__, request_id);
		ret = request_id;
		mutex_unlock(&instance->lock);
		goto job_add_failed;
	}

	inc_stat(cont, &cont->stat_n_jobs_added);

	instance->no_of_active_requests++;
	mutex_unlock(&instance->lock);

	return ret >= 0 ? request_id : ret;

job_add_failed:
exit_dry_run:
no_optimized_path:
generate_nodes_failed:
	unresolve_buf(cont, &request->user_req.dst_img.buf,
		&request->dst_resolved);
resolve_dst_buf_failed:
	unresolve_buf(cont, &request->user_req.src_mask.buf,
		&request->src_mask_resolved);
resolve_src_mask_buf_failed:
	if (request->user_req.flags & B2R2_BLT_FLAG_BG_BLEND)
		unresolve_buf(cont, &request->user_req.bg_img.buf,
				&request->bg_resolved);
resolve_bg_buf_failed:
	unresolve_buf(cont, &request->user_req.src_img.buf,
		&request->src_resolved);
resolve_src_buf_failed:
synch_interrupted:
	if (((request->user_req.flags & B2R2_BLT_FLAG_DRY_RUN) == 0 ||
			cont->bypass) && (ret != 0))
		b2r2_log_warn(cont->dev, "%s returns with error %d\n",
			__func__, ret);
	job_release(&request->job);
	dec_stat(cont, &cont->stat_n_jobs_released);

	dec_stat(cont, &cont->stat_n_in_blt);

	return ret;
}

int b2r2_control_waitjob(struct b2r2_blt_request *request)
{
	int ret = 0;
	struct b2r2_control_instance *instance = request->instance;
	struct b2r2_control *cont = instance->control;

	
	if ((request->user_req.flags & B2R2_BLT_FLAG_ASYNCH) == 0) {
		b2r2_log_info(cont->dev, "%s: Synchronous, waiting\n",
			__func__);

		inc_stat(cont, &cont->stat_n_in_blt_wait);

		ret = b2r2_core_job_wait(&request->job);

		dec_stat(cont, &cont->stat_n_in_blt_wait);

		if (ret < 0 && ret != -ENOENT)
			b2r2_log_warn(cont->dev, "%s: Failed to wait job,"
				" ret = %d\n", __func__, ret);
		else
			b2r2_log_info(cont->dev, "%s: Synchronous wait done\n",
				__func__);
	}

	b2r2_core_job_release(&request->job, __func__);
	dec_stat(cont, &cont->stat_n_in_blt);

	return ret;
}

static void job_callback(struct b2r2_core_job *job)
{
	struct b2r2_blt_request *request = NULL;
	struct b2r2_core *core = NULL;
	struct b2r2_control *cont = NULL;

	request = container_of(job, struct b2r2_blt_request, job);
	core = (struct b2r2_core *) job->data;
	cont = core->control;

	if (cont->dev)
		b2r2_log_info(cont->dev, "%s\n", __func__);

	
	b2r2_core_job_addref(job, __func__);

	b2r2_debug_buffers_unresolve(cont, request);

	
	unresolve_buf(cont, &request->user_req.src_img.buf,
		&request->src_resolved);
	unresolve_buf(cont, &request->user_req.src_mask.buf,
		&request->src_mask_resolved);
	unresolve_buf(cont, &request->user_req.dst_img.buf,
		&request->dst_resolved);
	if (request->user_req.flags & B2R2_BLT_FLAG_BG_BLEND)
		unresolve_buf(cont, &request->user_req.bg_img.buf,
			&request->bg_resolved);

	
	
	mutex_lock(&request->instance->lock);
	if (request->user_req.flags & B2R2_BLT_FLAG_REPORT_WHEN_DONE) {
		
		list_add_tail(&request->list,
			&request->instance->report_list);
		inc_stat(cont, &cont->stat_n_jobs_in_report_list);

		
		wake_up_interruptible(
			&request->instance->report_list_waitq);

		
		b2r2_core_job_addref(job, __func__);
	}

	BUG_ON(request->instance->no_of_active_requests == 0);
	request->instance->no_of_active_requests--;
	if (request->instance->synching &&
			request->instance->no_of_active_requests == 0) {
		request->instance->synching = false;
		

		wake_up_interruptible_all(
			&request->instance->synch_done_waitq);
	}
	mutex_unlock(&request->instance->lock);

#ifdef CONFIG_DEBUG_FS
	
	if (job->job_state == B2R2_CORE_JOB_CANCELED) {
		char *Buf = kmalloc(sizeof(char) * 4096, GFP_KERNEL);

		b2r2_log_info(cont->dev, "%s: Job cancelled:\n", __func__);
		if (Buf != NULL) {
			sprintf_req(request, Buf, sizeof(char) * 4096);
			b2r2_log_info(cont->dev, "%s", Buf);
			kfree(Buf);
		} else {
			b2r2_log_info(cont->dev, "Unable to print the request."
				" Message buffer allocation failed.\n");
		}
	}
#endif

	if (request->profile) {
		struct timespec ts_stop;
		struct timespec ts_diff;
		ktime_get_ts(&ts_stop);
		ts_diff = timespec_sub(ts_stop, request->ts_start);
		request->total_time_nsec = timespec_to_ns(&ts_diff);
		b2r2_call_profiler_blt_done(request);
	}

	
	b2r2_core_job_release(job, __func__);
}

static void job_release(struct b2r2_core_job *job)
{
	struct b2r2_blt_request *request = NULL;
	struct b2r2_core *core = NULL;
	struct b2r2_control *cont = NULL;

	request = container_of(job, struct b2r2_blt_request, job);
	core = (struct b2r2_core *) job->data;
	cont = core->control;

	inc_stat(cont, &cont->stat_n_jobs_released);

	b2r2_log_info(cont->dev, "%s, first_node=%p, ref_count=%d\n",
		__func__, request->first_node, request->job.ref_count);

	b2r2_node_split_cancel(cont, &request->node_split_job);

	if (request->first_node) {
		b2r2_debug_job_done(cont, request->first_node);
#ifdef B2R2_USE_NODE_GEN
		b2r2_blt_free_nodes(cont, request->first_node);
#else
		b2r2_node_free(cont, request->first_node);
#endif
	}

	
	if (request->clut != NULL) {
		dma_free_coherent(cont->dev, CLUT_SIZE, request->clut,
				request->clut_phys_addr);
		request->clut = NULL;
		request->clut_phys_addr = 0;
	}
	kfree(request);
}

static int job_acquire_resources(struct b2r2_core_job *job, bool atomic)
{
	struct b2r2_blt_request *request =
		container_of(job, struct b2r2_blt_request, job);
	struct b2r2_core *core = (struct b2r2_core *) job->data;
	struct b2r2_control *cont = core->control;
	int ret;
	int i;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	if (request->buf_count == 0)
		return 0;

	if (request->buf_count > MAX_TMP_BUFS_NEEDED) {
		b2r2_log_err(cont->dev,
				"%s: request->buf_count > MAX_TMP_BUFS_NEEDED\n",
				__func__);
		return -ENOMSG;
	}

	if (cont->tmp_bufs[0].in_use)
		return -EAGAIN;

	for (i = 0; i < request->buf_count; i++) {
		if (cont->tmp_bufs[i].buf.size < request->bufs[i].size) {
			b2r2_log_err(cont->dev, "%s: "
					"cont->tmp_bufs[i].buf.size < "
					"request->bufs[i].size\n", __func__);
			ret = -ENOMSG;
			goto error;
		}

		cont->tmp_bufs[i].in_use = true;
		request->bufs[i].phys_addr = cont->tmp_bufs[i].buf.phys_addr;
		request->bufs[i].virt_addr = cont->tmp_bufs[i].buf.virt_addr;

		b2r2_log_info(cont->dev, "%s: phys=%p, virt=%p\n",
				__func__, (void *)request->bufs[i].phys_addr,
				request->bufs[i].virt_addr);

		ret = b2r2_node_split_assign_buffers(cont,
				&request->node_split_job,
				request->first_node, request->bufs,
				request->buf_count);
		if (ret < 0)
			goto error;
	}

	return 0;

error:
	for (i = 0; i < request->buf_count; i++)
		cont->tmp_bufs[i].in_use = false;

	return ret;
}

static void job_release_resources(struct b2r2_core_job *job, bool atomic)
{
	struct b2r2_blt_request *request =
		container_of(job, struct b2r2_blt_request, job);
	struct b2r2_core *core = (struct b2r2_core *) job->data;
	struct b2r2_control *cont = core->control;
	int i;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	
	for (i = 0; i < request->buf_count; i++) {

		b2r2_log_info(cont->dev, "%s: freeing %d bytes\n",
				__func__, request->bufs[i].size);
		cont->tmp_bufs[i].in_use = false;
		memset(&request->bufs[i], 0, sizeof(request->bufs[i]));
	}
	request->buf_count = 0;

	if (!atomic && request->first_node) {
		b2r2_debug_job_done(cont, request->first_node);

#ifdef B2R2_USE_NODE_GEN
		b2r2_blt_free_nodes(cont, request->first_node);
#else
		b2r2_node_free(cont, request->first_node);
#endif
		request->first_node = NULL;
	}
}

#endif 

#ifdef CONFIG_B2R2_GENERIC
static void tile_job_callback_gen(struct b2r2_core_job *job)
{
#ifdef CONFIG_B2R2_DEBUG
	struct b2r2_core *core =
			(struct b2r2_core *) job->data;
	struct b2r2_control *cont = core->control;
#endif

	b2r2_log_info(cont->dev, "%s\n", __func__);

	
	b2r2_core_job_addref(job, __func__);

#ifdef CONFIG_DEBUG_FS
	
	if (job->job_state == B2R2_CORE_JOB_CANCELED)
		b2r2_log_info(cont->dev, "%s: Tile job cancelled:\n",
				__func__);
#endif

	
	b2r2_core_job_release(job, __func__);
}

static void job_callback_gen(struct b2r2_core_job *job)
{
	struct b2r2_blt_request *request =
		container_of(job, struct b2r2_blt_request, job);
	struct b2r2_core *core = (struct b2r2_core *) job->data;
	struct b2r2_control *cont = core->control;

	b2r2_log_info(cont->dev, "%s\n", __func__);

	
	b2r2_core_job_addref(job, __func__);

	b2r2_debug_buffers_unresolve(cont, request);

	
	unresolve_buf(cont, &request->user_req.src_img.buf,
		&request->src_resolved);
	unresolve_buf(cont, &request->user_req.src_mask.buf,
		&request->src_mask_resolved);
	unresolve_buf(cont, &request->user_req.dst_img.buf,
		&request->dst_resolved);

	
	
	mutex_lock(&request->instance->lock);
	if (request->user_req.flags & B2R2_BLT_FLAG_REPORT_WHEN_DONE) {
		
		list_add_tail(&request->list,
			&request->instance->report_list);
		inc_stat(cont, &cont->stat_n_jobs_in_report_list);

		
		wake_up_interruptible(
			&request->instance->report_list_waitq);

		b2r2_core_job_addref(job, __func__);
	}

	BUG_ON(request->instance->no_of_active_requests == 0);
	request->instance->no_of_active_requests--;
	if (request->instance->synching &&
			request->instance->no_of_active_requests == 0) {
		request->instance->synching = false;
		

		wake_up_interruptible_all(
			&request->instance->synch_done_waitq);
	}
	mutex_unlock(&request->instance->lock);

#ifdef CONFIG_DEBUG_FS
	
	if (job->job_state == B2R2_CORE_JOB_CANCELED) {
		char *Buf = kmalloc(sizeof(char) * 4096, GFP_KERNEL);

		b2r2_log_info(cont->dev, "%s: Job cancelled:\n", __func__);
		if (Buf != NULL) {
			sprintf_req(request, Buf, sizeof(char) * 4096);
			b2r2_log_info(cont->dev, "%s", Buf);
			kfree(Buf);
		} else {
			b2r2_log_info(cont->dev, "Unable to print the request."
				" Message buffer allocation failed.\n");
		}
	}
#endif

	
	b2r2_core_job_release(job, __func__);
}


static void tile_job_release_gen(struct b2r2_core_job *job)
{
	struct b2r2_core *core =
			(struct b2r2_core *) job->data;
	struct b2r2_control *cont = core->control;

	inc_stat(cont, &cont->stat_n_jobs_released);

	b2r2_log_info(cont->dev, "%s, first_node_address=0x%.8x, ref_count="
		"%d\n", __func__, job->first_node_address,
		job->ref_count);

	
	kfree(job);
}


static void job_release_gen(struct b2r2_core_job *job)
{
	struct b2r2_blt_request *request =
		container_of(job, struct b2r2_blt_request, job);
	struct b2r2_core *core = (struct b2r2_core *) job->data;
	struct b2r2_control *cont = core->control;

	inc_stat(cont, &cont->stat_n_jobs_released);

	b2r2_log_info(cont->dev, "%s, first_node=%p, ref_count=%d\n",
			__func__, request->first_node, request->job.ref_count);

	if (request->first_node) {
		b2r2_debug_job_done(cont, request->first_node);

		
#ifdef B2R2_USE_NODE_GEN
		b2r2_blt_free_nodes(cont, request->first_node);
#else
		b2r2_node_free(cont, request->first_node);
#endif
	}

	
	if (request->clut != NULL) {
		dma_free_coherent(cont->dev, CLUT_SIZE, request->clut,
				request->clut_phys_addr);
		request->clut = NULL;
		request->clut_phys_addr = 0;
	}
	kfree(request);
}

static int job_acquire_resources_gen(struct b2r2_core_job *job, bool atomic)
{
	
	return 0;
}
static void job_release_resources_gen(struct b2r2_core_job *job, bool atomic)
{
	
}

int b2r2_generic_blt(struct b2r2_blt_request *request)
{
	int ret = 0;
	struct b2r2_blt_rect actual_dst_rect;
	int request_id = 0;
	struct b2r2_node *last_node = request->first_node;
	int node_count;
	s32 tmp_buf_width = 0;
	s32 tmp_buf_height = 0;
	u32 tmp_buf_count = 0;
	s32 x;
	s32 y;
	const struct b2r2_blt_rect *dst_rect = &(request->user_req.dst_rect);
	const s32 dst_img_width = request->user_req.dst_img.width;
	const s32 dst_img_height = request->user_req.dst_img.height;
	const enum b2r2_blt_flag flags = request->user_req.flags;
	
	struct b2r2_work_buf work_bufs[4];
	struct b2r2_blt_rect dst_rect_tile;
	int i;
	struct b2r2_control_instance *instance = request->instance;
	struct b2r2_control *cont = instance->control;

	unsigned long long thread_runtime_at_start = 0;
	s32 nsec_active_in_b2r2 = 0;

	if (dst_rect->x + dst_rect->width <= 0 ||
			dst_rect->y + dst_rect->height <= 0 ||
			dst_img_width <= dst_rect->x ||
			dst_img_height <= dst_rect->y ||
			((flags & B2R2_BLT_FLAG_DESTINATION_CLIP) != 0 &&
			(dst_img_width <= request->user_req.dst_clip_rect.x ||
			dst_img_height <= request->user_req.dst_clip_rect.y ||
			request->user_req.dst_clip_rect.x +
			request->user_req.dst_clip_rect.width <= 0 ||
			request->user_req.dst_clip_rect.y +
			request->user_req.dst_clip_rect.height <= 0))) {
		goto zero_blt;
	}

	if (request->profile) {
		ktime_get_ts(&request->ts_start);
		thread_runtime_at_start = task_sched_runtime(current);
	}

	memset(work_bufs, 0, sizeof(work_bufs));

	b2r2_log_info(cont->dev, "%s\n", __func__);

	inc_stat(cont, &cont->stat_n_in_blt);

	
	b2r2_log_info(cont->dev,
		"src.fmt=%#010x flags=0x%.8x src.buf={%d,%d,0x%.8x}\n"
		"src.w,h={%d,%d} src.rect={%d,%d,%d,%d}\n",
		request->user_req.src_img.fmt,
		request->user_req.flags,
		request->user_req.src_img.buf.type,
		request->user_req.src_img.buf.fd,
		request->user_req.src_img.buf.offset,
		request->user_req.src_img.width,
		request->user_req.src_img.height,
		request->user_req.src_rect.x,
		request->user_req.src_rect.y,
		request->user_req.src_rect.width,
		request->user_req.src_rect.height);
	b2r2_log_info(cont->dev,
		"dst.fmt=%#010x dst.buf={%d,%d,0x%.8x}\n"
		"dst.w,h={%d,%d} dst.rect={%d,%d,%d,%d}\n"
		"dst_clip_rect={%d,%d,%d,%d}\n",
		request->user_req.dst_img.fmt,
		request->user_req.dst_img.buf.type,
		request->user_req.dst_img.buf.fd,
		request->user_req.dst_img.buf.offset,
		request->user_req.dst_img.width,
		request->user_req.dst_img.height,
		request->user_req.dst_rect.x,
		request->user_req.dst_rect.y,
		request->user_req.dst_rect.width,
		request->user_req.dst_rect.height,
		request->user_req.dst_clip_rect.x,
		request->user_req.dst_clip_rect.y,
		request->user_req.dst_clip_rect.width,
		request->user_req.dst_clip_rect.height);

	inc_stat(cont, &cont->stat_n_in_blt_synch);

	
	ret = wait_event_interruptible(instance->synch_done_waitq,
				!is_synching(instance));
	if (ret) {
		b2r2_log_warn(cont->dev, "%s: Sync wait interrupted, %d\n",
			__func__, ret);
		ret = -EAGAIN;
		dec_stat(cont, &cont->stat_n_in_blt_synch);
		goto synch_interrupted;
	}

	dec_stat(cont, &cont->stat_n_in_blt_synch);

	

	
	ret = resolve_buf(cont, &request->user_req.src_img,
		&request->user_req.src_rect, false, &request->src_resolved);
	if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Resolve src buf failed, %d\n",
			__func__, ret);
		ret = -EAGAIN;
		goto resolve_src_buf_failed;
	}

	
	ret = resolve_buf(cont, &request->user_req.src_mask,
					&request->user_req.src_rect, false,
						&request->src_mask_resolved);
	if (ret < 0) {
		b2r2_log_warn(cont->dev,
			"%s: Resolve src mask buf failed, %d\n",
			__func__, ret);
		ret = -EAGAIN;
		goto resolve_src_mask_buf_failed;
	}

	
	get_actual_dst_rect(&request->user_req, &actual_dst_rect);
	ret = resolve_buf(cont, &request->user_req.dst_img, &actual_dst_rect,
						true, &request->dst_resolved);
	if (ret < 0) {
		b2r2_log_warn(cont->dev, "%s: Resolve dst buf failed, %d\n",
			__func__, ret);
		ret = -EAGAIN;
		goto resolve_dst_buf_failed;
	}

	
	b2r2_log_info(cont->dev, "src.rbuf={%X,%p,%d} {%p,%X,%X,%d}\n",
		request->src_resolved.physical_address,
		request->src_resolved.virtual_address,
		request->src_resolved.is_pmem,
		request->src_resolved.filep,
		request->src_resolved.file_physical_start,
		request->src_resolved.file_virtual_start,
		request->src_resolved.file_len);

	b2r2_log_info(cont->dev, "dst.rbuf={%X,%p,%d} {%p,%X,%X,%d}\n",
		request->dst_resolved.physical_address,
		request->dst_resolved.virtual_address,
		request->dst_resolved.is_pmem,
		request->dst_resolved.filep,
		request->dst_resolved.file_physical_start,
		request->dst_resolved.file_virtual_start,
		request->dst_resolved.file_len);

	
	ret = b2r2_generic_analyze(request, &tmp_buf_width,
			&tmp_buf_height, &tmp_buf_count, &node_count);
	if (ret < 0) {
		b2r2_log_warn(cont->dev,
			"%s: Failed to analyze request, ret = %d\n",
			__func__, ret);
#ifdef CONFIG_DEBUG_FS
		{
			
			char *Buf = kmalloc(sizeof(char) * 4096, GFP_KERNEL);

			b2r2_log_info(cont->dev,
				"%s: Analyze failed for:\n", __func__);
			if (Buf != NULL) {
				sprintf_req(request, Buf, sizeof(char) * 4096);
				b2r2_log_info(cont->dev, "%s", Buf);
				kfree(Buf);
			} else {
				b2r2_log_info(cont->dev,
					"Unable to print the request. "
					"Message buffer allocation failed.\n");
			}
		}
#endif
		goto generate_nodes_failed;
	}

	
#ifdef B2R2_USE_NODE_GEN
	request->first_node = b2r2_blt_alloc_nodes(cont, node_count);
	if (request->first_node == NULL) {
		b2r2_log_warn(cont->dev,
			"%s: Failed to allocate nodes, ret = %d\n",
			__func__, ret);
		goto generate_nodes_failed;
	}
#else
	ret = b2r2_node_alloc(cont, node_count, &(request->first_node));
	if (ret < 0 || request->first_node == NULL) {
		b2r2_log_warn(cont->dev,
			"%s: Failed to allocate nodes, ret = %d\n",
			__func__, ret);
		goto generate_nodes_failed;
	}
#endif

	
	for (i = 0; i < tmp_buf_count; i++) {
		void *virt;
		work_bufs[i].size = tmp_buf_width * tmp_buf_height * 4;

		virt = dma_alloc_coherent(cont->dev,
				work_bufs[i].size,
				&(work_bufs[i].phys_addr),
				GFP_DMA | GFP_KERNEL);
		if (virt == NULL) {
			ret = -ENOMEM;
			goto alloc_work_bufs_failed;
		}

		work_bufs[i].virt_addr = virt;
		memset(work_bufs[i].virt_addr, 0xff, work_bufs[i].size);
	}
	ret = b2r2_generic_configure(request,
			request->first_node, &work_bufs[0], tmp_buf_count);

	if (ret < 0) {
		b2r2_log_warn(cont->dev,
			"%s: Failed to perform generic configure, ret = %d\n",
			__func__, ret);
		goto generic_conf_failed;
	}

	if (flags & B2R2_BLT_FLAG_DRY_RUN || cont->bypass)
		goto exit_dry_run;

	last_node = request->first_node;
	while (last_node && last_node->next)
		last_node = last_node->next;

	request->job.tag = (int) instance;
	request->job.data = (int) cont->data;
	request->job.prio = request->user_req.prio;
	request->job.first_node_address =
		request->first_node->physical_address;
	request->job.last_node_address =
		last_node->physical_address;
	request->job.callback = job_callback_gen;
	request->job.release = job_release_gen;
	
	request->job.acquire_resources = job_acquire_resources_gen;
	request->job.release_resources = job_release_resources_gen;

	

	
	if (!(flags & B2R2_BLT_FLAG_SRC_NO_CACHE_FLUSH) &&
			(request->user_req.src_img.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.src_img.fmt))
		
		sync_buf(cont, &request->user_req.src_img,
			&request->src_resolved,
			false, 
			&request->user_req.src_rect);

	
	if (!(flags & B2R2_BLT_FLAG_SRC_MASK_NO_CACHE_FLUSH) &&
			(request->user_req.src_mask.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.src_mask.fmt))
		
		sync_buf(cont, &request->user_req.src_mask,
			&request->src_mask_resolved,
			false, 
			NULL);

	
	if (!(flags & B2R2_BLT_FLAG_DST_NO_CACHE_FLUSH) &&
			(request->user_req.dst_img.buf.type !=
				B2R2_BLT_PTR_PHYSICAL) &&
			!b2r2_is_mb_fmt(request->user_req.dst_img.fmt))
		
		sync_buf(cont, &request->user_req.dst_img,
			&request->dst_resolved,
			true, 
			&request->user_req.dst_rect);

#ifdef CONFIG_DEBUG_FS
	
	cont->debugfs_latest_request = *request;
#endif

	mutex_lock(&instance->lock);
	instance->no_of_active_requests++;
	mutex_unlock(&instance->lock);
	y = 0;
	if (dst_rect->y < 0)
		y = -dst_rect->y;

	for (; y < dst_rect->height - tmp_buf_height &&
			y + dst_rect->y < dst_img_height - tmp_buf_height;
			y += tmp_buf_height) {
		
		struct b2r2_blt_rect dst_rect_tile;
		dst_rect_tile.y = y;
		dst_rect_tile.width = tmp_buf_width;
		dst_rect_tile.height = tmp_buf_height;

		x = 0;
		if (dst_rect->x < 0)
			x = -dst_rect->x;

		for (; x < dst_rect->width && x + dst_rect->x < dst_img_width;
				x += tmp_buf_width) {
			struct b2r2_core_job *tile_job =
				kmalloc(sizeof(*tile_job), GFP_KERNEL);
			if (tile_job == NULL) {
				b2r2_log_info(cont->dev, "%s: Failed to alloc "
						"job. Skipping tile at (x, y)="
						"(%d, %d)\n", __func__, x, y);
				continue;
			}
			tile_job->job_id = request->job.job_id;
			tile_job->tag = request->job.tag;
			tile_job->data = request->job.data;
			tile_job->prio = request->job.prio;
			tile_job->first_node_address =
					request->job.first_node_address;
			tile_job->last_node_address =
					request->job.last_node_address;
			tile_job->callback = tile_job_callback_gen;
			tile_job->release = tile_job_release_gen;
			
			tile_job->acquire_resources =
				job_acquire_resources_gen;
			tile_job->release_resources =
				job_release_resources_gen;

			dst_rect_tile.x = x;
			if (x + dst_rect->x + tmp_buf_width > dst_img_width) {
				/*
				 * Only a part of the tile can be written.
				 * Limit imposed by buffer size.
				 */
				dst_rect_tile.width =
					dst_img_width - (x + dst_rect->x);
			} else if (x + tmp_buf_width > dst_rect->width) {
				/*
				 * Only a part of the tile can be written.
				 * In this case limit imposed by dst_rect size.
				 */
				dst_rect_tile.width = dst_rect->width - x;
			} else {
				/* Whole tile can be written. */
				dst_rect_tile.width = tmp_buf_width;
			}
			b2r2_generic_set_areas(request,
				request->first_node, &dst_rect_tile);
			
			b2r2_log_info(cont->dev,
				"%s: Submitting job\n", __func__);

			inc_stat(cont, &cont->stat_n_in_blt_add);

			mutex_lock(&instance->lock);

			request_id = b2r2_core_job_add(cont, tile_job);

			dec_stat(cont, &cont->stat_n_in_blt_add);

			if (request_id < 0) {
				b2r2_log_warn(cont->dev, "%s: "
					"Failed to add tile job, ret = %d\n",
					__func__, request_id);
				ret = request_id;
				mutex_unlock(&instance->lock);
				goto job_add_failed;
			}

			inc_stat(cont, &cont->stat_n_jobs_added);

			mutex_unlock(&instance->lock);

			
			b2r2_log_info(cont->dev, "%s: Synchronous, waiting\n",
				__func__);

			inc_stat(cont, &cont->stat_n_in_blt_wait);

			ret = b2r2_core_job_wait(tile_job);

			dec_stat(cont, &cont->stat_n_in_blt_wait);

			if (ret < 0 && ret != -ENOENT)
				b2r2_log_warn(cont->dev,
					"%s: Failed to wait job, ret = %d\n",
					__func__, ret);
			else {
				b2r2_log_info(cont->dev,
					"%s: Synchronous wait done\n",
					__func__);

				nsec_active_in_b2r2 +=
					tile_job->nsec_active_in_hw;
			}
			
			b2r2_core_job_release(tile_job, __func__);
		}
	}

	x = 0;
	if (dst_rect->x < 0)
		x = -dst_rect->x;

	for (; x < dst_rect->width &&
			x + dst_rect->x < dst_img_width; x += tmp_buf_width) {
		struct b2r2_core_job *tile_job = NULL;
		if (x + tmp_buf_width < dst_rect->width &&
				x + dst_rect->x + tmp_buf_width <
				dst_img_width) {
			tile_job = kmalloc(sizeof(*tile_job), GFP_KERNEL);
			if (tile_job == NULL) {
				b2r2_log_info(cont->dev, "%s: Failed to alloc "
					"job. Skipping tile at (x, y)="
					"(%d, %d)\n", __func__, x, y);
				continue;
			}
			tile_job->job_id = request->job.job_id;
			tile_job->tag = request->job.tag;
			tile_job->data = request->job.data;
			tile_job->prio = request->job.prio;
			tile_job->first_node_address =
				request->job.first_node_address;
			tile_job->last_node_address =
				request->job.last_node_address;
			tile_job->callback = tile_job_callback_gen;
			tile_job->release = tile_job_release_gen;
			tile_job->acquire_resources =
				job_acquire_resources_gen;
			tile_job->release_resources =
				job_release_resources_gen;
		}

		dst_rect_tile.x = x;
		if (x + dst_rect->x + tmp_buf_width > dst_img_width) {
			/*
			 * Only a part of the tile can be written.
			 * Limit imposed by buffer size.
			 */
			dst_rect_tile.width = dst_img_width - (x + dst_rect->x);
		} else if (x + tmp_buf_width > dst_rect->width) {
			/*
			 * Only a part of the tile can be written.
			 * In this case limit imposed by dst_rect size.
			 */
			dst_rect_tile.width = dst_rect->width - x;
		} else {
			/* Whole tile can be written. */
			dst_rect_tile.width = tmp_buf_width;
		}
		/*
		 * y is now the last row. Either because the whole dst_rect
		 * has been processed, or because the last row that will be
		 * written to dst_img has been reached. Limits imposed in
		 * the same way as for width.
		 */
		dst_rect_tile.y = y;
		if (y + dst_rect->y + tmp_buf_height > dst_img_height)
			dst_rect_tile.height =
				dst_img_height - (y + dst_rect->y);
		else if (y + tmp_buf_height > dst_rect->height)
			dst_rect_tile.height = dst_rect->height - y;
		else
			dst_rect_tile.height = tmp_buf_height;

		b2r2_generic_set_areas(request,
			request->first_node, &dst_rect_tile);

		b2r2_log_info(cont->dev, "%s: Submitting job\n", __func__);
		inc_stat(cont, &cont->stat_n_in_blt_add);

		mutex_lock(&instance->lock);
		if (x + tmp_buf_width < dst_rect->width &&
				x + dst_rect->x + tmp_buf_width <
				dst_img_width) {
			request_id = b2r2_core_job_add(cont, tile_job);
		} else {
			request_id = b2r2_core_job_add(cont, &request->job);
		}

		dec_stat(cont, &cont->stat_n_in_blt_add);

		if (request_id < 0) {
			b2r2_log_warn(cont->dev, "%s: Failed to add tile job, "
				"ret = %d\n", __func__, request_id);
			ret = request_id;
			mutex_unlock(&instance->lock);
			if (tile_job != NULL)
				kfree(tile_job);
			goto job_add_failed;
		}

		inc_stat(cont, &cont->stat_n_jobs_added);
		mutex_unlock(&instance->lock);

		b2r2_log_info(cont->dev, "%s: Synchronous, waiting\n",
			__func__);

		inc_stat(cont, &cont->stat_n_in_blt_wait);
		if (x + tmp_buf_width < dst_rect->width &&
				x + dst_rect->x + tmp_buf_width <
				dst_img_width) {
			ret = b2r2_core_job_wait(tile_job);
		} else {
			ret = b2r2_core_job_wait(&request->job);
		}
		dec_stat(cont, &cont->stat_n_in_blt_wait);

		if (ret < 0 && ret != -ENOENT)
			b2r2_log_warn(cont->dev,
				"%s: Failed to wait job, ret = %d\n",
				__func__, ret);
		else {
			b2r2_log_info(cont->dev,
				"%s: Synchronous wait done\n", __func__);

			if (x + tmp_buf_width < dst_rect->width &&
					x + dst_rect->x + tmp_buf_width <
					dst_img_width)
				nsec_active_in_b2r2 +=
					tile_job->nsec_active_in_hw;
			else
				nsec_active_in_b2r2 +=
					request->job.nsec_active_in_hw;
		}

		if (x + tmp_buf_width < dst_rect->width &&
				x + dst_rect->x + tmp_buf_width <
				dst_img_width) {
			b2r2_core_job_release(tile_job, __func__);
		} else {
			if (request->profile) {
				struct timespec ts_stop;
				struct timespec ts_diff;
				request->nsec_active_in_cpu =
					(s64)(task_sched_runtime(current) -
						thread_runtime_at_start);
				ktime_get_ts(&ts_stop);
				ts_diff = timespec_sub(ts_stop,
					request->ts_start);
				request->total_time_nsec =
					timespec_to_ns(&ts_diff);
				request->job.nsec_active_in_hw =
					nsec_active_in_b2r2;

				b2r2_call_profiler_blt_done(request);
			}

			b2r2_core_job_release(&request->job, __func__);
		}
	}

	dec_stat(cont, &cont->stat_n_in_blt);

	for (i = 0; i < tmp_buf_count; i++) {
		dma_free_coherent(cont->dev,
			work_bufs[i].size,
			work_bufs[i].virt_addr,
			work_bufs[i].phys_addr);
		memset(&(work_bufs[i]), 0, sizeof(work_bufs[i]));
	}

	return request_id;

job_add_failed:
exit_dry_run:
generic_conf_failed:
alloc_work_bufs_failed:
	for (i = 0; i < 4; i++) {
		if (work_bufs[i].virt_addr != 0) {
			dma_free_coherent(cont->dev,
				work_bufs[i].size,
				work_bufs[i].virt_addr,
				work_bufs[i].phys_addr);
			memset(&(work_bufs[i]), 0, sizeof(work_bufs[i]));
		}
	}

generate_nodes_failed:
	unresolve_buf(cont, &request->user_req.dst_img.buf,
		&request->dst_resolved);
resolve_dst_buf_failed:
	unresolve_buf(cont, &request->user_req.src_mask.buf,
		&request->src_mask_resolved);
resolve_src_mask_buf_failed:
	unresolve_buf(cont, &request->user_req.src_img.buf,
		&request->src_resolved);
resolve_src_buf_failed:
synch_interrupted:
zero_blt:
	job_release_gen(&request->job);
	dec_stat(cont, &cont->stat_n_jobs_released);
	dec_stat(cont, &cont->stat_n_in_blt);

	b2r2_log_info(cont->dev, "b2r2:%s ret=%d", __func__, ret);
	return ret;
}
#endif 

int b2r2_control_synch(struct b2r2_control_instance *instance,
			int request_id)
{
	int ret = 0;
	struct b2r2_control *cont = instance->control;

	b2r2_log_info(cont->dev, "%s, request_id=%d\n", __func__, request_id);

	if (request_id == 0) {
		
		inc_stat(cont, &cont->stat_n_in_synch_0);

		
		mutex_lock(&instance->lock);
		if (instance->no_of_active_requests)
			instance->synching = true;
		mutex_unlock(&instance->lock);

		
		ret = wait_event_interruptible(instance->synch_done_waitq,
				!is_synching(instance));
		dec_stat(cont, &cont->stat_n_in_synch_0);
	} else {
		struct b2r2_core_job *job;

		inc_stat(cont, &cont->stat_n_in_synch_job);

		
		job = b2r2_core_job_find(cont, request_id);
		if (job) {
			
			ret = b2r2_core_job_wait(job);
			
			b2r2_core_job_release(job, __func__);
		}

		
		dec_stat(cont, &cont->stat_n_in_synch_job);
	}

	b2r2_log_info(cont->dev,
		"%s, request_id=%d, returns %d\n", __func__, request_id, ret);

	return ret;
}

static void get_actual_dst_rect(struct b2r2_blt_req *req,
					struct b2r2_blt_rect *actual_dst_rect)
{
	struct b2r2_blt_rect dst_img_bounds;

	b2r2_get_img_bounding_rect(&req->dst_img, &dst_img_bounds);

	b2r2_intersect_rects(&req->dst_rect, &dst_img_bounds, actual_dst_rect);

	if (req->flags & B2R2_BLT_FLAG_DESTINATION_CLIP)
		b2r2_intersect_rects(actual_dst_rect, &req->dst_clip_rect,
				actual_dst_rect);
}

static void set_up_hwmem_region(struct b2r2_control *cont,
		struct b2r2_blt_img *img, struct b2r2_blt_rect *rect,
		struct hwmem_region *region)
{
	s32 img_size;

	memset(region, 0, sizeof(*region));

	if (b2r2_is_zero_area_rect(rect))
		return;

	img_size = b2r2_get_img_size(cont->dev, img);

	if (b2r2_is_single_plane_fmt(img->fmt) &&
			b2r2_is_independent_pixel_fmt(img->fmt)) {
		int img_fmt_bpp = b2r2_get_fmt_bpp(cont->dev, img->fmt);
		u32 img_pitch = b2r2_get_img_pitch(cont->dev, img);

		region->offset = (u32)(img->buf.offset + (rect->y *
				img_pitch));
		region->count = (u32)rect->height;
		region->start = (u32)((rect->x * img_fmt_bpp) / 8);
		region->end = (u32)b2r2_div_round_up(
				(rect->x + rect->width) * img_fmt_bpp, 8);
		region->size = img_pitch;
	} else {
		region->offset = (u32)img->buf.offset;
		region->count = 1;
		region->start = 0;
		region->end = (u32)img_size;
		region->size = (u32)img_size;
	}
}

static int resolve_hwmem(struct b2r2_control *cont,
		struct b2r2_blt_img *img,
		struct b2r2_blt_rect *rect_2b_used,
		bool is_dst,
		struct b2r2_resolved_buf *resolved_buf)
{
	int return_value = 0;
	enum hwmem_mem_type mem_type;
	enum hwmem_access access;
	enum hwmem_access required_access;
	struct hwmem_mem_chunk mem_chunk;
	size_t mem_chunk_length = 1;
	struct hwmem_region region;

	resolved_buf->hwmem_alloc =
			hwmem_resolve_by_name(img->buf.hwmem_buf_name);
	if (IS_ERR(resolved_buf->hwmem_alloc)) {
		return_value = PTR_ERR(resolved_buf->hwmem_alloc);
		b2r2_log_info(cont->dev, "%s: hwmem_resolve_by_name failed, "
			"error code: %i\n", __func__, return_value);
		goto resolve_failed;
	}

	hwmem_get_info(resolved_buf->hwmem_alloc, &resolved_buf->file_len,
			&mem_type, &access);

	required_access = (is_dst ? HWMEM_ACCESS_WRITE : HWMEM_ACCESS_READ) |
			HWMEM_ACCESS_IMPORT;
	if ((required_access & access) != required_access) {
		b2r2_log_info(cont->dev,
			"%s: Insufficient access to hwmem (%d, requires %d)"
			"buffer.\n", __func__, access, required_access);
		return_value = -EACCES;
		goto access_check_failed;
	}

	if (!(mem_type == HWMEM_MEM_CONTIGUOUS_SYS ||
			mem_type == HWMEM_MEM_PROTECTED_SYS)) {
		b2r2_log_info(cont->dev, "%s: Hwmem buffer is scattered.\n",
			__func__);
		return_value = -EINVAL;
		goto buf_scattered;
	}

	if (resolved_buf->file_len <
			img->buf.offset +
			(__u32)b2r2_get_img_size(cont->dev, img)) {
		b2r2_log_info(cont->dev, "%s: Hwmem buffer too small. (%d < "
			"%d)\n", __func__, resolved_buf->file_len,
			img->buf.offset +
			(__u32)b2r2_get_img_size(cont->dev, img));
		return_value = -EINVAL;
		goto size_check_failed;
	}

	return_value = hwmem_pin(resolved_buf->hwmem_alloc, &mem_chunk,
							 &mem_chunk_length);
	if (return_value < 0) {
		b2r2_log_info(cont->dev, "%s: hwmem_pin failed, "
			"error code: %i\n", __func__, return_value);
		goto pin_failed;
	}
	resolved_buf->file_physical_start = mem_chunk.paddr;

	set_up_hwmem_region(cont, img, rect_2b_used, &region);
	return_value = hwmem_set_domain(resolved_buf->hwmem_alloc,
		required_access, HWMEM_DOMAIN_SYNC, &region);
	if (return_value < 0) {
		b2r2_log_info(cont->dev, "%s: hwmem_set_domain failed, "
			"error code: %i\n", __func__, return_value);
		goto set_domain_failed;
	}

	resolved_buf->physical_address =
			resolved_buf->file_physical_start + img->buf.offset;

	resolved_buf->virtual_address = hwmem_kmap(resolved_buf->hwmem_alloc);

	goto out;

set_domain_failed:
	hwmem_unpin(resolved_buf->hwmem_alloc);
pin_failed:
size_check_failed:
buf_scattered:
access_check_failed:
	hwmem_release(resolved_buf->hwmem_alloc);
resolve_failed:

out:
	return return_value;
}

static void unresolve_hwmem(struct b2r2_resolved_buf *resolved_buf)
{
	hwmem_kunmap(resolved_buf->hwmem_alloc);
	hwmem_unpin(resolved_buf->hwmem_alloc);
	hwmem_release(resolved_buf->hwmem_alloc);
}

static void unresolve_buf(struct b2r2_control *cont,
		struct b2r2_blt_buf *buf,
		struct b2r2_resolved_buf *resolved)
{
#ifdef CONFIG_ANDROID_PMEM
	if (resolved->is_pmem && resolved->filep)
		put_pmem_file(resolved->filep);
#endif
	if (resolved->hwmem_alloc != NULL)
		unresolve_hwmem(resolved);
}

static int get_fb_info(struct file *file,
		struct b2r2_resolved_buf *buf,
		__u32 img_offset)
{
#ifdef CONFIG_FB
	if (file && buf &&
			MAJOR(file->f_dentry->d_inode->i_rdev) == FB_MAJOR) {
		int i;
		for (i = 0; i < num_registered_fb; i++) {
			struct fb_info *info = registered_fb[i];

			if (info && info->dev &&
					MINOR(info->dev->devt) ==
					MINOR(file->f_dentry->d_inode->i_rdev)) {
				buf->file_physical_start = info->fix.smem_start;
				buf->file_virtual_start = (u32)info->screen_base;
				buf->file_len = info->fix.smem_len;
				buf->physical_address = buf->file_physical_start +
						img_offset;
				buf->virtual_address =
						(void *) (buf->file_virtual_start +
						img_offset);
				return 0;
			}
		}
	}
#endif
	return -EINVAL;
}

static int resolve_buf(struct b2r2_control *cont,
		struct b2r2_blt_img *img,
		struct b2r2_blt_rect *rect_2b_used,
		bool is_dst,
		struct b2r2_resolved_buf *resolved)
{
	int ret = 0;

	memset(resolved, 0, sizeof(*resolved));

	switch (img->buf.type) {
	case B2R2_BLT_PTR_NONE:
		break;

	case B2R2_BLT_PTR_PHYSICAL:
		resolved->physical_address = img->buf.offset;
		resolved->file_len = img->buf.len;
		break;

		
	case B2R2_BLT_PTR_FD_OFFSET: {
#ifdef CONFIG_ANDROID_PMEM
		if (!get_pmem_file(
				img->buf.fd,
				(unsigned long *) &resolved->file_physical_start,
				(unsigned long *) &resolved->file_virtual_start,
				(unsigned long *) &resolved->file_len,
				&resolved->filep)) {
			resolved->physical_address =
				resolved->file_physical_start +
				img->buf.offset;
			resolved->virtual_address = (void *)
				(resolved->file_virtual_start +
				img->buf.offset);
			resolved->is_pmem = true;
		} else
#endif
		{
			int fput_needed;
			struct file *file;

			file = fget_light(img->buf.fd, &fput_needed);
			if (file == NULL)
				return -EINVAL;

			ret = get_fb_info(file, resolved,
					img->buf.offset);
			fput_light(file, fput_needed);
			if (ret < 0)
				return ret;
		}

		
		if (img->buf.offset + img->buf.len >
				resolved->file_len) {
			ret = -ESPIPE;
			unresolve_buf(cont, &img->buf, resolved);
		}

		break;
	}

	case B2R2_BLT_PTR_HWMEM_BUF_NAME_OFFSET:
		ret = resolve_hwmem(cont, img, rect_2b_used, is_dst, resolved);
		break;

	default:
		b2r2_log_warn(cont->dev, "%s: Failed to resolve buf type %d\n",
			__func__, img->buf.type);

		ret = -EINVAL;
		break;

	}

	return ret;
}

static void sync_buf(struct b2r2_control *cont,
		struct b2r2_blt_img *img,
		struct b2r2_resolved_buf *resolved,
		bool is_dst,
		struct b2r2_blt_rect *rect)
{
	struct sync_args sa;
	u32 start_phys, end_phys;

	if (B2R2_BLT_PTR_NONE == img->buf.type ||
			B2R2_BLT_PTR_HWMEM_BUF_NAME_OFFSET == img->buf.type)
		return;

	start_phys = resolved->physical_address;
	end_phys = resolved->physical_address + img->buf.len;

	/*
	 * TODO: Very ugly. We should find out whether the memory is coherent in
	 * some generic way but cache handling will be rewritten soon so there
	 * is no use spending time on it. In the new design this will probably
	 * not be a problem.
	 */
	
	if (!resolved->is_pmem) {
		wmb();

		return;
	}

	if (rect == NULL ||
			(img->fmt == B2R2_BLT_FMT_YUV420_PACKED_PLANAR) ||
			(img->fmt == B2R2_BLT_FMT_YUV422_PACKED_PLANAR) ||
			(img->fmt == B2R2_BLT_FMT_YUV444_PACKED_PLANAR) ||
			(img->fmt == B2R2_BLT_FMT_YUV420_PACKED_SEMI_PLANAR) ||
			(img->fmt == B2R2_BLT_FMT_YUV422_PACKED_SEMI_PLANAR) ||
			(img->fmt ==
				B2R2_BLT_FMT_YUV420_PACKED_SEMIPLANAR_MB_STE) ||
			(img->fmt ==
				B2R2_BLT_FMT_YUV422_PACKED_SEMIPLANAR_MB_STE)) {
		sa.start = (unsigned long)resolved->virtual_address;
		sa.end = (unsigned long)resolved->virtual_address +
			img->buf.len;
		start_phys = resolved->physical_address;
		end_phys = resolved->physical_address + img->buf.len;
	} else {
		u32 bpp;	
		u32 pitch;

		switch (img->fmt) {
		case B2R2_BLT_FMT_16_BIT_ARGB4444: 
		case B2R2_BLT_FMT_16_BIT_ABGR4444: 
		case B2R2_BLT_FMT_16_BIT_ARGB1555: 
		case B2R2_BLT_FMT_16_BIT_RGB565:   
		case B2R2_BLT_FMT_CB_Y_CR_Y:
			bpp = 16;
			break;
		case B2R2_BLT_FMT_24_BIT_RGB888:   
		case B2R2_BLT_FMT_24_BIT_ARGB8565: 
		case B2R2_BLT_FMT_24_BIT_YUV888:
		case B2R2_BLT_FMT_24_BIT_VUY888:
			bpp =  24;
			break;
		case B2R2_BLT_FMT_32_BIT_ARGB8888: 
		case B2R2_BLT_FMT_32_BIT_ABGR8888: 
		case B2R2_BLT_FMT_32_BIT_AYUV8888:
		case B2R2_BLT_FMT_32_BIT_VUYA8888:
			bpp = 32;
			break;
		default:
			bpp = 12;
		}
		if (img->pitch == 0)
			pitch = (img->width * bpp) / 8;
		else
			pitch = img->pitch;

		{
			s32 x;
			s32 width;

			switch (img->fmt) {
			case B2R2_BLT_FMT_CB_Y_CR_Y:
				x = (rect->x / 2) * 2;
				width = ((rect->width + 1) / 2) * 2;
				break;
			default:
				x = rect->x;
				width = rect->width;
				break;
			}

			sa.start = (unsigned long)resolved->virtual_address +
					rect->y * pitch + (x * bpp) / 8;
			sa.end = (unsigned long)sa.start +
					(rect->height - 1) * pitch +
					(width * bpp) / 8;

			start_phys = resolved->physical_address +
					rect->y * pitch + (x * bpp) / 8;
			end_phys = start_phys +
					(rect->height - 1) * pitch +
					(width * bpp) / 8;
		}
	}


	if (is_dst) {

		
#ifdef CONFIG_SMP
		flush_l1_cache_range_all_cpus(&sa);
#else
		flush_l1_cache_range_curr_cpu(&sa);
#endif

		
		outer_flush_range(start_phys, end_phys);
	} else {
		
#ifdef CONFIG_SMP
		clean_l1_cache_range_all_cpus(&sa);
#else
		clean_l1_cache_range_curr_cpu(&sa);
#endif

		
		outer_clean_range(start_phys, end_phys);
	}
}

static bool is_report_list_empty(struct b2r2_control_instance *instance)
{
	bool is_empty;

	mutex_lock(&instance->lock);
	is_empty = list_empty(&instance->report_list);
	mutex_unlock(&instance->lock);

	return is_empty;
}

static bool is_synching(struct b2r2_control_instance *instance)
{
	bool is_synching;

	mutex_lock(&instance->lock);
	is_synching = instance->synching;
	mutex_unlock(&instance->lock);

	return is_synching;
}

static void inc_stat(struct b2r2_control *cont, unsigned long *stat)
{
	mutex_lock(&cont->stat_lock);
	(*stat)++;
	mutex_unlock(&cont->stat_lock);
}

static void dec_stat(struct b2r2_control *cont, unsigned long *stat)
{
	mutex_lock(&cont->stat_lock);
	(*stat)--;
	mutex_unlock(&cont->stat_lock);
}


#ifdef CONFIG_DEBUG_FS
static int debugfs_b2r2_blt_request_read(struct file *filp, char __user *buf,
			size_t count, loff_t *f_pos)
{
	size_t dev_size = 0;
	int ret = 0;
	char *Buf = kmalloc(sizeof(char) * 4096, GFP_KERNEL);
	struct b2r2_control *cont = filp->f_dentry->d_inode->i_private;

	if (Buf == NULL) {
		ret = -ENOMEM;
		goto out;
	}

	dev_size = sprintf_req(&cont->debugfs_latest_request, Buf,
		sizeof(char) * 4096);

	
	if (*f_pos > dev_size)
		goto out;

	if (*f_pos + count > dev_size)
		count = dev_size - *f_pos;

	if (copy_to_user(buf, Buf, count))
		ret = -EINVAL;
	*f_pos += count;
	ret = count;

out:
	if (Buf != NULL)
		kfree(Buf);
	return ret;
}

static const struct file_operations debugfs_b2r2_blt_request_fops = {
	.owner = THIS_MODULE,
	.read  = debugfs_b2r2_blt_request_read,
};

struct debugfs_reg {
	const char  name[30];
	u32   offset;
};

static const struct debugfs_reg debugfs_node_regs[] = {
	{"GROUP0.B2R2_NIP", offsetof(struct b2r2_link_list, GROUP0.B2R2_NIP)},
	{"GROUP0.B2R2_CIC", offsetof(struct b2r2_link_list, GROUP0.B2R2_CIC)},
	{"GROUP0.B2R2_INS", offsetof(struct b2r2_link_list, GROUP0.B2R2_INS)},
	{"GROUP0.B2R2_ACK", offsetof(struct b2r2_link_list, GROUP0.B2R2_ACK)},

	{"GROUP1.B2R2_TBA", offsetof(struct b2r2_link_list, GROUP1.B2R2_TBA)},
	{"GROUP1.B2R2_TTY", offsetof(struct b2r2_link_list, GROUP1.B2R2_TTY)},
	{"GROUP1.B2R2_TXY", offsetof(struct b2r2_link_list, GROUP1.B2R2_TXY)},
	{"GROUP1.B2R2_TSZ", offsetof(struct b2r2_link_list, GROUP1.B2R2_TSZ)},

	{"GROUP2.B2R2_S1CF", offsetof(struct b2r2_link_list, GROUP2.B2R2_S1CF)},
	{"GROUP2.B2R2_S2CF", offsetof(struct b2r2_link_list, GROUP2.B2R2_S2CF)},

	{"GROUP3.B2R2_SBA", offsetof(struct b2r2_link_list, GROUP3.B2R2_SBA)},
	{"GROUP3.B2R2_STY", offsetof(struct b2r2_link_list, GROUP3.B2R2_STY)},
	{"GROUP3.B2R2_SXY", offsetof(struct b2r2_link_list, GROUP3.B2R2_SXY)},
	{"GROUP3.B2R2_SSZ", offsetof(struct b2r2_link_list, GROUP3.B2R2_SSZ)},

	{"GROUP4.B2R2_SBA", offsetof(struct b2r2_link_list, GROUP4.B2R2_SBA)},
	{"GROUP4.B2R2_STY", offsetof(struct b2r2_link_list, GROUP4.B2R2_STY)},
	{"GROUP4.B2R2_SXY", offsetof(struct b2r2_link_list, GROUP4.B2R2_SXY)},
	{"GROUP4.B2R2_SSZ", offsetof(struct b2r2_link_list, GROUP4.B2R2_SSZ)},

	{"GROUP5.B2R2_SBA", offsetof(struct b2r2_link_list, GROUP5.B2R2_SBA)},
	{"GROUP5.B2R2_STY", offsetof(struct b2r2_link_list, GROUP5.B2R2_STY)},
	{"GROUP5.B2R2_SXY", offsetof(struct b2r2_link_list, GROUP5.B2R2_SXY)},
	{"GROUP5.B2R2_SSZ", offsetof(struct b2r2_link_list, GROUP5.B2R2_SSZ)},

	{"GROUP6.B2R2_CWO", offsetof(struct b2r2_link_list, GROUP6.B2R2_CWO)},
	{"GROUP6.B2R2_CWS", offsetof(struct b2r2_link_list, GROUP6.B2R2_CWS)},

	{"GROUP7.B2R2_CCO", offsetof(struct b2r2_link_list, GROUP7.B2R2_CCO)},
	{"GROUP7.B2R2_CML", offsetof(struct b2r2_link_list, GROUP7.B2R2_CML)},

	{"GROUP8.B2R2_FCTL", offsetof(struct b2r2_link_list, GROUP8.B2R2_FCTL)},
	{"GROUP8.B2R2_PMK", offsetof(struct b2r2_link_list, GROUP8.B2R2_PMK)},

	{"GROUP9.B2R2_RSF", offsetof(struct b2r2_link_list, GROUP9.B2R2_RSF)},
	{"GROUP9.B2R2_RZI", offsetof(struct b2r2_link_list, GROUP9.B2R2_RZI)},
	{"GROUP9.B2R2_HFP", offsetof(struct b2r2_link_list, GROUP9.B2R2_HFP)},
	{"GROUP9.B2R2_VFP", offsetof(struct b2r2_link_list, GROUP9.B2R2_VFP)},

	{"GROUP10.B2R2_RSF", offsetof(struct b2r2_link_list, GROUP10.B2R2_RSF)},
	{"GROUP10.B2R2_RZI", offsetof(struct b2r2_link_list, GROUP10.B2R2_RZI)},
	{"GROUP10.B2R2_HFP", offsetof(struct b2r2_link_list, GROUP10.B2R2_HFP)},
	{"GROUP10.B2R2_VFP", offsetof(struct b2r2_link_list, GROUP10.B2R2_VFP)},

	{"GROUP11.B2R2_FF0", offsetof(struct b2r2_link_list,
					GROUP11.B2R2_FF0)},
	{"GROUP11.B2R2_FF1", offsetof(struct b2r2_link_list,
					GROUP11.B2R2_FF1)},
	{"GROUP11.B2R2_FF2", offsetof(struct b2r2_link_list,
					GROUP11.B2R2_FF2)},
	{"GROUP11.B2R2_FF3", offsetof(struct b2r2_link_list,
					GROUP11.B2R2_FF3)},

	{"GROUP12.B2R2_KEY1", offsetof(struct b2r2_link_list,
				GROUP12.B2R2_KEY1)},
	{"GROUP12.B2R2_KEY2", offsetof(struct b2r2_link_list,
				GROUP12.B2R2_KEY2)},

	{"GROUP13.B2R2_XYL", offsetof(struct b2r2_link_list, GROUP13.B2R2_XYL)},
	{"GROUP13.B2R2_XYP", offsetof(struct b2r2_link_list, GROUP13.B2R2_XYP)},

	{"GROUP14.B2R2_SAR", offsetof(struct b2r2_link_list, GROUP14.B2R2_SAR)},
	{"GROUP14.B2R2_USR", offsetof(struct b2r2_link_list, GROUP14.B2R2_USR)},

	{"GROUP15.B2R2_VMX0", offsetof(struct b2r2_link_list,
				GROUP15.B2R2_VMX0)},
	{"GROUP15.B2R2_VMX1", offsetof(struct b2r2_link_list,
				GROUP15.B2R2_VMX1)},
	{"GROUP15.B2R2_VMX2", offsetof(struct b2r2_link_list,
				GROUP15.B2R2_VMX2)},
	{"GROUP15.B2R2_VMX3", offsetof(struct b2r2_link_list,
				GROUP15.B2R2_VMX3)},

	{"GROUP16.B2R2_VMX0", offsetof(struct b2r2_link_list,
				GROUP16.B2R2_VMX0)},
	{"GROUP16.B2R2_VMX1", offsetof(struct b2r2_link_list,
				GROUP16.B2R2_VMX1)},
	{"GROUP16.B2R2_VMX2", offsetof(struct b2r2_link_list,
				GROUP16.B2R2_VMX2)},
	{"GROUP16.B2R2_VMX3", offsetof(struct b2r2_link_list,
				GROUP16.B2R2_VMX3)},
};

static int debugfs_b2r2_blt_stat_read(struct file *filp, char __user *buf,
				size_t count, loff_t *f_pos)
{
	size_t dev_size = 0;
	int ret = 0;
	char *Buf = kmalloc(sizeof(char) * 4096, GFP_KERNEL);
	struct b2r2_control *cont = filp->f_dentry->d_inode->i_private;

	if (Buf == NULL) {
		ret = -ENOMEM;
		goto out;
	}

	mutex_lock(&cont->stat_lock);
	dev_size += sprintf(Buf + dev_size, "Added jobs           : %lu\n",
		cont->stat_n_jobs_added);
	dev_size += sprintf(Buf + dev_size, "Released jobs        : %lu\n",
		cont->stat_n_jobs_released);
	dev_size += sprintf(Buf + dev_size, "Jobs in report list  : %lu\n",
		cont->stat_n_jobs_in_report_list);
	dev_size += sprintf(Buf + dev_size, "Clients in open      : %lu\n",
		cont->stat_n_in_open);
	dev_size += sprintf(Buf + dev_size, "Clients in release   : %lu\n",
		cont->stat_n_in_release);
	dev_size += sprintf(Buf + dev_size, "Clients in blt       : %lu\n",
		cont->stat_n_in_blt);
	dev_size += sprintf(Buf + dev_size, "         synch       : %lu\n",
		cont->stat_n_in_blt_synch);
	dev_size += sprintf(Buf + dev_size, "           add       : %lu\n",
		cont->stat_n_in_blt_add);
	dev_size += sprintf(Buf + dev_size, "          wait       : %lu\n",
		cont->stat_n_in_blt_wait);
	dev_size += sprintf(Buf + dev_size, "Clients in synch 0   : %lu\n",
		cont->stat_n_in_synch_0);
	dev_size += sprintf(Buf + dev_size, "Clients in synch job : %lu\n",
		cont->stat_n_in_synch_job);
	dev_size += sprintf(Buf + dev_size, "Clients in query_cap : %lu\n",
		cont->stat_n_in_query_cap);
	mutex_unlock(&cont->stat_lock);

	
	if (*f_pos > dev_size)
		goto out;

	if (*f_pos + count > dev_size)
		count = dev_size - *f_pos;

	if (copy_to_user(buf, Buf, count))
		ret = -EINVAL;
	*f_pos += count;
	ret = count;

out:
	if (Buf != NULL)
		kfree(Buf);
	return ret;
}

static const struct file_operations debugfs_b2r2_blt_stat_fops = {
	.owner = THIS_MODULE,
	.read  = debugfs_b2r2_blt_stat_read,
};

static int debugfs_b2r2_bypass_read(struct file *filp, char __user *buf,
				   size_t count, loff_t *f_pos)
{
	
	char tmpbuf[4+2];
	size_t dev_size;
	int ret = 0;
	struct b2r2_control *cont = filp->f_dentry->d_inode->i_private;

	dev_size = sprintf(tmpbuf, "%02X\n", cont->bypass);

	
	if (*f_pos > dev_size)
		goto out;

	if (*f_pos + count > dev_size)
		count = dev_size - *f_pos;

	if (copy_to_user(buf, tmpbuf, count))
		ret = -EINVAL;
	*f_pos += count;
	ret = count;
out:
	return ret;
}

/**
 * debugfs_b2r2_bypass_write() - Implements debugfs write for
 *                              B2R2 Core Enable/Disable
 * @filp: File pointer
 * @buf: User space buffer
 * @count: Number of bytes to write
 * @f_pos: File position
 *
 * Returns number of bytes written or negative error code
 */
static int debugfs_b2r2_bypass_write(struct file *filp, const char __user *buf,
				    size_t count, loff_t *f_pos)
{
	u8 bypass;
	int ret = 0;
	struct b2r2_control *cont = filp->f_dentry->d_inode->i_private;

	ret = kstrtou8_from_user(buf, count, 16, &bypass);
	if (ret < 0)
		return -EINVAL;

	if (bypass)
		cont->bypass = true;
	else
		cont->bypass = false;

	*f_pos += ret;

	return ret;
}

static const struct file_operations debugfs_b2r2_bypass_fops = {
	.owner = THIS_MODULE,
	.read  = debugfs_b2r2_bypass_read,
	.write = debugfs_b2r2_bypass_write,
};
#endif

static void init_tmp_bufs(struct b2r2_control *cont,
					enum hwmem_mem_type mem_type)
{
	int i = 0;
	struct hwmem_alloc *alloc;
	struct hwmem_mem_chunk mem_chunk;
	size_t num_mem_chunks = 1;

	kref_init(&cont->tmp_buf_ref);

	for (i = 0; i < (sizeof(cont->tmp_bufs) / sizeof(struct tmp_buf)); i++) {
		alloc = hwmem_alloc(MAX_TMP_BUF_SIZE,
				HWMEM_ALLOC_HINT_WRITE_COMBINE |
				HWMEM_ALLOC_HINT_UNCACHED,
				(HWMEM_ACCESS_READ  | HWMEM_ACCESS_WRITE |
				HWMEM_ACCESS_IMPORT),
				mem_type);

		if (IS_ERR_OR_NULL(alloc)) {
			b2r2_log_warn(cont->dev, "%s alloc failed\n", __func__);
			return;
		}

		(void)hwmem_pin(alloc, &mem_chunk, &num_mem_chunks);

		cont->tmp_bufs[i].buf.virt_addr = hwmem_kmap(alloc);
		if (cont->tmp_bufs[i].buf.virt_addr == NULL) {
			hwmem_unpin(alloc);
			hwmem_release(alloc);
			b2r2_log_warn(cont->dev, "%s kmap failed\n", __func__);
			return;
		}

		cont->tmp_bufs[i].buf.phys_addr = mem_chunk.paddr;
		cont->tmp_bufs[i].buf.size = MAX_TMP_BUF_SIZE;
		cont->tmp_bufs[i].buf.mem_handle = (u32)alloc;
	}
}

int b2r2_control_init(struct b2r2_control *cont)
{
	int ret;

	mutex_init(&cont->stat_lock);

#ifdef CONFIG_B2R2_GENERIC
	
	b2r2_generic_init(cont);
#endif
	
	ret = b2r2_node_split_init(cont);
	if (ret) {
		printk(KERN_WARNING "%s: node split init fails\n", __func__);
		goto b2r2_node_split_init_fail;
	}

	b2r2_log_info(cont->dev, "%s: device registered\n", __func__);

	cont->dev->coherent_dma_mask = 0xFFFFFFFF;
	ret = b2r2_filters_init(cont);
	if (ret) {
		b2r2_log_warn(cont->dev, "%s: failed to init filters\n",
			__func__);
		goto b2r2_filter_init_fail;
	}

	
	ret = b2r2_mem_init(cont, B2R2_HEAP_SIZE,
			4, sizeof(struct b2r2_node));
	if (ret) {
		printk(KERN_WARNING "%s: initializing B2R2 memhandler fails\n",
				__func__);
		goto b2r2_mem_init_fail;
	}

#ifdef CONFIG_DEBUG_FS
	
	if (!IS_ERR_OR_NULL(cont->debugfs_root_dir)) {
		debugfs_create_file("last_request", 0664,
			cont->debugfs_root_dir,
			cont, &debugfs_b2r2_blt_request_fops);
		debugfs_create_file("stats", 0664,
			cont->debugfs_root_dir,
			cont, &debugfs_b2r2_blt_stat_fops);
		debugfs_create_file("bypass", 0664,
			cont->debugfs_root_dir,
			cont, &debugfs_b2r2_bypass_fops);
	}
#endif

	b2r2_log_info(cont->dev, "%s: done\n", __func__);

	return ret;

b2r2_mem_init_fail:
	b2r2_filters_exit(cont);
b2r2_filter_init_fail:
	b2r2_node_split_exit(cont);
b2r2_node_split_init_fail:
#ifdef CONFIG_B2R2_GENERIC
	b2r2_generic_exit(cont);
#endif
	return ret;
}

void b2r2_control_exit(struct b2r2_control *cont)
{
	if (cont) {
		b2r2_log_info(cont->dev, "%s\n", __func__);
#ifdef CONFIG_DEBUG_FS
		if (!IS_ERR_OR_NULL(cont->debugfs_root_dir)) {
			debugfs_remove_recursive(cont->debugfs_root_dir);
			cont->debugfs_root_dir = NULL;
		}
#endif
		b2r2_mem_exit(cont);
		b2r2_node_split_exit(cont);
#if defined(CONFIG_B2R2_GENERIC)
		b2r2_generic_exit(cont);
#endif
		b2r2_filters_exit(cont);
	}
}

MODULE_AUTHOR("Robert Fekete <robert.fekete@stericsson.com>");
MODULE_DESCRIPTION("ST-Ericsson B2R2 Blitter module");
MODULE_LICENSE("GPL");
