/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * Author: Biju Das <biju.das@stericsson.com> for ST-Ericsson
 * Author: Kumar Sanghavi <kumar.sanghvi@stericsson.com> for ST-Ericsson
 * Author: Arun Murthy <arun.murthy@stericsson.com> for ST-Ericsson
 * License terms: GNU General Public License (GPL) version 2
 */

#ifndef __SHRM_DRIVER_H__
#define __SHRM_DRIVER_H__

#include <linux/module.h>
#include <linux/init.h>
#include <linux/clk.h>
#include <linux/ioport.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/spinlock.h>
#include <linux/io.h>
#include <linux/platform_device.h>
#include <linux/sysfs.h>
#include <linux/modem/modem_client.h>
#include <linux/modem/shrm/shrm.h>
#include <linux/cdev.h>
#include <linux/kthread.h>

#define ISA_DEVICES 8

#define BOOT_INIT  (0)
#define BOOT_INFO_SYNC  (1)
#define BOOT_DONE  (2)
#define BOOT_UNKNOWN (3)

struct shrm_dev {
	u8 ca_wake_irq;
	u8 ac_read_notif_0_irq;
	u8 ac_read_notif_1_irq;
	u8 ca_msg_pending_notif_0_irq;
	u8 ca_msg_pending_notif_1_irq;
	void __iomem *intr_base;
	void __iomem *ape_common_fifo_base;
	void __iomem *ape_audio_fifo_base;
	void __iomem *cmt_common_fifo_base;
	void __iomem *cmt_audio_fifo_base;

	u32 *ape_common_fifo_base_phy;
	u32 *ape_audio_fifo_base_phy;
	u32 *cmt_common_fifo_base_phy;
	u32 *cmt_audio_fifo_base_phy;

	int ape_common_fifo_size;
	int ape_audio_fifo_size;
	int cmt_common_fifo_size;
	int cmt_audio_fifo_size;
	int netdev_flag_up;
	int msr_flag;

	void __iomem *ac_common_shared_wptr;
	void __iomem *ac_common_shared_rptr;
	void __iomem *ca_common_shared_wptr;
	void __iomem *ca_common_shared_rptr;

	void __iomem *ac_audio_shared_wptr;
	void __iomem *ac_audio_shared_rptr;
	void __iomem *ca_audio_shared_wptr;
	void __iomem *ca_audio_shared_rptr;

	void __iomem *ca_reset_status_rptr;

	struct device *dev;
	struct net_device *ndev;
	struct modem *modem;
	struct isa_driver_context *isa_context;
	struct kthread_worker shm_common_ch_wr_kw;
	struct task_struct *shm_common_ch_wr_kw_task;
	struct kthread_worker shm_audio_ch_wr_kw;
	struct task_struct *shm_audio_ch_wr_kw_task;
	struct kthread_worker shm_ac_wake_kw;
	struct task_struct *shm_ac_wake_kw_task;
	struct kthread_worker shm_ca_wake_kw;
	struct task_struct *shm_ca_wake_kw_task;
	struct kthread_worker shm_ac_sleep_kw;
	struct task_struct *shm_ac_sleep_kw_task;
	struct kthread_worker shm_mod_stuck_kw;
	struct task_struct *shm_mod_stuck_kw_task;
	struct kthread_work send_ac_msg_pend_notify_0;
	struct kthread_work send_ac_msg_pend_notify_1;
	struct kthread_work shm_ac_wake_req;
	struct kthread_work shm_ca_wake_req;
	struct kthread_work shm_ca_sleep_req;
	struct kthread_work shm_ac_sleep_req;
	struct kthread_work shm_mod_reset_process;
	struct kthread_work shm_mod_reset_req;
	struct kthread_work shm_print_dbg_info;
};

struct queue_element {
	struct list_head entry;
	u32 offset;
	u32 size;
	u32 no;
};

struct message_queue {
      u8 *fifo_base;
      u32 size;
      u32 readptr;
      u32 writeptr;
      u32 no;
      spinlock_t update_lock;
      atomic_t q_rp;
      wait_queue_head_t wq_readable;
      struct list_head msg_list;
      struct shrm_dev *shrm;
};

struct isadev_context {
	struct message_queue dl_queue;
	u8 device_id;
	void *addr;
};

struct isa_driver_context {
	atomic_t is_open[ISA_DEVICES];
	struct isadev_context *isadev;
	spinlock_t common_tx;
	struct mutex tx_audio_mutex;
	struct cdev cdev;
	struct class *shm_class;
};

#endif
