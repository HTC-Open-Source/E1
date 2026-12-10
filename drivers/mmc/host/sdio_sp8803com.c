/* linux/driver/mmc/card/sdio_sp8803com.c
 *
 *
 * Copyright(C) 2012 HTC Corporation.
 * Author: Bob Song <bob_song@htc.com>
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/sched.h>
#include <linux/mutex.h>
#include <linux/seq_file.h>
#include <linux/serial_reg.h>
#include <linux/circ_buf.h>
#include <linux/tty.h>
#include <linux/tty_flip.h>
#include <linux/kfifo.h>
#include <linux/slab.h>
#include <linux/gpio.h>
#include <linux/device.h>
#include <linux/scatterlist.h>
#include <linux/completion.h>

#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#include <linux/clk.h>
#include <linux/wakelock.h>
#include <linux/interrupt.h>
#include <linux/wait.h>
#include <linux/time.h>
#include <linux/kthread.h>
#include <linux/semaphore.h>

#include <linux/mmc/core.h>
#include <linux/mmc/card.h>
#include <linux/mmc/host.h>
#include <linux/mmc/sdio_func.h>
#include <linux/mmc/sdio_ids.h>
#include <linux/debugfs.h>
#include "sdio_sp8803com.h"

#ifdef SDIO_SP8803COM_WRITE
DEFINE_MUTEX(sdio_tx_lock);
DEFINE_MUTEX(sdio_write_buf_lock);
#endif
#ifdef SDIO_WORKER_WRITE
DEFINE_MUTEX(sdio_tx_lock);
#endif
DEFINE_MUTEX(sdio_tty_lock);
DEFINE_MUTEX(sdio_rx_lock);
DEFINE_MUTEX(sdio_push_lock);

int push_sdio_tty_fail = 0;
int has_received_len = 0;
int modem_is_on = 1;
int sdio_in_suspend = 0;
int sdio_removed = 0;
const char *modem_mmc_id = "mmc1";
#ifdef SDIO_TTY_DEBUG
static void sdio_tty_dbg_createhost(struct sdio_tty_dev *port);
static struct dentry *sdio_debugfs_dir;
static struct dentry *sdio_debugfs_file;
static int  sdio_tty_dbg_init(void);
unsigned int header_rx_count = 0;
unsigned int data_rx_count = 0;
unsigned int data_rx_size = 0;
unsigned int irqcount = 0;
unsigned int unthrottle_count = 0;
#endif

int sdio_platform_tty_throttle_status()
{
	return push_sdio_tty_fail ;
}

inline static void sp8803com_sdio_read_buf_clear(struct sdio_tty_dev *port)
{
	port->rx_data_len = 0;
}

#ifdef SDIO_SP8803COM_WRITE
inline static int sp8803com_sdio_write_buf_length(void)
{
	return sdio_dev->tx_data_len;
}

static void sp8803com_sdio_write_buf_clear(void)
{
	sdio_dev->tx_data_len = 0;
}
#endif

static int bp_ap2(void)
{
	int is_on;

	is_on = gpio_get_value(BP_TO_AP);

	sp8803com_pr_info("bp_ap2 gpio[%d] level = %d\n", BP_TO_AP, is_on);

	return is_on;
}

static void buf_req_retry(unsigned long param)
{
	struct sdio_tty_dev *port = (struct sdio_tty_dev *)param;

	FUNC_ENTER();

	if (!port) {
		sp8803com_pr_err("NULL tty info\n");
		return ;
	}
	sp8803com_pr_info("require retry\n");

	FUNC_EXIT();
}

static int sdio_tty_claim_func(struct sdio_tty_dev *port)
{
	mutex_lock(&port->func_lock);
	if (unlikely(!port->func)) {
		mutex_unlock(&port->func_lock);
		return -ENODEV;
	}
	if (likely(port->in_sdio_uart_irq != current)) {
		sp8803com_pr_info("SDIO claim host\n");
		sdio_claim_host(port->func);
	}
	mutex_unlock(&port->func_lock);
	return 0;
}

static inline void sdio_tty_release_func(struct sdio_tty_dev *port)
{
	if (likely(port->in_sdio_uart_irq != current)) {
		sp8803com_pr_info("SDIO release host\n");
		sdio_release_host(port->func);
	}
}

static void sdio_sp8803com_show_header(unsigned char * buf, int len)
{
	int i = 0;

	FUNC_ENTER();

	sp8803com_pr_info("show header: %d\n", len);

	for (i = 0; (i < len)&&(i<64); i++) {
		sp8803com_pr_warn("show header: buf[%d] = 0x%x\n", i, buf[i]);
	}

	FUNC_EXIT();
}

static int modem_detect_card(unsigned int mtime)
{
	/* HACK!!!
	 * Rely on mmc->class_dev.class set in mmc_alloc_host
	 * Tricky part: a new mmc hook is being(temporary) created
	 * to discover mmc_host class.
	 * Do you know more elegant way how to enumerate mmc_hosts?
	 */
	struct mmc_host *mmc = NULL;
	struct class_dev_iter iter;
	struct device *dev;
	int ret = 0;

	mmc = mmc_alloc_host(0, NULL);
	if (!mmc) {
		ret =  -ENOMEM;
		goto out;
	}

	BUG_ON(!mmc->class_dev.class);
	class_dev_iter_init(&iter, mmc->class_dev.class, NULL, NULL);
	for (;;) {
		dev = class_dev_iter_next(&iter);
		if (!dev) {
			sp8803com_pr_err("%s is not found.\n",
				modem_mmc_id);
			ret = -1;
			break;
		} else {
			struct mmc_host *host = container_of(dev,
				struct mmc_host, class_dev);
			if (dev_name(&host->class_dev) &&
				strcmp(dev_name(&host->class_dev),
					modem_mmc_id))
				continue;

			mmc_detect_change(host, msecs_to_jiffies(mtime));

			ret = 0;
			break;
		}
	}
	mmc_free_host(mmc);
out:
	return ret;
}

void modem_detect(bool on,unsigned int mtime)
{
	int ret;
	FUNC_ENTER();

	if (on) {
		modem_is_on = 1;
	} else {
		modem_is_on = 0;
	}

	ret = modem_detect_card(mtime);
	if (ret) {
		sp8803com_pr_err("modem sdio detect failed.\n");
	}
	FUNC_EXIT();
}

static inline unsigned int sdio_in(struct sdio_tty_dev *port, int offset)
{
	unsigned char c;
	c = sdio_readb(port->func, offset, NULL);
	return c;
}

