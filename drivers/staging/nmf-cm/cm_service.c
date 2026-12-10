/*
 * Copyright (C) ST-Ericsson SA 2010
 * Author: Pierre Peiffer <pierre.peiffer@stericsson.com> for ST-Ericsson.
 * License terms: GNU General Public License (GPL), version 2.
 */


#include <linux/module.h>
#include <linux/plist.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/spinlock_types.h>

#include <cm/engine/api/control/irq_engine.h>

#include "osal-kernel.h"
#include "cmld.h"
#include "cm_service.h"
#include "cm_dma.h"

static void service_tasklet_func(unsigned long);
unsigned long service_tasklet_data = 0;
DECLARE_TASKLET(cmld_service_tasklet, service_tasklet_func, 0);

void dispatch_service_msg(struct osal_msg *msg)
{
	struct list_head *head, *next;
#ifdef CONFIG_DEBUG_FS
	bool dump_flag_to_set = true;
#endif
	list_for_each_safe(head, next, &channel_list) {
		struct cm_channel_priv *channelPriv = list_entry(head, struct cm_channel_priv, entry);
		struct osal_msg *new_msg;
		size_t msg_size;

		
		if ((channelPriv->state != CHANNEL_OPEN) &&(channelPriv->state != CHANNEL_CLOSED))
		{
			pr_err("HIMANSHU:dispatch_service_msg wrong pointer encounter=%x, %d\n",(unsigned int)channelPriv,channelPriv->state);
			continue;
		} 

		if (channelPriv->state == CHANNEL_CLOSED)
			continue;
		msg_size = sizeof(new_msg->hdr) + sizeof(new_msg->d.srv);
		new_msg = kmalloc(msg_size, GFP_ATOMIC);
		if (new_msg == NULL) {
			pr_err("[CM] %s: can't allocate memory, service"
			       " message not dispatched !!\n", __func__);
			continue;
		}
		memcpy(new_msg, msg, msg_size);
		plist_node_init(&new_msg->msg_entry, 0);
#ifdef CONFIG_DEBUG_FS
		if (cmld_user_has_debugfs && dump_flag_to_set
		    && (new_msg->d.srv.srvType == NMF_SERVICE_PANIC)) {
			new_msg->d.srv.srvData.panic.panicSource
				|= DEBUGFS_DUMP_FLAG;
			dump_flag_to_set = false;
			cmld_dump_ongoing = channelPriv->proc->pid;
		}
#endif
		spin_lock_bh(&channelPriv->bh_lock);
		plist_add(&new_msg->msg_entry, &channelPriv->messageQueue);
		spin_unlock_bh(&channelPriv->bh_lock);
		wake_up(&channelPriv->waitq);
	}
}

static void service_tasklet_func(unsigned long unused)
{
	t_cm_service_type type;
	t_cm_service_description desc;
	int i=0;

	do {
		if (test_and_clear_bit(i, &service_tasklet_data)) { 
			CM_getServiceDescription(osalEnv.mpc[i].coreId, &type, &desc);

			switch (type) {
			case CM_MPC_SERVICE_PANIC: {
				struct osal_msg msg;

				msg.msg_type = MSG_SERVICE;
				msg.d.srv.srvType = NMF_SERVICE_PANIC;
				msg.d.srv.srvData.panic = desc.u.panic;

				dispatch_service_msg(&msg);
				if (osalEnv.mpc[i].coreId == SIA_CORE_ID)
					cmdma_stop_dma();
				break;
			}
			case CM_MPC_SERVICE_PRINT: {
				char msg[256];
				if (CM_ReadMPCString(osalEnv.mpc[i].coreId,
						     desc.u.print.dspAddress, msg,
						     sizeof(msg)) == CM_OK)
					printk(msg, desc.u.print.value1,
					       desc.u.print.value2);
				break;
			}
			case CM_MPC_SERVICE_TRACE:
				spin_lock_bh(&osalEnv.mpc[i].trace_reader_lock);
				if (osalEnv.mpc[i].trace_reader)
					wake_up_process(osalEnv.mpc[i].trace_reader);
				spin_unlock_bh(&osalEnv.mpc[i].trace_reader_lock);
				break;
			default:
				pr_err("[CM] %s: MPC Service Type %d not supported\n", __func__, type);
			}
			enable_irq(osalEnv.mpc[i].interrupt1);
		}
		i = (i+1) % NB_MPC;
	} while (service_tasklet_data != 0);
}
