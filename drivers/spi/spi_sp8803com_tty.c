/* linux/driver/spi/spi_tty.c
 *
 *
 * Copyright (C) 2011 HTC Corporation.
 * Author: Huifang Li <huifang_li@htc.com>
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
 *
 */
#define SPI_TTY_C

#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/delay.h>
#include <linux/wakelock.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/tty.h>
#include <linux/tty_driver.h>
#include <linux/tty_flip.h>
#include <linux/spi/spi.h>
#include <linux/spi/spi_sp8803com.h>

#define MAX_SPI_TTYS 1


static DEFINE_MUTEX(spi_tty_lock);

struct spi_tty_info {
	struct tty_struct *tty;
	int open_count;
	struct tasklet_struct tty_tsklt;
	struct timer_list buf_req_timer;
	spinlock_t state_lock;
	int throttle_flag;
};


static struct tasklet_struct *gtty_tsklt;
static wait_queue_head_t unthrottle_wq;
static int push_tty_fail = 0;

static struct spi_tty_info spi_tty[MAX_SPI_TTYS];

int spi_platform_tty_throttle_status()
{
	return push_tty_fail ;
}



static void buf_req_retry(unsigned long param)
{
	struct spi_tty_info *info = (struct spi_tty_info *)param;

	FUNC_ENTER();

	if (!info) {
		sp8803com_pr_err("NULL tty info\n");
		return ;
	}
	sp8803com_pr_warn("require retry\n");

	//tasklet_hi_schedule(&info->tty_tsklt);

	FUNC_EXIT();
}


/*
tty read funciton by spi interface
*/
static void spi_tty_read(unsigned long param)
{
	unsigned char *ptr;
	int avail = 0;
	struct spi_tty_info *info = (struct spi_tty_info *)param;
	struct tty_struct *tty;


	FUNC_ENTER();
	if (!info) {
		sp8803com_pr_err("NULL tty info\n");
		return ;
	}

	tty = info->tty;
	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return ;
	}

	push_tty_fail = 0;

	for (;;)
	{
		/*check whether exist available space */
		avail = sp8803com_tty_read_avail();
		if (avail == 0){
			sp8803com_pr_info("tty read finished, no available\n");
			break;
		}

		/*apply available space*/
		avail = tty_prepare_flip_string(tty, &ptr, avail);
		sp8803com_pr_info("apply available space = %d\n", avail);

		if (avail <= 0) {
			push_tty_fail = 1;
			if (!timer_pending(&info->buf_req_timer)) {
				init_timer(&info->buf_req_timer);
				info->buf_req_timer.expires = jiffies +
							((300 * HZ)/1000);
				info->buf_req_timer.function = buf_req_retry;
				info->buf_req_timer.data = param;
				add_timer(&info->buf_req_timer);
			}
			return;
		}

		avail = sp8803com_tty_read( NULL, ptr, avail );
		sp8803com_pr_info("real read avail = %d\n", avail);

		if( avail <= 0 ){
			sp8803com_pr_warn("can not read\n");
		}

		tty_flip_buffer_push(tty);
	}

	FUNC_EXIT();
}

static void spi_tty_reread(unsigned long param)
{
	FUNC_ENTER();

	spi_tty_read(param);

	spi_sp8803com_tty_retry_read();

	FUNC_EXIT();
}

/*
after spi driver receive data, will trigger this feature and invoke tty read function.
*/
void spi_tty_notify(void *priv, unsigned event)
{

	FUNC_ENTER();

	if (event != SPI_EVENT_DATA)
		return;

#ifdef DEBUG_TTY
	tasklet_hi_schedule(gtty_tsklt);
#else
	spi_tty_read((unsigned long)spi_tty);
#endif
	FUNC_EXIT();
}