static inline void sdio_out(struct sdio_tty_dev *port, int offset, int value)
{
	sdio_writeb(port->func, value, offset, NULL);
}

static unsigned int sdio_read(struct sdio_func *func, void *dst,
	unsigned int addr, int count)
{
	int ret = 0;
	int len = 0;

	FUNC_ENTER();
	ret = sdio_set_block_size(sdio_dev->func, 256);
	if (ret) {
		sp8803com_pr_err("set block size failed with ret = %d\n", ret);
		return ret;
	}

	len = count + ((count%64==0)? 0: (64-count%64));

	ret = sdio_readsb(func, dst, addr, count);

	FUNC_EXIT();

	return ret;
}

static unsigned int sdio_write(struct sdio_func *func, unsigned int addr,
	void *src, int count)
{
	int ret = 0;

	FUNC_ENTER();

	ret = sdio_set_block_size(sdio_dev->func, 256);
	if (ret) {
		sp8803com_pr_err("set block size failed with ret = %d\n", ret);
		return ret;
	}

	ret = sdio_memcpy_toio(func, addr, src, count);

	FUNC_EXIT();

	return ret;
}

void sdio_sp8803com_tty_retry_read(void)
{
	wake_up_interruptible(&(sdio_dev->sdio_tty_unthrottle_wq));
}

inline int sp8803com_sdio_tty_read_avail(struct sdio_tty_dev *port)
{
	int available = 0;
	available = sdio_dev->rx_data_len <= 1024?sdio_dev->rx_data_len:1024;
	return available;
}

#ifdef SDIO_SP8803COM_WRITE
inline int sp8803com_sdio_tty_write_avail(void)
{
	return SDIO_SP8803COM_BUFFER_SIZE - sdio_dev->tx_data_len;
}
#endif

/*the below is for tty  driver*/
ssize_t sp8803com_sdio_tty_read(struct file *file, unsigned char *buf, size_t count)
{
	int res = 0;
	int cpy_len  = 0;

	FUNC_ENTER();
	sp8803com_pr_info("sdio_dev->rx_data_len = %d\n", sdio_dev->rx_data_len);
	sp8803com_pr_info("count = %d\n", count);
	sp8803com_pr_info("has_received_len =%d\n", has_received_len);
	if (has_received_len >= SDIO_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err("please check read buf, has reveived len is wrong\n");
		has_received_len = 0;
		sdio_dev->rx_data_len = 0;
		return 0;
	}

	cpy_len = count > sdio_dev->rx_data_len? sdio_dev->rx_data_len : count;

	if (has_received_len + cpy_len > SDIO_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err("overflow, please check it\n");
		has_received_len = 0;
		sdio_dev->rx_data_len = 0;
		return 0;
	}
	memcpy(buf, sdio_dev->rx_data_buf + has_received_len, cpy_len);

	res = cpy_len;
	sdio_dev->rx_data_len -= cpy_len;

	if (sdio_dev->rx_data_len > 0) {
		sp8803com_pr_info("still need to read data from sdio driver\n");
		has_received_len += cpy_len;
	} else {
		has_received_len = 0;
	}

	FUNC_EXIT();

	return res;
}
#ifdef SDIO_SP8803COM_WRITE
ssize_t sp8803com_sdio_tty_write(struct file *file, unsigned char *buf, size_t count)
{
	int rc = 0;

	FUNC_ENTER();

	if (sdio_dev->tx_data_len + count > SDIO_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_info("enter block mode\n");
		wait_event_interruptible(sdio_dev->sdio_tty_write_wq,
				((sp8803com_sdio_write_buf_length() == 0)));
	}

	if (sdio_dev->tx_data_len + count > SDIO_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err(" tty write data leng too long\n");
		return -1;
	}

	mutex_lock(&sdio_write_buf_lock);

	if (sdio_dev->tx_data_len != 0) {
		sp8803com_pr_info(" tty write data begin to pack data\n");
	}

	memcpy(sdio_dev->tx_data_buf + sdio_dev->tx_data_len, buf, count);
	sdio_dev->tx_data_len += count;

	rc = count;

	mutex_unlock(&sdio_write_buf_lock);

	wake_up_interruptible(&(sdio_dev->sdio_write_wq));

	FUNC_EXIT();
	return rc;
}
#endif

static void sdio_tty_read()
{
	unsigned char *ptr;
	int avail = 0;
	struct sdio_tty_dev *port;
	struct tty_struct *tty;

	FUNC_ENTER();

	port = sdio_dev;

	if (!port) {
		sp8803com_pr_err("NULL tty info\n");
		sp8803com_sdio_read_buf_clear(port);
		return;
	}

	tty = port->tty;
	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		sp8803com_sdio_read_buf_clear(port);
		return;
	}

	mutex_lock(&sdio_push_lock);

	if (port->opened == 0) {
		sp8803com_pr_warn("tty already closed\n");
		sp8803com_sdio_read_buf_clear(port);
		mutex_unlock(&sdio_push_lock);
		return;
	}

	push_sdio_tty_fail = 0;
	for (;;) {
		/*check whether exist available space */
		avail = sp8803com_sdio_tty_read_avail(port);
		if (avail == 0) {
			sp8803com_pr_info("tty read finished, no available\n");
			break;
		}

		if (port->opened == 0) {
			sp8803com_pr_warn("tty already closed\n");
			sp8803com_sdio_read_buf_clear(port);
			break;
		}

		/*apply available space*/
		avail = tty_prepare_flip_string(tty, &ptr, avail);
		sp8803com_pr_info("apply available space = %d\n", avail);

		if (avail <= 0) {
			push_sdio_tty_fail = 1;
			if (!timer_pending(&port->buf_req_timer)) {
				init_timer(&port->buf_req_timer);
				port->buf_req_timer.expires = jiffies +
							((300 * HZ)/1000);
				port->buf_req_timer.function = buf_req_retry;
				port->buf_req_timer.data = (unsigned long)port;
				add_timer(&port->buf_req_timer);
			}
			mutex_unlock(&sdio_push_lock);
			return;
		}

		avail = sp8803com_sdio_tty_read(NULL, ptr, avail);
		sp8803com_pr_info("real read avail = %d\n", avail);

		if (avail <= 0) {
			sp8803com_pr_warn("can not read\n");
		}

		tty_flip_buffer_push(tty);

	}
	mutex_unlock(&sdio_push_lock);

	FUNC_EXIT();
}

static size_t sdio_sp8803com_process_header(void)
{
	struct sdio_sp8803com_modem_packet_t *packet;
	int ret = 0;
	unsigned char *data_buf=NULL;

	FUNC_ENTER();

	packet = (struct sdio_sp8803com_modem_packet_t *)(sdio_dev->rx_buf.buf_8);
	memset(sdio_dev->rbuf, 0, 4096);

	ret = sdio_read(sdio_dev->func, sdio_dev->rx_buf.buf_8, SP8803COM_ADDR, 64);

	if (ret < 0) {
		sp8803com_pr_err("sdio read header fail\n");
		return ret;
	}

	if (packet->header.head_tag != SDIO_SP8803COM_MODEM_PACKET_HEADER_TAG) {
		printk("SDIO_SP8803 header = 0x%08x,0x%08x,%08d,0x%08x\n",
					packet->header.head_tag,packet->header.packet_type,packet->header.len,packet->header.reserved);
		ret = -EIO;
		FUNC_EXIT();
		return ret;
	}

	if (packet->header.packet_type != SDIO_SP8803COM_MODEM_PACKET_TYPE) {
		sp8803com_pr_err("error header type = %08x, real type = %08x \n", packet->header.packet_type, SDIO_SP8803COM_MODEM_PACKET_TYPE);
		sdio_sp8803com_show_header((unsigned char*) packet, sizeof(struct sdio_sp8803com_modem_packet_t));

		ret = -EIO;
		FUNC_EXIT();
		return ret;
	}

	/*begin to receive data*/
	data_buf= sdio_dev->rx_data_buf;

	sdio_dev->rx_data_len = packet->header.len;

	sp8803com_pr_info("data_len = %d\n", sdio_dev->rx_data_len);

	sdio_dev->header_read = 1;

	/*Debug use*/
#ifdef SDIO_TTY_DEBUG
	header_rx_count++;
	data_rx_size += sdio_dev->rx_data_len;
#endif
	FUNC_EXIT();

	return ret;
}

static size_t sdio_sp8803com_process_data(void)
{
	int raw_data_len = 0;
	int copy_len = 0;
	int send_len = 0;
	int ret = 0;
	unsigned char *data_buf=NULL;

	FUNC_ENTER();

	memset(sdio_dev->rbuf, 0, SDIO_SP8803COM_BUFFER_SIZE);

	data_buf= sdio_dev->rx_data_buf;

	raw_data_len = sdio_dev->rx_data_len;

	copy_len = raw_data_len > SDIO_SP8803COM_BUFFER_SIZE ? SDIO_SP8803COM_BUFFER_SIZE: raw_data_len;

	send_len = raw_data_len > SDIO_SP8803COM_BUFFER_SIZE ? SDIO_SP8803COM_BUFFER_SIZE:
							sdio_align_size(sdio_dev->func, raw_data_len);

	if (send_len > SDIO_SP8803COM_BUFFER_SIZE)
		send_len = SDIO_SP8803COM_BUFFER_SIZE;

	sp8803com_pr_info("SDIO data length %d\n", copy_len);
	ret = sdio_read(sdio_dev->func, sdio_dev->rx_buf.buf_8, SP8803COM_ADDR, send_len);

	if (ret < 0) {
		sp8803com_pr_err("sdio read fail\n");
		sdio_dev->header_read = 0;
		return ret;
	}

	/*sdio_dev->rx_data_len -= copy_len;*/
	memcpy(data_buf, sdio_dev->rx_buf.buf_8, copy_len);
	/*Debug use*/
#ifdef SDIO_TTY_DEBUG
	data_rx_count++;
#endif
	FUNC_EXIT();

	return ret;
}

static void sdio_sp8803com_rx(void)
{
	int ret = 0;
	FUNC_ENTER();

	if (sdio_removed == 1){
		sp8803com_pr_warn("Sdio_sp8803com_already removed");
		return;
	}

	ret = sdio_tty_claim_func(sdio_dev);
	if (ret)
		return;

	if (sdio_dev->opened == 1) {
		sdio_dev->status = SDIO_IO_ONGOING;
		ret = sdio_enable_func(sdio_dev->func);
		if (ret)
			goto fail_enable;

		ret = sdio_set_block_size(sdio_dev->func, SDIO_BLOCK_SIZE);
		if (ret) {
			sp8803com_pr_err("Set block size failed with ret = %d\n", ret);
			goto disable_func;
		}

		if (!sdio_dev->header_read) {
			ret = sdio_sp8803com_process_header();
			if (ret != 0)
				goto header_error;
			sp8803com_pr_info("Sdio_sp8803com_process_header");
		} else {
			sdio_dev->header_read = 0;
			ret = sdio_sp8803com_process_data();
			sp8803com_pr_info("Sdio_sp8803com_process_data");
			if ((ret == 0) && (sdio_dev->rx_data_len > 0)) {
				sp8803com_pr_info("Sdio_sp8803com_rx sdio_dev->rx_data_len  = %d\n", sdio_dev->rx_data_len);
				sdio_tty_read();
			} else {
				sp8803com_sdio_read_buf_clear(sdio_dev);
			}
		}
	}

	/*sdio_dev->mdm_to_ap2 = 0;*/
	sdio_tty_release_func(sdio_dev);

	sdio_dev->status = SDIO_VALID;
	if (sdio_dev->opened == 0) {
		 sp8803com_pr_info("system closed, sdio release\n");
		 sp8803com_sdio_read_buf_clear(sdio_dev);
		 if (!list_empty(&(sdio_dev->sdio_tty_close_wq.task_list))) {
			 wake_up(&(sdio_dev->sdio_tty_close_wq));
		 }
	}

	FUNC_EXIT();
	return;

header_error:
	sp8803com_sdio_read_buf_clear(sdio_dev);

disable_func:
	/*sdio_disable_func(sdio_dev->func);*/
	/*Disable function will cause sp_modem data transfer error*/

fail_enable:
	sdio_tty_release_func(sdio_dev);

	FUNC_EXIT();
	return;
}