static int spi_tty_open(struct tty_struct *tty, struct file *f)
{
	int res = 0;
	int n = tty->index;
	struct spi_tty_info *info;
	const char *name;
	unsigned long flags;

	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}

	if (n == 0){
		name = "ttyMux0";
	}
	else{
		sp8803com_pr_warn("no devices\n");
		return  -ENODEV;
	}

	info = spi_tty + n;

	mutex_lock(&spi_tty_lock);

	tty->driver_data = info;

	if (info->open_count++ == 0) {
		info->tty = tty;

		tasklet_init(&info->tty_tsklt, spi_tty_reread,
				     (unsigned long)info);
		gtty_tsklt = &info->tty_tsklt;

		spin_lock_init(&info->state_lock);
		spin_lock_irqsave(&info->state_lock,flags);
		info->throttle_flag = 0;
		spin_unlock_irqrestore(&info->state_lock,flags);

		push_tty_fail = 0;
		res = sp8803com_tty_open("spi_sp8803com", NULL, spi_tty_notify );
	}
	else{
		sp8803com_pr_warn("open more time = %d\n",info->open_count);
	}
	mutex_unlock(&spi_tty_lock);

	FUNC_EXIT();
	return res;
}

static void spi_tty_close(struct tty_struct *tty, struct file *f)
{
	struct spi_tty_info *info;

	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return;
	}

	info = tty->driver_data;
	if (!info){
		sp8803com_pr_err("NULL tty driver data\n");
		return;
	}

	mutex_lock(&spi_tty_lock);
	if (--info->open_count == 0) {
		info->tty = 0;
		tty->driver_data = 0;
		del_timer(&info->buf_req_timer);
		tasklet_kill(&info->tty_tsklt);
	}
	else{
		sp8803com_pr_warn("still need close more time = %d\n",info->open_count);
	}

	mutex_unlock(&spi_tty_lock);

	push_tty_fail = 0;
	sp8803com_tty_close();
	FUNC_EXIT();
}

static int spi_tty_write(struct tty_struct *tty, const unsigned char *buf, int len)
{
	int rc = 0;
	int avail;

	FUNC_ENTER();

	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}

	avail = sp8803com_tty_write_avail();

	if (len > avail)
		len = avail;

	rc = sp8803com_tty_write( (struct file *)NULL, (unsigned char*) buf, len );

	FUNC_EXIT();

	return rc;
}

static int spi_tty_write_room(struct tty_struct *tty)
{
	if (!tty) {
		sp8803com_pr_err("NULL tty");
		return -ENODEV;
	}
	return sp8803com_tty_write_avail();
}

static int spi_tty_chars_in_buffer(struct tty_struct *tty)
{
	if (!tty) {
		sp8803com_pr_err("NULL tty");
		return -ENODEV;
	}
	return sp8803com_tty_chars_in_buffer();
}

static void spi_tty_unthrottle(struct tty_struct *tty)
{
	struct spi_tty_info *info;
	unsigned long flags;

	FUNC_ENTER();
       if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return;
	}
       info = tty->driver_data;

	if (!info) {
		sp8803com_pr_err("NULL tty driver data\n");
		return;
	}
	//tasklet_hi_schedule(&info->tty_tsklt);

	spin_lock_irqsave(&info->state_lock,flags);
	info->throttle_flag = 0;
	spin_unlock_irqrestore(&info->state_lock,flags);
	sp8803com_pr_info("spi_tty_unthrottle\n");

	if ( push_tty_fail == 1 ){
		push_tty_fail = 0;
		sp8803com_pr_warn("unthrottle trigger\n");
		spi_sp8803com_tty_retry_read();

	}

	FUNC_EXIT();

	return;
}
static void spi_tty_throttle(struct tty_struct *tty)
{
	struct spi_tty_info *info;
	unsigned long flags;

	FUNC_ENTER();
	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return;
	}
	info = tty->driver_data;

	if (!info) {
		sp8803com_pr_err("NULL tty driver data\n");
		return;
	}

	spin_lock_irqsave(&info->state_lock,flags);
	info->throttle_flag = 1;
	spin_unlock_irqrestore(&info->state_lock,flags);
	sp8803com_pr_info("spi_tty_throttle\n");
	FUNC_EXIT();
}