static int sdio_sp8803com_rx_thread(void *data)
{
	FUNC_ENTER();

	set_current_state(TASK_INTERRUPTIBLE);
	while (!kthread_should_stop()) {
		wait_event_interruptible(sdio_dev->sdio_read_wq,
					   ((1 == sdio_dev->mdm_to_ap2)
						||(sdio_dev->rx_data_len > 0)
							|| (sdio_dev->remove_pending == 1)));

		if (sdio_dev->remove_pending == 1) {
			sp8803com_pr_warn("sdio_sp8803com_rx_thread closed\n");
			sdio_dev->remove_pending = 0;
			break;
		}

		if (sdio_dev->opened == 1) {
			mutex_lock(&sdio_rx_lock);
			if (sdio_dev->status == SDIO_OPENING) {
				sdio_dev->status = SDIO_VALID;
				msleep(100);
			}

			if ((sdio_dev->rx_data_len > 0)&&(sdio_dev->header_read == 0)) {
				if (wait_event_interruptible_timeout(sdio_dev->sdio_tty_unthrottle_wq,
					(sdio_platform_tty_throttle_status() == 0), msecs_to_jiffies(300)) == 0) {
#ifdef SDIO_TTY_DEBUG
					if (unthrottle_count++ >= 10) {
						sp8803com_pr_warn("Not receive unthrottle event\n");
						unthrottle_count = 1;
					}
#endif
				}
				if (sdio_dev->opened == 1)
					sdio_tty_read();
				else {
					sp8803com_pr_warn("Tty closed when pushing\n");
					sp8803com_sdio_read_buf_clear(sdio_dev);
				}
			}

			if ((1 == sdio_dev->mdm_to_ap2) && (1 == sdio_dev->opened)) {
				if ((sdio_dev->rx_data_len == 0)||(sdio_dev->header_read == 1)) {
					sdio_dev->mdm_to_ap2 = 0;
					sdio_sp8803com_rx();
				}
			}
			mutex_unlock(&sdio_rx_lock);
		} else {
			sp8803com_pr_warn("tty already closed\n");
			sdio_dev->mdm_to_ap2 = 0;
			sdio_dev->header_read = 0;
			sdio_dev->rx_data_len = 0;
		}
	}
	set_current_state(TASK_RUNNING);
	FUNC_EXIT();

	return 0;
}

#ifdef SDIO_WORKER_WRITE
static size_t modem_sdio_write(struct sdio_tty_dev *port, int addr,
		void *buf, size_t len)
{
	int ret = 0;
	int send_len = 0;

	FUNC_ENTER();

	ret = sdio_tty_claim_func(sdio_dev);
	if (ret)
		return ret;

	if (sdio_dev->opened == 1) {
		ret = sdio_enable_func(sdio_dev->func);
		if (ret)
			goto fail_enable;

		ret = sdio_set_block_size(sdio_dev->func, SDIO_BLOCK_SIZE);
		if (ret) {
			sp8803com_pr_err("set block size failed with ret = %d\n", ret);
			goto disable_func;
		}
	}

	send_len = sdio_align_size(sdio_dev->func, len);

	ret = sdio_write(port->func, SP8803COM_ADDR, buf, send_len);

	sdio_tty_release_func(sdio_dev);
	FUNC_EXIT();
	return ret;

disable_func:
	/*sdio_disable_func(sdio_dev->func);*/
	/*Disable function will cause data transfer error*/

fail_enable:
	sdio_tty_release_func(sdio_dev);

	FUNC_EXIT();
	return ret;
}


static void sdio_write_port_work(struct work_struct *work)
{
	struct sdio_tty_dev *port;
	unsigned int count;
	unsigned int left, todo;
	unsigned int write_len;
	unsigned int fifo_size;
	unsigned long flags = 0;

	port = container_of(work, struct sdio_tty_dev, write_work);

	FUNC_ENTER();

	mutex_lock(&sdio_tx_lock);

	spin_lock_irqsave(&port->write_lock, flags);
	count = kfifo_len(&port->transmit_fifo);
	spin_unlock_irqrestore(&port->write_lock, flags);

	if (count == 0) {
		mutex_unlock(&sdio_tx_lock);
		return;
	}
	port->status = SDIO_IO_ONGOING;
	left = count;

/*
 *	Need to add data packet related process
 */
	do {
		todo = left;
		memset(port->trans_buffer, 0, SDIO_SP8803COM_BUFFER_SIZE);
		fifo_size = kfifo_out_locked(&port->transmit_fifo, port->trans_buffer, todo, &port->write_lock);
		if (todo != fifo_size) {
			sp8803com_pr_err("port todo !=  kfifo lock out size.\n");
			todo = fifo_size;
		}

		write_len = (todo + 4 + 3) & ~0x03;  /* Round up to nearest multiple of 4 */

		if (sdio_removed == 0)
			modem_sdio_write(port, 0x00, port->trans_buffer, write_len);
		else {
			sp8803com_pr_warn("Sdio_sp8803com_already removed");
			break;
		}

		left -= todo;
	} while (left);

	port->status = SDIO_VALID;
	if (sdio_dev->opened == 0) {
		 sp8803com_pr_info("system closed, sdio release\n");
		 if (!list_empty(&(port->sdio_tty_close_wq.task_list))) {
			 wake_up(&(sdio_dev->sdio_tty_close_wq));
		 }
	}

	mutex_unlock(&sdio_tx_lock);
	FUNC_EXIT();
}

#endif


#ifdef SDIO_SP8803COM_WRITE
static size_t sdio_sp8803com_write_modem_data(void)
{
	int ret;
	int send_len, len;
	int copy_len = 0;
	const unsigned char *send_buf;

		FUNC_ENTER();

	mutex_lock(&sdio_write_buf_lock);

	ret = 0;
	len = sdio_dev->tx_data_len;
	send_buf = sdio_dev->tx_data_buf;

/*
 *	Need to add data packet related process
 */
	copy_len = len;
	memcpy((u8 *) sdio_dev->tx_buf.buf_8, (u8 *) send_buf,
				   copy_len);

	sp8803com_sdio_write_buf_clear();

	if (!list_empty(&(sdio_dev->sdio_tty_write_wq.task_list))) {
		wake_up_interruptible(&(sdio_dev->sdio_tty_write_wq));
	}
	mutex_unlock(&sdio_write_buf_lock);
	ret = sdio_tty_claim_func(sdio_dev);
	if (ret)
		return ret;

	send_len = sdio_align_size(sdio_dev->func, len);

	ret = sdio_write(sdio_dev->func, SP8803COM_ADDR, sdio_dev->tx_buf.buf_8, send_len);

	sdio_tty_release_func(sdio_dev);
	FUNC_EXIT();
	return ret;
}

static int sdio_sp8803com_tx(const unsigned char * buf, unsigned short len)
{
	int ret = 0;

	FUNC_ENTER();

/*
 *	Need to add handshake process
 */
	ret = sdio_sp8803com_write_modem_data();

	if (ret != 0) {
		sp8803com_pr_err("sdio write fail\n");
		ret = -2;
	}

	FUNC_EXIT();

	return ret;
}

static ssize_t sdio_sp8803com_xmit_buf(unsigned char *buf, ssize_t len)
{
	int ret = 0;
	FUNC_ENTER();

/*
 *	Need to add resend mechanism
 */
	ret = sdio_sp8803com_tx(buf, len);

	if (ret != 0) {
		sp8803com_pr_err("modem no response, ret = %d\n", ret);

		sp8803com_sdio_write_buf_clear();

		if (!list_empty(&(sdio_dev->sdio_tty_write_wq.task_list))) {
			wake_up_interruptible(&(sdio_dev->sdio_tty_write_wq));
		}
	}

	FUNC_EXIT();

	return ret;
}

static int sdio_sp8803com_tx_thread(void *data)
{
	FUNC_ENTER();

	set_current_state(TASK_INTERRUPTIBLE);
	while (!kthread_should_stop()) {
		wait_event_interruptible(sdio_dev->sdio_write_wq,
			((sp8803com_sdio_write_buf_length() != 0) && (sdio_dev->opened ==1)));

		mutex_lock(&sdio_tx_lock);
		sdio_sp8803com_xmit_buf(sdio_dev->tx_data_buf, sdio_dev->tx_data_len);
		mutex_unlock(&sdio_tx_lock);
	}
	set_current_state(TASK_RUNNING);

	sp8803com_pr_err(" the thread is stop, need check\n");
	FUNC_EXIT();
	return 0;
}
#endif

static void sdio_tty_dev_destroy(struct kref *kref)
{
	struct sdio_tty_dev *port =
		container_of(kref, struct sdio_tty_dev, kref);
	kfree(port);
}

static void sdio_tty_dev_put(struct sdio_tty_dev *port)
{
	kref_put(&port->kref, sdio_tty_dev_destroy);
}

static void sdio_tty_dev_remove(struct sdio_tty_dev *port)
{
	struct sdio_func *func;

	mutex_lock(&port->func_lock);
	func = port->func;

	port->func = NULL;
	/*sdio_disable_func(sdio_dev->func);*/
	/*Disable function will cause data transfer error*/

	mutex_unlock(&port->func_lock);

	sdio_tty_dev_put(port);
}

static irqreturn_t modem_ap2_handler(int irq, void *dev) {
	struct sdio_tty_dev *port = dev;

	FUNC_ENTER();

	if (bp_ap2() && modem_is_on && port->opened && !sdio_removed) {
		port->mdm_to_ap2 = 1;

#ifdef SDIO_TTY_DEBUG
		irqcount++;
#endif
		sp8803com_pr_info("mdm_to_ap2 = %d\n", port->mdm_to_ap2);
		wake_up_interruptible(&(port->sdio_read_wq));
	}

	FUNC_EXIT();

	return IRQ_HANDLED;
}

static int sp8803com_sdio_irq_enable(struct sdio_tty_dev *port)
{
	int retval = 0;
	FUNC_ENTER();

	if (port->enable_irq || sdio_removed) {
		FUNC_EXIT();
		return 0;
	}
	port->mdm_ap2_irq= gpio_to_irq(BP_TO_AP);

	sp8803com_pr_info("mdm_ap2_irq %d\n", port->mdm_ap2_irq);
	retval = request_irq(port->mdm_ap2_irq, modem_ap2_handler,
				IRQF_TRIGGER_RISING,
						 "mdm_to_ap2", port);
	irq_set_irq_wake(port->mdm_ap2_irq, 1);

	if (retval) {
		sp8803com_pr_err("Modem AP2 handler install failed retval = %d!\n", retval);
		goto err_bp_ap_irq;
	}

	port->enable_irq = true;

	FUNC_EXIT();

	return retval;

err_bp_ap_irq:
	return retval;
}

static void sp8803com_sdio_irq_disable(struct sdio_tty_dev *port)
{
	FUNC_ENTER();

	if (port->enable_irq) {
		port->enable_irq = false;
		irq_set_irq_wake(port->mdm_ap2_irq, 0);
		free_irq(port->mdm_ap2_irq, port);
	}

	FUNC_EXIT();
}

static void sp8803com_sdio_wake_lock(struct sdio_tty_dev *port)
{
	FUNC_ENTER();

	if (!port->wakelock_held) {
		wake_lock(&port->sdio_wake_lock);
		port->wakelock_held = true;
	}

	FUNC_EXIT();
}

static void sp8803com_sdio_wake_unlock(struct sdio_tty_dev *port)
{
	FUNC_ENTER();

	if (port->wakelock_held) {
		wake_unlock(&port->sdio_wake_lock);
		port->wakelock_held = false;
	}

	FUNC_EXIT();
}

static int sdio_tty_open(struct tty_struct *tty, struct file *filp)
{
	struct sdio_tty_dev *port;

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}
	FUNC_ENTER();

	mutex_lock(&sdio_tty_lock);

	port = tty->driver_data = sdio_dev;

	if (port->open_count++ == 0)
		port->tty = tty;
	else {
		sp8803com_pr_warn("already open %d times\n", port->open_count);
		mutex_unlock(&sdio_tty_lock);
		FUNC_EXIT();
		return 0;
	}

	push_sdio_tty_fail = 0;
	port->throttle_flag = 0;
	port->rx_data_len = 0;
	has_received_len = 0;
	port->status = SDIO_VALID;
	sdio_dev->header_read = 0;

	sp8803com_pr_info("sp8803com sdio_tty opencount %d\n", port->open_count);

	/*
	 * Set the TTY IO error marker - we will only clear this
	 * once we have successfully opened the port.
	 */
	set_bit(TTY_IO_ERROR, &tty->flags);

	port->remove_pending = 0;
	sdio_dev->status = SDIO_OPENING;

	sp8803com_sdio_wake_lock(port);
	sp8803com_sdio_irq_enable(port);

	port->opened = 1;

	clear_bit(TTY_IO_ERROR, &tty->flags);

	sp8803com_pr_warn("sp8803com sdio_tty opened\n");

	mutex_unlock(&sdio_tty_lock);

	FUNC_EXIT();

	return 0;
}