static int spi_tty_tiocmget(struct tty_struct *tty)
{
	FUNC_ENTER();
	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}
	FUNC_EXIT();
	return 0;
}

static int spi_tty_tiocmset(struct tty_struct *tty,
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

static int spi_tty_ioctl(struct tty_struct *tty, unsigned int cmd, unsigned long arg)
{
	int ret = 0;

	FUNC_ENTER();
	if (!tty) {
		sp8803com_pr_err("NULL tty\n");
		return -ENODEV;
	}

	ret = sp8803com_tty_ioctl(cmd, arg );

	FUNC_EXIT();
	return ret;
}

static struct tty_operations spi_tty_ops = {
	.open = spi_tty_open,
	.close = spi_tty_close,
	.write = spi_tty_write,
	.write_room = spi_tty_write_room,
	.chars_in_buffer = spi_tty_chars_in_buffer,
	.unthrottle = spi_tty_unthrottle,
	.throttle = spi_tty_throttle,
	.tiocmget = spi_tty_tiocmget,
	.tiocmset = spi_tty_tiocmset,
	.ioctl = spi_tty_ioctl,
};

static struct tty_driver *spi_tty_driver;

static int __init spi_tty_init(void)
{
	int ret;

	FUNC_ENTER();

	spi_tty_driver = alloc_tty_driver(MAX_SPI_TTYS);

	if (spi_tty_driver == 0){
		sp8803com_pr_warn("no memory\n");
		return -ENOMEM;
	}

	spi_tty_driver->owner = THIS_MODULE;
	spi_tty_driver->driver_name = "spi_tty_driver";
	spi_tty_driver->name = "ttyMux";
	spi_tty_driver->major = 0;
	spi_tty_driver->minor_start = 0;
	spi_tty_driver->type = TTY_DRIVER_TYPE_SERIAL;
	spi_tty_driver->subtype = SERIAL_TYPE_NORMAL;
	spi_tty_driver->init_termios = tty_std_termios;
	spi_tty_driver->init_termios.c_iflag = 0;
	spi_tty_driver->init_termios.c_oflag = 0;
	spi_tty_driver->init_termios.c_cflag = B115200 | CS8 |CREAD;
	spi_tty_driver->init_termios.c_lflag = 0;
	spi_tty_driver->flags = TTY_DRIVER_RESET_TERMIOS |
		TTY_DRIVER_REAL_RAW | TTY_DRIVER_DYNAMIC_DEV;
	tty_set_operations(spi_tty_driver, &spi_tty_ops);

	ret = tty_register_driver(spi_tty_driver);

	init_waitqueue_head(&unthrottle_wq);
	if (ret)
	{
		sp8803com_pr_warn("register tty deriver failed\n");
		put_tty_driver(spi_tty_driver);
		return ret;
	}

	/* this should be dynamic */
	tty_register_device(spi_tty_driver, 0, 0);

	FUNC_EXIT();

	return 0;
}

int  spi_platform_tty_register(void)
{
	int rc = 1;

	FUNC_ENTER();

	spi_tty_init();

	FUNC_EXIT();

	return rc;
}
EXPORT_SYMBOL(spi_platform_tty_register);

module_init(spi_tty_init);

static void __exit spi_tty_exit(void)
{
	FUNC_ENTER();

	tty_unregister_device(spi_tty_driver, 0);
	put_tty_driver(spi_tty_driver);

	FUNC_EXIT();

	return;
}

module_exit(spi_tty_exit);

MODULE_DESCRIPTION("HTC with spreadtrum SC8803 SPI simulate TTY driver");
MODULE_AUTHOR("Huifang Li <Huifang_li@htc.com>");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:PRO#TD");