static void sdio_tty_close(struct tty_struct *tty, struct file * filp)
{
	struct sdio_tty_dev *port;
	int ret = 0;
	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return;
	}

	port = tty->driver_data;

	if (!port) {
		sp8803com_pr_err("NULL tty driver data\n");
		return;
	}

	if (--port->open_count == 0) {
		mutex_lock(&sdio_tty_lock);
		/*port->tty = 0;*/
		/*tty->driver_data = 0;*/
		del_timer(&port->buf_req_timer);
	} else {
		sp8803com_pr_warn("still need close more time = %d\n", port->open_count);
		return;
	}

	sp8803com_sdio_irq_disable(port);

	mutex_lock(&sdio_push_lock);

	push_sdio_tty_fail = 0;
	port->opened = 0;
	sdio_dev->header_read = 0;

	ret = wait_event_timeout(port->sdio_tty_close_wq,
			   (port->status == SDIO_VALID), msecs_to_jiffies(100));
	if (ret == 0) {
		sp8803com_pr_warn("sp8803com tty wait sdio release timeout\n");
	} else if (ret == -ERESTARTSYS) {
		sp8803com_pr_warn("sp8803com tty system interrupt\n");
	}

	port->rx_data_len = 0;
	has_received_len = 0;
	sp8803com_sdio_wake_unlock(port);

	mutex_unlock(&sdio_push_lock);
	mutex_unlock(&sdio_tty_lock);

	sdio_dev->mdm_to_ap2 = 0;

	if (sdio_dev->header_read == 1) {
		sp8803com_pr_warn("sdio header read but tty already closed\n");
		sdio_dev->header_read = 0;
	}

	sp8803com_pr_warn("sp8803com sdio_tty closed\n");

	FUNC_EXIT();
}

static int sdio_tty_write(struct tty_struct *tty, const unsigned char *buf,
			   int count)
{
#ifdef SDIO_SP8803COM_WRITE
	int rc = 0;
	int avail = 0;

	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}

	avail = sp8803com_sdio_tty_write_avail();
	if (count > avail)
		count = avail;

		rc = sp8803com_sdio_tty_write((struct file *)NULL, (unsigned char*) buf, count);

	FUNC_EXIT();

	return rc;
#endif
#ifdef SDIO_WORKER_WRITE
	int rc = 0;

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}

	FUNC_ENTER();

	if (count > FIFO_SIZE) {
		sp8803com_pr_err("FIFO size is not enough!\n");
		return -ENOMEM;
	}

	rc = kfifo_in_locked(&sdio_dev->transmit_fifo, buf, count, &sdio_dev->write_lock);
	queue_work(sdio_dev->write_q, &sdio_dev->write_work);

	FUNC_EXIT();

	return rc;

#endif
	FUNC_ENTER();

	sp8803com_pr_err("No support for sdio_tty_write\n");

	FUNC_EXIT();

	return -EPERM;
}

static int sdio_tty_write_room(struct tty_struct *tty)
{
#ifdef SDIO_SP8803COM_WRITE
	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty");
		return -ENODEV;
	}
	FUNC_EXIT();

	return sp8803com_sdio_tty_write_avail();

#endif
#ifdef SDIO_WORKER_WRITE
	unsigned long flags = 0;
	unsigned int data_len = 0;

	if (!tty) {
		sp8803com_pr_err("NULL tty");
		return -ENODEV;
	}

	FUNC_ENTER();

	spin_lock_irqsave(&sdio_dev->write_lock, flags);
	data_len = FIFO_SIZE - kfifo_len(&sdio_dev->transmit_fifo);
	spin_unlock_irqrestore(&sdio_dev->write_lock, flags);

	FUNC_EXIT();

	return data_len;

#endif
	sp8803com_pr_err("No support for sdio_tty_writ_room\n");

	FUNC_EXIT();

	return 0;
}

static int sdio_tty_chars_in_buffer(struct tty_struct *tty)
{
#ifdef SDIO_WORKER_WRITE
	unsigned long flags = 0;
	unsigned int data_len = 0;

	if (!tty) {
		sp8803com_pr_err("NULL tty");
		return -ENODEV;
	}

	FUNC_ENTER();

	spin_lock_irqsave(&sdio_dev->write_lock, flags);
	data_len = kfifo_len(&sdio_dev->transmit_fifo);
	spin_unlock_irqrestore(&sdio_dev->write_lock, flags);

	FUNC_EXIT();

	return data_len;

#endif
	sp8803com_pr_err("No function for sdio_tty_chars_in_buffer\n");

	FUNC_EXIT();

	return 0;
}

static void sdio_tty_throttle(struct tty_struct *tty)
{
	struct sdio_tty_dev *port;

	FUNC_ENTER();

	port = sdio_dev;

	port->throttle_flag = 1;
	sp8803com_pr_info("sdio_tty_throttle\n");

	FUNC_EXIT();
}

static void sdio_tty_unthrottle(struct tty_struct *tty)
{
	struct sdio_tty_dev *port;
	FUNC_ENTER();

	if (!tty) {
		 sp8803com_pr_err("NULL tty\n");
		 return;
	}

	port = sdio_dev;

	port->throttle_flag = 0;

	sp8803com_pr_info("sdio_tty_unthrottle\n");

	if (push_sdio_tty_fail == 1) {
		push_sdio_tty_fail = 0;
		sp8803com_pr_info("unthrottle trigger\n");
		sdio_sp8803com_tty_retry_read();
	}

	FUNC_EXIT();
}

static int sdio_tty_tiocmget(struct tty_struct *tty)
{
	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}
	FUNC_EXIT();

	return 0;
}

static int sdio_tty_tiocmset(struct tty_struct *tty,
				  unsigned int set, unsigned int clear)
{
	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}
	FUNC_EXIT();

	return 0;
}


static int sdio_tty_ioctl(struct tty_struct *tty, unsigned int cmd, unsigned long arg)
{
	int ret = 0;

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}
	FUNC_ENTER();

	switch (cmd) {
		case SDIO_SP8803COM_DEBUG_LEVEL:
			if ((arg >= MSG_MSGDUMP) && (arg <= MSG_NONE)) {
				g_sdio_print_level = arg;
				sp8803com_pr_info("SDIO_SP8803COM: new debug level = %d\n",
					g_sdio_print_level);
			}
		default:
			ret = -ENOIOCTLCMD;
			break;
		}

	return ret;
	FUNC_EXIT();
}

static const struct tty_operations sdio_tty_ops = {
	.open			= sdio_tty_open,
	.close			= sdio_tty_close,
	.write			= sdio_tty_write,
	.write_room		= sdio_tty_write_room,
	.chars_in_buffer	= sdio_tty_chars_in_buffer,
	.throttle		= sdio_tty_throttle,
	.unthrottle		= sdio_tty_unthrottle,
	.tiocmget		= sdio_tty_tiocmget,
	.tiocmset		= sdio_tty_tiocmset,
	.ioctl 			= sdio_tty_ioctl,
};

static struct tty_driver *sdio_tty_driver;

static int sdio_sp8803com_probe(struct sdio_func *func,
			   const struct sdio_device_id *id)
{
	struct sdio_tty_dev *port;
	int ret = 0;
	struct device *dev;

	FUNC_ENTER();

	if (func->device != 8800) {
		return -EINVAL;
	}

	sdio_removed = 0;

	if (sdio_dev) {
		sp8803com_pr_warn("Sdio_dev exists , skip probing\n");
		if (sdio_dev->opened == 1) {
			sp8803com_sdio_wake_lock(sdio_dev);
			sp8803com_sdio_irq_enable(sdio_dev);
		}
		return ret;
	}

	sdio_dev = port = kzalloc(sizeof(struct sdio_tty_dev), GFP_KERNEL);

	if (!port)
		return -ENOMEM;

	port->func = func;
	port->index = 0;

	sdio_set_drvdata(func, port);

	dev = tty_register_device(sdio_tty_driver,
					port->index, &func->dev);

	if (IS_ERR(dev)) {
		kfree(port);
		ret = PTR_ERR(dev);
		return ret;
	}

	port->rbuf = (u8 *) kmalloc(SDIO_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
		if (port->rbuf == NULL) {
		sp8803com_pr_err("sdio_dev->rbuf can not alloc buffer\n");
		ret = -ENOMEM;
		goto remove_tty;
	}

	port->rx_buf.buf_8 =  (unsigned char*)((((unsigned int)(port->rbuf) + 63) >> 6) << 6);

	port->rx_data_buf = (u8 *) kmalloc(SDIO_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
	if (NULL == port->rx_data_buf) {
		sp8803com_pr_err("sdio_dev->rx_data_buf can not alloc buffer\n");
		ret =  -ENOMEM;
		goto free_rbuf;
	}

#ifdef SDIO_WORKER_WRITE
	port->trans_buffer = kmalloc(SDIO_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
	if (!port->trans_buffer) {
		sp8803com_pr_err("trans_buffer kmalloc trans_buffer failed \n");
		ret =  -ENOMEM;
		goto free_rx_data_buf;
	}

	spin_lock_init(&port->write_lock);
	if (kfifo_alloc(&port->transmit_fifo, FIFO_SIZE, GFP_KERNEL)) {
		sp8803com_pr_err("Couldn't allocate transmit_fifo\n");
		ret = -ENOMEM;
		goto free_tx_buf;
	}
	port->work_name = "modem_sdio_write_wq";
	port->write_q = create_singlethread_workqueue(port->work_name);
	if (port->write_q == NULL) {
		sp8803com_pr_err("error creat write workqueue \n");
		ret = -ENOMEM;
		goto free_fifo;
	}
	INIT_WORK(&port->write_work, sdio_write_port_work);
#endif
#ifdef SDIO_SP8803COM_WRITE
	port->tbuf = (u8 *) kmalloc(SDIO_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
	if (port->tbuf == NULL) {
		sp8803com_pr_err("sdio_dev->tbuf can not alloc buffer\n");
		goto free_rx_data_buf;
	}
	port->tx_buf.buf_8 = (unsigned char*)((((unsigned int)(port->tbuf) + 63) >> 6) << 6);

	port->tx_data_buf = (u8 *) kmalloc(SDIO_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
	if (NULL == port->tx_data_buf) {
		sp8803com_pr_err("sdio_dev->tx_data_buf can not alloc buffer\n");
		goto free_tbuf;
	}
	port->tx_data_len = 0;
#endif

	port->rx_data_len = 0;
	port->enable_irq = false;
	mutex_init(&port->func_lock);
	kref_init(&port->kref);

	init_waitqueue_head(&port->sdio_read_wq);
	init_waitqueue_head(&port->sdio_tty_unthrottle_wq);
	init_waitqueue_head(&port->sdio_tty_close_wq);

	port->wakelock_held = false;
	wake_lock_init(&port->sdio_wake_lock, WAKE_LOCK_SUSPEND,
				"sdio_sp8803com");

#ifdef SDIO_SP8803COM_WRITE
	init_waitqueue_head(&port->sdio_write_wq);
	init_waitqueue_head(&port->sdio_tty_write_wq);
#endif

#ifdef SDIO_TTY_DEBUG
	sdio_tty_dbg_createhost(port);
#endif

#ifdef SDIO_SP8803COM_WRITE
	port->sdio_tx_task = kthread_create(sdio_sp8803com_tx_thread, NULL, "sdio_sp8803_tx");
	wake_up_process(port->sdio_tx_task);
#endif

	port->sdio_rx_task = kthread_create(sdio_sp8803com_rx_thread, NULL, "sdio_sp8803_rx");

	wake_up_process(port->sdio_rx_task);
	sp8803com_pr_warn("sdio_sp8803com_probed\n");

	FUNC_EXIT();
	return ret;

#ifdef SDIO_WORKER_WRITE
free_fifo:
	kfifo_free(&port->transmit_fifo);

free_tx_buf:
	kfree(port->trans_buffer);

free_rx_data_buf:
	kfree(port->rx_data_buf);

#endif
#ifdef SDIO_SP8803COM_WRITE
free_tbuf:
	kfree(port->tbuf);

free_rx_data_buf:
	kfree(port->rx_data_buf);
#endif

free_rbuf:
	kfree(port->rbuf);

remove_tty:
	tty_unregister_device(sdio_tty_driver, port->index);
	sdio_tty_dev_remove(port);
	FUNC_EXIT();
	return ret;
}

static void sdio_sp8803com_remove(struct sdio_func *func)
{
	FUNC_ENTER();
	sp8803com_pr_warn("sdio_sp8803com_removed\n");
	sdio_removed = 1;
	sp8803com_sdio_irq_disable(sdio_dev);
	sp8803com_sdio_wake_unlock(sdio_dev);
#if 0	/* TTY device can't be removed*/
	struct sdio_tty_dev *port = sdio_get_drvdata(func);
	wake_lock_destroy(&sdio_dev->sdio_wake_lock);

	sdio_dev->remove_pending = 1;
	wake_up_interruptible(&(sdio_dev->sdio_read_wq));

	kthread_stop(port->sdio_rx_task);
#ifdef SDIO_SP8803COM_WRITE
	wake_up_interruptible(&(sdio_dev->sdio_write_wq));
	kthread_stop(port->sdio_tx_task);
	kfree(port->tx_data_buf);
	kfree(port->tbuf);
#endif
#ifdef	SDIO_WORKER_WRITE
	if (port->write_q) {
		destroy_workqueue(port->write_q);
		kfifo_free(&port->transmit_fifo);
		kfree(port->trans_buffer);
	}
#endif

	kfree(port->rx_data_buf);
	kfree(port->rbuf);

	tty_unregister_device(sdio_tty_driver, port->index);

	sdio_tty_dev_remove(port);
#endif
	FUNC_EXIT();

}

static const struct sdio_device_id sdio_tty_ids[] = {
	{ SDIO_DEVICE(SP8803COM_VENDOR, SP8803COM_DEVICE)	},
	{ /* end: all zeroes */					},
};

MODULE_DEVICE_TABLE(sdio, sdio_tty_ids);


static int sdio_sp8803com_suspend(struct device *pdev)
{
	if (sdio_dev->opened == 1)
		sp8803com_pr_warn("sdio_sp8803com_opened\n");
	sdio_in_suspend = 1;

	return 0;
}

static int sdio_sp8803com_resume(struct device *pdev)
{
	sdio_in_suspend = 0;

	return 0;
}

static const struct dev_pm_ops sdio_sp8803com_pm_ops = {
         .suspend	= sdio_sp8803com_suspend,
         .resume	= sdio_sp8803com_resume,
};

static struct sdio_driver sdio_sp8803com_driver = {
	.name		= "sdio_sp8803com",
	.probe		= sdio_sp8803com_probe,
	.remove		= __devexit_p(sdio_sp8803com_remove),
	.id_table	= sdio_tty_ids,
	.drv = {
		.pm		= &sdio_sp8803com_pm_ops,
	},
};

static int __init sdio_tty_init(void)
{
	int ret;
	struct tty_driver *tty_drv;
	FUNC_ENTER();

	sdio_tty_driver = tty_drv = alloc_tty_driver(UART_NR);
	if (!tty_drv)
		return -ENOMEM;

	tty_drv->owner = THIS_MODULE;
	tty_drv->driver_name = "sdio_tty";
	tty_drv->name =   "ttySDIO";
	tty_drv->major = 0;  /* dynamically allocated */
	tty_drv->minor_start = 0;
	tty_drv->type = TTY_DRIVER_TYPE_SERIAL;
	tty_drv->subtype = SERIAL_TYPE_NORMAL;
	tty_drv->flags = TTY_DRIVER_RESET_TERMIOS |
		TTY_DRIVER_REAL_RAW | TTY_DRIVER_DYNAMIC_DEV;
	tty_drv->init_termios = tty_std_termios;
	tty_drv->init_termios.c_iflag = 0;
	tty_drv->init_termios.c_oflag = 0;
	tty_drv->init_termios.c_cflag = B115200 | CS8 |CREAD;
	tty_drv->init_termios.c_lflag = 0;

	tty_set_operations(tty_drv, &sdio_tty_ops);

	ret = tty_register_driver(tty_drv);
	if (ret)
		goto err1;

	ret = sdio_register_driver(&sdio_sp8803com_driver);
	if (ret)
		goto err2;
#ifdef SDIO_TTY_DEBUG
	ret = sdio_tty_dbg_init();
	if (ret) {
		pr_err("[SDIO] Failed to create debug fs dir \n");
		return ret;
	}

#endif
	FUNC_EXIT();
	return 0;

err2:
	tty_unregister_driver(tty_drv);
err1:
	put_tty_driver(tty_drv);
	return ret;
}

static void __exit sdio_tty_exit(void)
{
	sdio_unregister_driver(&sdio_sp8803com_driver);
	tty_unregister_driver(sdio_tty_driver);
	put_tty_driver(sdio_tty_driver);
}

module_init(sdio_tty_init);
module_exit(sdio_tty_exit);

MODULE_DESCRIPTION("HTC with spreadtrum SC8803 SDIO Controller driver");
MODULE_AUTHOR("Bob Song <bob_song@htc.com>");
MODULE_LICENSE("GPL");


#ifdef SDIO_TTY_DEBUG
static int
sdio_tty_dbg_state_open(struct inode *inode, struct file *file)
{
	file->private_data = inode->i_private;
	return 0;
}

static ssize_t
sdio_tty_dbg_state_read(struct file *file, char __user *ubuf,
			   size_t count, loff_t *ppos)
{
	printk("Sdio_sp8803com:bp_ap2() = %d\n", bp_ap2());
	sdio_dev->mdm_to_ap2 = 1;
	wake_up_interruptible(&(sdio_dev->sdio_read_wq));

	return -1;
}

static ssize_t
sdio_tty_dbg_state_write(struct file *file,
				 const char __user *ubuf,
				 size_t count, loff_t *ppos)
{
	char buf[200];

	if (copy_from_user(buf, ubuf, min(count, sizeof(buf))))
		return -EFAULT;

	switch (buf[0]) {

		case '1':				/*Try to wake up sdio_read_wq*/
			printk("Sdio_sp8803com:bp_ap2() = %d\n", bp_ap2());
			sdio_dev->mdm_to_ap2 = 1;
			wake_up_interruptible(&(sdio_dev->sdio_read_wq));
			break;

		case '2':
			g_sdio_print_level = MSG_MSGDUMP;
			break;

		case '3':
			g_sdio_print_level = MSG_WARNING;
			break;

		case '4':
			printk("[SDIO_SP8803COM]:Sdio_sp8803com: status\n");
			printk("[SDIO_SP8803COM]:Irq count = %d\n",irqcount);
			printk("[SDIO_SP8803COM]:Header packet read count = %d\n",header_rx_count);
			printk("[SDIO_SP8803COM]:Data packet read count = %d\n",data_rx_count);
			printk("[SDIO_SP8803COM]:Data read total size = %d byte\n",data_rx_size);
			break;
		default :
			printk("Unknown case\n");
			break;
	}

	return count;
}

static const struct file_operations sdio_tty_dbg_state_ops = {
	.read	= sdio_tty_dbg_state_read,
	.write	= sdio_tty_dbg_state_write,
	.open	= sdio_tty_dbg_state_open,
};

static void sdio_tty_dbg_createhost(struct sdio_tty_dev *port)
{
	if (sdio_debugfs_dir) {
		sdio_debugfs_file = debugfs_create_file("sdio_sp8803com",
							0644, sdio_debugfs_dir, port,
							&sdio_tty_dbg_state_ops);
	}
}

static int __init sdio_tty_dbg_init(void)
{
	int err;

	sdio_debugfs_dir = debugfs_create_dir("sdio_tty", 0);
	if (IS_ERR(sdio_debugfs_dir)) {
		err = PTR_ERR(sdio_debugfs_dir);
		sdio_debugfs_dir = NULL;
		return err;
	}

	return 0;
}
#endif
