/* linux/driver/spi/spi_sp8803com.c
 *
 *
 * Copyright(C) 2011 HTC Corporation.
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
 */

#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/spi/spi.h>
#include <linux/delay.h>
#include <linux/clk.h>
#include <linux/wakelock.h>
#include <linux/interrupt.h>
#include <linux/rtc.h>
#include <linux/gpio.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/time.h>
#include <linux/kthread.h>
#include <linux/semaphore.h>
#include <linux/spi/spi_sp8803com.h>


/* this Macro is used to swap between MSB and LSB */
#define MSB_TO_LSB(var, varb)	do {\
	varb = (var&0xff000000)>>24 | (var&0xff0000)>>8 | (var&0xff00)<<8 | (var&0xff)<<24 ;\
	} while (0);

#define hr_msleep(x) msleep(x)

#define SPI_SP8803COM_MODEM_PACKET_HEADER_TAG 	0x7E7F
#define SPI_SP8803COM_MODEM_PACKET_TYPE		0xAA55
#define SPI_SP8803COM_MODEM_PACKET_SIZE		64

#define SPI_SP8803COM_STATUS_INITIALIZED 		0x00
#define SPI_SP8803COM_STATUS_VALID			0x01
#define SPI_SP8803COM_STATUS_SEND_DATA			0x02
#define SPI_SP8803COM_STATUS_RECEIVE_DATA		0x04
#define SPI_SP8803COM_STATUS_TTY_WRITE_DATA		0x08
#define SPI_SP8803COM_STATUS_TTY_READ_DATA		0x10
#define SPI_SP8803COM_STATUS_TTY_WRITE_BUFF_FULL	0x20
#define SPI_SP8803COM_STATUS_TTY_READ_BUFF_FULL		0x40
#define SPI_SP8803COM_STATUS_SUSPEND			0x80
#define SPI_SP8803COM_STATUS_RESUME			0x100
#define SPI_SP8803COM_STATUS_MODEM_NO_RESPONSE		0x200

enum {
	ERR_NONE = 0,
	ERR_HEAD,
	ERR_TAIL,
	ERR_DATA,
	ERR_TYPE,
	ERR_CRC,
	ERR_LEN,
	ERR_STATE,
	ERR_UNKNOWN
};

/* modem data packet header */
struct spi_sp8803com_modem_packet_header_t {
	unsigned short head_tag;		/* 0x0x7E7F */
	unsigned short packet_type;		/* 0xAA55 */
	unsigned int   len;
	unsigned int   frame_num;
	unsigned int   reserved;
};

/* data must be aligned at 4 bytes */
struct spi_sp8803com_modem_packet_t {
	struct spi_sp8803com_modem_packet_header_t header;
	char data[48];
};

struct spi_sp8803com_modem_dev_t {
	union {
		char *buf_8;
		short *buf_16;
		int *buf_32;
	} rx_buf;

	union {
		char *buf_8;
		short *buf_16;
		int *buf_32;
	} tx_buf;

	char *rx_data_buf;
	volatile short rx_data_len;

	char *tx_data_buf;
	volatile short tx_data_len;

	unsigned char *rbuf;
	unsigned char *tbuf;

	volatile short   rx_dma_data_len;

	volatile int state;

	wait_queue_head_t spi_read_wq;
	wait_queue_head_t spi_write_wq;

	wait_queue_head_t spi_read_thread_wq;
	wait_queue_head_t spi_write_thread_wq;

	wait_queue_head_t spi_tty_write_wq;

	wait_queue_head_t spi_tty_unthrottle_wq;
	wait_queue_head_t spi_tty_close_wq;


	struct workqueue_struct *tx_workqueue;
	struct work_struct       tx_work_data;

	struct workqueue_struct *rx_workqueue;
	struct work_struct       rx_work_data;

	struct bp_handshake_pins pins; /* handshaking pins */

	volatile int modem_rdy;
	volatile int modem_rts;
	volatile int modem_wakeup;
	volatile int modem_sleep;
	volatile int modem_life;
	volatile int modem_resend;

	int modem_rts_irq;
	int modem_rdy_irq;
	int modem_wakeup_irq;
	int modem_sleep_irq;
	int modem_life_irq;

	bool   suspended;
	bool   opened;
	bool   enable_irq;

	struct wake_lock rx_wake_lock;
	struct wake_lock tx_wake_lock;

	volatile unsigned long start_jif;
	volatile unsigned long end_jif;

#ifdef SP8803COM_SPI_MODEM_DEBUG
	unsigned int total_packet;
	unsigned int err_packet;
#endif
};

#define SPI_SP8803COM_MODEM_BUFFER_SIZE 4096
#define SPI_SP8803COM_PACKET_HEADER_LEN 16
#define SPI_SP8803COM_BUFFER_SIZE (4096 - SPI_SP8803COM_PACKET_HEADER_LEN)
#define SPI_SP8803COM_TTY_PACKET_SIZE 2048
#define SPI_SP8803_CONFLICT_METHOD 1
#define SPI_SP8803_CHECKSUM 1
#define SPI_KTHREAD_ENABLE 1

#define SPI_SP8803_RESEND_ENABLED 1


//#define SP8803COM_SPI_FIFO 1
#ifdef SPI_SP8803_RESEND_ENABLED
#define SPI_SP8803_RESEND_MAX_COUNT 3
static int spi_sp8803com_resend_count = 0;
#endif
int g_spi_print_level;
/* some variables defination */
static struct spi_device *sp8803com_dev = NULL;
static struct spi_sp8803com_modem_dev_t modem_dev;
static int spi_sp8803com_flight_mode_is_open = 0;
static int begin_retry = 0;
#ifdef SPI_KTHREAD_ENABLE
static struct task_struct *spi_tx_task = NULL;
static struct task_struct *spi_rx_task = NULL;
#endif
static int has_received_len = 0;
/* for debug */
static unsigned int rx_packet_count = 0;
static unsigned int tx_packet_count = 0;
static int tx_tty_write_len = 0;
static int tx_tty_write_len_report_limit = 64*1024;
static int tx_spi_write_len = 0;
static int tx_spi_write_len_report_limit = 64*1024;
static int rx_spi_read_len = 0;
static int rx_spi_read_len_report_limit = 64*1024;
/* end for debug */

static struct semaphore trans_tx_sem;
static struct semaphore trans_rx_sem;
static struct semaphore spi_write_buf_sem;
static struct semaphore spi_read_buf_sem;
static struct semaphore spi_dma_write_sem;

static DEFINE_MUTEX(lock);
static DEFINE_MUTEX(spi_tx_lock);
static DEFINE_MUTEX(spi_rx_lock);
static DEFINE_MUTEX(spi_write_lock);


void(*spi_sp8803com_notify)(void *priv, unsigned event);
static size_t spi_sp8803com_process_modem_packet(unsigned long data);
static ssize_t spi_sp8803com_xmit_buf(unsigned char *buf, ssize_t len);
static int spi_sp8803com_get_modem_state(void);
static void spi_sp8803com_do_nothing_notify(void *priv, unsigned event);
static int bp_rdy(void);
static int ap_rts(int is_on);
static int ap_rdy(int is_on);
static int ap_resend(int is_on);
static void spi_sp8803com_update_modem_state(unsigned long state);
static irqreturn_t modem_rdy_handler(int irq, void *dev);
static irqreturn_t modem_rts_handler(int irq, void *dev);

#ifdef SPI_SP8803_CHECKSUM
static inline  unsigned int spi_sp8803com_calculate_checksum(const unsigned char * data_buf, short calculate_len)
{
	short len;
	short i;
	const unsigned char * cal_buf;
	unsigned int cal_checksum = 0;

	len = calculate_len;
	cal_buf = data_buf;
	/* check sum */
	for (i = 0; i < len; i++) {
		cal_checksum += cal_buf[i];
	}

	return cal_checksum;
}
#endif

int spi_sp8803com_flight_mode(void) {
	return spi_sp8803com_flight_mode_is_open;
}
void spi_sp8803com_tty_retry_read(void)
{
	wake_up_interruptible(&(modem_dev.spi_tty_unthrottle_wq));
}

static inline bool sp8803com_spi_is_valid_state(void)
{
	return spi_sp8803com_get_modem_state() & SPI_SP8803COM_STATUS_VALID;
}

static void sp8803com_spi_write_buf_clear(void)
{
	modem_dev.tx_data_len = 0;
}

inline static int sp8803com_spi_write_buf_length(void)
{
	return modem_dev.tx_data_len;
}

inline static void sp8803com_spi_read_buf_clear(void)
{
	modem_dev.rx_data_len = 0;
}

inline static int sp8803com_spi_write_buf_avail(void)
{
	if (modem_dev.tx_data_len >= (SPI_SP8803COM_BUFFER_SIZE - SPI_SP8803COM_TTY_PACKET_SIZE)) {
		return 0;
	}
	return 1;
}
inline static int sp8803com_spi_write_ready(void)
{
	if ((spi_sp8803com_get_modem_state() != SPI_SP8803COM_STATUS_SEND_DATA) &&
		(spi_sp8803com_get_modem_state() != SPI_SP8803COM_STATUS_INITIALIZED)) {
		return 1;
	}

	return 0;
}

static int sp8803com_spi_irq_enable(void)
{
	int retval = 0;

	if (modem_dev.enable_irq)
		return 0;
	modem_dev.modem_rdy_irq = gpio_to_irq(modem_dev.pins.bp_rdy_gpio);
	retval = request_irq(modem_dev.modem_rdy_irq, modem_rdy_handler,
				 IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING,
				 "modem_rdy", NULL);
	if (retval) {
		sp8803com_pr_err("Modem RDY handler install failed!\n");
		goto err_rdy_irq;
	}

	modem_dev.modem_rts_irq = gpio_to_irq(modem_dev.pins.bp_rts_gpio);
	retval = request_irq(modem_dev.modem_rts_irq, modem_rts_handler,
				 IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING,
				 "modem_rts", NULL);
	if (retval) {
		sp8803com_pr_err("Modem RTS handler install failed!\n");
		goto err_rts_irq;
	}
	modem_dev.enable_irq = true;

	return retval;

err_rts_irq:
	free_irq(modem_dev.modem_rdy_irq, NULL);
err_rdy_irq:
	return retval;
}

static void sp8803com_spi_irq_disable(void)
{
	if (modem_dev.modem_wakeup_irq == gpio_to_irq(modem_dev.pins.bp_rts_gpio)) {
		disable_irq_wake(gpio_to_irq(modem_dev.pins.bp_rts_gpio));
	}
	if (modem_dev.enable_irq) {
		modem_dev.enable_irq = false;
		free_irq(modem_dev.modem_rdy_irq, NULL);
		free_irq(modem_dev.modem_rts_irq, NULL);
	}
}

/* the below is for tty  driver */
ssize_t sp8803com_tty_read(struct file *file, unsigned char *buf, size_t count)
{
	int res = 0;
	int cpy_len = 0;

	FUNC_ENTER();
	sp8803com_pr_info("modem_dev.rx_data_len = %d\n", modem_dev.rx_data_len);
	sp8803com_pr_info("count = %d\n", count);
	sp8803com_pr_info("has_received_len =%d\n", has_received_len);
	if (has_received_len >= SPI_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err("please check read buf, has reveived len is wrong\n");
		has_received_len = 0;
		modem_dev.rx_data_len = 0;
		return 0;
	}

	cpy_len = count > modem_dev.rx_data_len? modem_dev.rx_data_len : count;

	if (has_received_len + cpy_len > SPI_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err("overflow, please check it\n");
		has_received_len = 0;
		modem_dev.rx_data_len = 0;
		return 0;
	}
	memcpy(buf, modem_dev.rx_data_buf + has_received_len, cpy_len);

	res = cpy_len;
	modem_dev.rx_data_len -= cpy_len;

	if (modem_dev.rx_data_len > 0) {
		sp8803com_pr_info("still need to read data from spi driver\n");
		has_received_len += cpy_len;
	} else {
		has_received_len = 0;
	}

	FUNC_EXIT();
	return res;
}

ssize_t sp8803com_tty_write(struct file *file, unsigned char *buf, size_t count)
{
	int rc = 0;
	FUNC_ENTER();

	mutex_lock(&spi_write_lock);
	if (modem_dev.tx_data_len + count > SPI_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_info("enter block mode\n");
		rc = wait_event_interruptible_timeout(modem_dev.spi_tty_write_wq, ((sp8803com_spi_write_buf_length() == 0) || ((spi_sp8803com_get_modem_state() & SPI_SP8803COM_STATUS_MODEM_NO_RESPONSE) != 0)),  msecs_to_jiffies(10000));
		/* write buffer is not empty */
		if ((rc == 0) || (rc ==-ERESTARTSYS) || ((spi_sp8803com_get_modem_state() & SPI_SP8803COM_STATUS_MODEM_NO_RESPONSE) != 0)) {
			tx_tty_write_len -= modem_dev.tx_data_len; /* for debug */
			sp8803com_pr_err("spi tty write quit rc = %d\n", rc);
			sp8803com_pr_err("spi write check bp rdy = %d\n", bp_rdy());
			sp8803com_spi_write_buf_clear();
			spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_VALID);
			mutex_unlock(&spi_write_lock);
			return -1;
		}
	}


	if (modem_dev.tx_data_len + count > SPI_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err(" tty write data leng too long\n");
		mutex_unlock(&spi_write_lock);
		return -1;
	}

	down(&spi_write_buf_sem);

	/* for debug */
	tx_tty_write_len += count;
	if (tx_tty_write_len > tx_tty_write_len_report_limit) {
		sp8803com_pr_info("prompt: tx tty write packet over %d, tx_tty_write_len = %d\n", tx_tty_write_len_report_limit, tx_tty_write_len);
		tx_tty_write_len -= tx_tty_write_len_report_limit;
	}

	if (modem_dev.tx_data_len != 0) {
		sp8803com_pr_info(" tty write data begin to pack data\n");
	}

	memcpy(modem_dev.tx_data_buf + modem_dev.tx_data_len, buf, count);
	modem_dev.tx_data_len += count;

	rc = count;

	up(&spi_write_buf_sem);

	wake_up_interruptible(&(modem_dev.spi_write_wq));

	mutex_unlock(&spi_write_lock);

	FUNC_EXIT();
	return rc;
}

int sp8803com_tty_open(const char *name, void *priv, void(*notify)(void *, unsigned))
{
	int ret = 0;

	FUNC_ENTER();

	if (!sp8803com_dev) {
		sp8803com_pr_err("sp8803com_dev have not been setup\n");
		return -ENODEV;
	}
	if (notify == NULL) {
		spi_sp8803com_notify = spi_sp8803com_do_nothing_notify;
	} else {
		spi_sp8803com_notify = notify;
	}

	ap_rts(0);
	ap_rdy(0);
	ap_resend(0);

	modem_dev.rx_data_len = 0;
	modem_dev.tx_data_len = 0;
	modem_dev.rx_dma_data_len = 0;

	modem_dev.suspended = 0;
	modem_dev.opened = 1;

	modem_dev.modem_rdy = 0;
	modem_dev.modem_rts = 0;
	modem_dev.modem_resend = 0;
	modem_dev.modem_life = 0;

	modem_dev.modem_wakeup_irq = -1;
	sp8803com_spi_irq_enable();

	spi_sp8803com_flight_mode_is_open = 0;
	has_received_len = 0;

	wake_lock_init(&modem_dev.rx_wake_lock, WAKE_LOCK_SUSPEND,
				"spi_sp8803com_rx");
	wake_lock_init(&modem_dev.tx_wake_lock, WAKE_LOCK_SUSPEND,
				"spi_sp8803com_tx");

	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_VALID);

	sp8803com_pr_warn("sp8803com tty open\n");

	FUNC_EXIT();
	return ret;
}

int sp8803com_tty_close(void)
{
	int rc = 0;

	if (modem_dev.opened == 0) {
		sp8803com_pr_warn("please check why still need be closed!!!!\n");
		sp8803com_pr_warn("current pid = %d\n", current->pid);
		return 0;
	}
	sp8803com_spi_irq_disable();

	spi_sp8803com_notify = spi_sp8803com_do_nothing_notify;

	ap_rts(0);
	ap_rdy(1);
	ap_resend(0);

	modem_dev.rx_data_len = 0;
	modem_dev.tx_data_len = 0;
	modem_dev.rx_dma_data_len = 0;

	modem_dev.suspended = 0;
	modem_dev.opened = 0;

	modem_dev.modem_rdy = 0;
	modem_dev.modem_rts = 0;
	modem_dev.modem_resend = 0;
	modem_dev.modem_life = 0;
	spi_sp8803com_flight_mode_is_open = 1;
	has_received_len = 0;

	wake_up_interruptible(&(modem_dev.spi_write_wq));

	rc = wait_event_timeout(modem_dev.spi_tty_close_wq,
			   (spi_sp8803com_get_modem_state() == SPI_SP8803COM_STATUS_VALID), msecs_to_jiffies(100));
	if (rc == 0) {
		sp8803com_pr_warn("sp8803com tty wait qsd spi release timeout\n");
	} else if (rc == -ERESTARTSYS) {
		sp8803com_pr_warn("sp8803com tty system interrupt\n");
	}

	wake_lock_destroy(&modem_dev.tx_wake_lock);
	wake_lock_destroy(&modem_dev.rx_wake_lock);
	sp8803com_pr_warn("sp8803com tty close\n");
	return 0;
}

int sp8803com_tty_close_double_check(void)
{
	if (modem_dev.opened == 1) {
		sp8803com_pr_err("please check why tty close is not called\n");
		sp8803com_tty_close();
	}
	return 0;
}
int sp8803com_tty_read_avail(void)
{
	int available = 0;
	available = modem_dev.rx_data_len <= 512*3? modem_dev.rx_data_len:512*3;
	return available;
}


int sp8803com_tty_write_avail(void)

{
	FUNC_ENTER();
	FUNC_EXIT();

	return SPI_SP8803COM_BUFFER_SIZE;
}


int sp8803com_tty_chars_in_buffer(void)
{
	FUNC_ENTER();
	FUNC_EXIT();
	sp8803com_pr_info("sp8803com_tty_chars_in_buffer\n");
	return 0;
}

int sp8803com_tty_ioctl(unsigned int cmd, unsigned long arg)
{
	int ret = 0;

	FUNC_ENTER();

	switch (cmd) {

	case SPI_SP8803COM_DEBUG_LEVEL:
		if ((arg >= MSG_MSGDUMP) && (arg <= MSG_NONE)) {
			g_spi_print_level = arg;
			sp8803com_pr_info("SPI_SP8803COM: new debug level = %d\n",
				g_spi_print_level);
		}
		break;

	default:
		ret = -ENOIOCTLCMD;
		break;
	}
	FUNC_EXIT();

	return ret;
}

/* end for tty driver */

static void spi_sp8803com_do_nothing_notify(void *priv, unsigned event)
{
	FUNC_ENTER();
	sp8803com_pr_warn("receive data len = %d \n", modem_dev.rx_data_len);
	sp8803com_spi_read_buf_clear();
	FUNC_EXIT();
}

void spi_sp8803com_show_data(unsigned char * buf, int len)
{
	FUNC_ENTER();

	sp8803com_pr_info("show data size: %d\n", len);

	rx_spi_read_len += len;

	if (rx_spi_read_len > rx_spi_read_len_report_limit) {
		sp8803com_pr_info("prompt: rx packet over %d, rx_spi_read_len = %d\n", rx_spi_read_len_report_limit, rx_spi_read_len);
		rx_spi_read_len -= rx_spi_read_len_report_limit;
	}

	FUNC_EXIT();
}
static int ap_resend(int is_on)
{
	FUNC_ENTER();

	gpio_set_value(modem_dev.pins.ap_rsd_gpio, is_on);

	sp8803com_pr_info("ap resend gpio[%d] level = %d\n", modem_dev.pins.ap_rsd_gpio, is_on);

	FUNC_EXIT();

	return is_on;
}

#ifdef SPI_SP8803_RESEND_ENABLED
static int ap_resend_set(int is_on)
{
	FUNC_ENTER();

	if (is_on != gpio_get_value(modem_dev.pins.ap_rsd_gpio)) {
		gpio_set_value(modem_dev.pins.ap_rsd_gpio, is_on);
		hr_msleep(2);
	}

	sp8803com_pr_info("ap resend gpio[%d] level = %d\n", modem_dev.pins.ap_rsd_gpio, is_on);

	FUNC_EXIT();

	return is_on;
}
#endif

static int ap_wakeup(int is_on)
{
	FUNC_ENTER();

	FUNC_EXIT();

	return is_on;
}

static int ap_rts(int is_on)
{
	FUNC_ENTER();

	gpio_set_value(modem_dev.pins.ap_rts_gpio, is_on);

	sp8803com_pr_info("ap rts gpio[%d] level = %d\n", modem_dev.pins.ap_rts_gpio, is_on);

	FUNC_EXIT();

	return is_on;
}

static int ap_rdy(int is_on)
{
	FUNC_ENTER();

	gpio_set_value(modem_dev.pins.ap_rdy_gpio, !is_on);

	sp8803com_pr_info("ap rdy gpio[%d] level = %d\n", modem_dev.pins.ap_rdy_gpio, !is_on);

	FUNC_EXIT();

	return is_on;
}

static int bp_rts(void)
{
	int is_on;

	FUNC_ENTER();

	is_on = gpio_get_value(modem_dev.pins.bp_rts_gpio);

	sp8803com_pr_info("bp rts gpio[%d] level = %d\n", modem_dev.pins.bp_rts_gpio, is_on);

	FUNC_EXIT();

	return !is_on;
}

static int bp_rdy(void)
{
	int is_on;

	FUNC_ENTER();

	is_on = gpio_get_value(modem_dev.pins.bp_rdy_gpio);

	sp8803com_pr_info("bp rdy gpio[%d] level = %d\n", modem_dev.pins.bp_rdy_gpio, is_on);

	FUNC_EXIT();

	return !is_on;
}

#ifdef SPI_SP8803_RESEND_ENABLED
static int bp_resend(void)
{
	int is_on;

	FUNC_ENTER();

	is_on = gpio_get_value(modem_dev.pins.bp_rsd_gpio);

	sp8803com_pr_info("bp resend gpio[%d] level = %d\n", modem_dev.pins.bp_rsd_gpio, is_on);

	FUNC_EXIT();

	return is_on;
}
#endif
/* some public functions */
int spi_sp8803com_msb_to_lsb(char *buf, int len)
{
	int  tmp;
	int i = 0, j = 0;
	int* conv_buf = (int*)buf;

	while (i < len) {
		MSB_TO_LSB(*conv_buf, tmp)
		*conv_buf = tmp;

		j++;
		i += 4;
		conv_buf++;
	}

	return 1;
}
/* HTC extends standard spi_read feature and set bits_per_word as 32 */
static inline int sp8803com_spi_read(struct spi_device *spi, void *buf, size_t len)
{
	struct spi_transfer	t = {
			.rx_buf	= buf,
			.len	= len,
		};
	struct spi_message	m;

	spi_message_init(&m);
	spi_message_add_tail(&t, &m);
	return spi_sync(spi, &m);
}


/* extends standard spi_write feature and set bits_per_word as 32 */
static inline int sp8803com_spi_write(struct spi_device *spi, const void *buf, size_t len)
{
	struct spi_transfer	t = {
			.tx_buf	= buf,
			.len	= len,
		};
	struct spi_message	m;

	spi_message_init(&m);
	spi_message_add_tail(&t, &m);
	return spi_sync(spi, &m);
}


static void spi_sp8803com_update_modem_state(unsigned long state)
{
	unsigned long flags;

	FUNC_ENTER();

	local_irq_save(flags);

	if (state == SPI_SP8803COM_STATUS_VALID) {
		modem_dev.state = state;
	} else {
		modem_dev.state = modem_dev.state | state;
	}
	local_irq_restore(flags);

	FUNC_EXIT();
}

int spi_sp8803com_get_modem_state(void)
{

	FUNC_ENTER();

	FUNC_EXIT();

	return modem_dev.state;
}

static size_t spi_sp8803com_write_modem_data(void)
{
	int ret;
	int send_len, len;
	int copy_len = 0;
	const unsigned char *send_buf;
	struct spi_sp8803com_modem_packet_t *packet;

	FUNC_ENTER();

	down(&spi_write_buf_sem);

	ret = 0;
	len = modem_dev.tx_data_len;
	send_buf = modem_dev.tx_data_buf;
	send_len = len;

	packet = (struct spi_sp8803com_modem_packet_t *)modem_dev.tx_buf.buf_8;


	/* send data to modem */

	packet->header.head_tag = SPI_SP8803COM_MODEM_PACKET_HEADER_TAG; /* 0x7e7f */
	packet->header.packet_type = SPI_SP8803COM_MODEM_PACKET_TYPE;    /* 0xAA55 */
	packet->header.len = len;
	packet->header.frame_num = tx_packet_count++;     /* use special flag to judge */
#ifdef SPI_SP8803_CHECKSUM
	packet->header.reserved = spi_sp8803com_calculate_checksum(send_buf, send_len); /* add checksum */
#endif
	sp8803com_pr_info("spi write header lenth = %d\n", packet->header.len);

	/* for debug info */
	if ((tx_packet_count % 200) == 1) {
		sp8803com_pr_info("tx_packet_count = %d\n", tx_packet_count);
	}

	tx_spi_write_len += len;
	if (tx_spi_write_len > tx_spi_write_len_report_limit) {
		sp8803com_pr_info("prompt: tx spi write packet over %d, tx_spi_write_len = %d\n", tx_spi_write_len_report_limit, tx_spi_write_len);
		tx_spi_write_len -= tx_spi_write_len_report_limit;
	}

	/* because header is 16 bytes, so copy 48 bytes to align 64 bytes.*/
	copy_len = send_len;
	send_len += 16;
	memcpy((u8 *) modem_dev.tx_buf.buf_8 + 16, (u8 *) send_buf, copy_len);
#if defined(SP8803COM_SPI_FIFO) || defined(SP8803COM_SPI_TX_FIFO) /* SP8803COM_SPI_FIFO */
	spi_sp8803com_msb_to_lsb(modem_dev.tx_buf.buf_8, send_len);
#endif /* SP8803COM_SPI_FIFO */

	sp8803com_spi_write_buf_clear();

	wake_up_interruptible(&(modem_dev.spi_tty_write_wq));

	up(&spi_write_buf_sem);

	/* send whole packect to slave */
	down(&spi_dma_write_sem);
	modem_dev.rx_dma_data_len = ((send_len + 63)>>6)<<6;
	ret = sp8803com_spi_write(sp8803com_dev, modem_dev.tx_buf.buf_8, ((send_len + 63)>>6)<<6);
	up(&spi_dma_write_sem);


	FUNC_EXIT();
	return ret;

}

size_t spi_sp8803com_resend_modem_data(void)
{
	int ret;
	static int count = 0;

	sp8803com_pr_warn("resend count = %d\n", ++count);
	down(&spi_dma_write_sem);
	ret = sp8803com_spi_write(sp8803com_dev, modem_dev.tx_buf.buf_8, modem_dev.rx_dma_data_len);
	up(&spi_dma_write_sem);

	FUNC_EXIT();
	return ret;

}
static int spi_sp8803com_tx(const unsigned char * buf, unsigned short len)
{
	int ret = 0;

	FUNC_BEGIN_DECLARE_VAR2(rts_rdy1, spi_send);
	FUNC_ENTER();

	down(&trans_tx_sem);

	/* wakeup modem */
	ap_wakeup(1);

	/* bp rdy need to be invalid */
	if (bp_rdy()) {
		if (wait_event_interruptible_timeout(modem_dev.spi_write_wq,
			   ((/* modem_dev.modem_rdy == 0 */!bp_rdy()) || (modem_dev.opened == 0)), msecs_to_jiffies(30/* 3000 */)) == 0) {
			sp8803com_pr_err(" wait bp rdy invalid timeout\n");
			ret = -1;
			goto tx_done_no_lock;
		}
	}
	if (modem_dev.opened == 0) {
		ret = -1;
		goto tx_done_no_lock;
	}
	FUNC_BEGIN_CALCU_TIME(rts_rdy1);
	ap_rts(1);	/* send rts to bp , and rts also is wakeup pin */


	if (!bp_rdy()) {	/* wait for bp rdy */
#ifdef SPI_SP8803_CONFLICT_METHOD

		if (wait_event_interruptible_timeout(modem_dev.spi_write_wq,
					  ((/* modem_dev.modem_rdy == 1 */bp_rdy()) || (modem_dev.opened == 0)),
					   msecs_to_jiffies(500/* 3000 */)) == 0) {
			sp8803com_pr_err("can not receive bp response, ap gives up!\n");
			sp8803com_pr_err("bp_rdy = %d \n", bp_rdy());
			ret = -1;
			goto tx_done_no_lock;
		}

		if (modem_dev.opened == 0) {
			ret = -1;
			goto tx_done_no_lock;
		}
#else
		if (bp_rts()) {
			//sp8803com_pr_err("sending conflit again, ap gives up!\n");
			ret = -1;
			goto tx_done_no_lock;
		}

		modem_dev.modem_rdy = bp_rdy();
		if (!bp_rdy()) {
			if (wait_event_interruptible_timeout(modem_dev.spi_write_wq,
				(/* modem_dev.modem_rdy == 1 */bp_rdy() || bp_rts()), msecs_to_jiffies(30/* 3000 */)) == 0) {

				ret = -1;
				goto tx_done_no_lock;
			}
		}

#endif
	}

	if (!bp_rdy()) {
		sp8803com_pr_err("can not receive bp response2, ap gives up!\n");
		ret = -1;
		goto tx_done_no_lock;
	}
	FUNC_END_CALCU_TIME(rts_rdy1);

	FUNC_BEGIN_CALCU_TIME(spi_send);

	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_SEND_DATA);

	if (modem_dev.opened == 1) {
#ifdef SPI_SP8803_RESEND_ENABLED
		if (spi_sp8803com_resend_count >= SPI_SP8803_RESEND_MAX_COUNT) {
			sp8803com_pr_warn("resend %d times, but still failed!\n", SPI_SP8803_RESEND_MAX_COUNT);
		}
		if ((bp_resend() && (spi_sp8803com_resend_count < SPI_SP8803_RESEND_MAX_COUNT)) && (begin_retry != 1)) {
			ret = spi_sp8803com_resend_modem_data();
			spi_sp8803com_resend_count++;
		} else {
			spi_sp8803com_resend_count = 0;
			ret = spi_sp8803com_write_modem_data();
		}

		modem_dev.modem_resend = 0;
#else
		ret = spi_sp8803com_write_modem_data();
#endif
	}

	if (ret != 0) {
		sp8803com_pr_err("spi write fail\n");
		ret = -2;
	}
	FUNC_END_CALCU_TIME(spi_send);

	ap_rts(0);	/* ap send rts to bp early */

	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_VALID);

	if (modem_dev.opened == 0) {
		pr_info("test system closed, spi release1\n");
		wake_up(&(modem_dev.spi_tty_close_wq));
	}

	up(&trans_tx_sem);

	FUNC_EXIT();

	return ret;


tx_done_no_lock:

	ap_rts(0);
	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_VALID);

	ret = -1;

	up(&trans_tx_sem);

	FUNC_EXIT();

	return ret;
}

static void spi_sp8803com_show_header(unsigned char * buf, int len)
{
	int i = 0;

	FUNC_ENTER();

	sp8803com_pr_info("show header: %d\n", len);


	for (i = 0; (i < len) && (i < 16); i++) {
		sp8803com_pr_warn("show header: buf[%d] = 0x%x\n", i, buf[i]);
	}

	FUNC_EXIT();
}
/* spi_sp8803com process modem packet */
static size_t spi_sp8803com_process_modem_packet(unsigned long data)
{
	struct spi_sp8803com_modem_packet_t *packet;
	int raw_data_len = 0;
	int ret = 0;
	int copy_len = 0;
	unsigned int checksum = 0;
	unsigned int cal_checksum = 0;
	unsigned char *data_buf = NULL;

	FUNC_ENTER();

	packet = (struct spi_sp8803com_modem_packet_t *)modem_dev.rx_buf.buf_8;
	memset(modem_dev.rx_buf.buf_8, 0, 64);
	ret = sp8803com_spi_read(sp8803com_dev, modem_dev.rx_buf.buf_8, 64);
	if (ret < 0) {
		sp8803com_pr_err("spi read header fail\n");
		return ret;
	}
#ifdef SP8803COM_SPI_FIFO
	/* convert MSB to LSB */
	spi_sp8803com_msb_to_lsb(modem_dev.rx_buf.buf_8, 64);
#endif


	if (rx_packet_count != packet->header.frame_num) {
		sp8803com_pr_warn("need to confirm rx_packet num = %d\n", packet->header.frame_num);
	}
	rx_packet_count = packet->header.frame_num;
	rx_packet_count++;

	if (packet->header.head_tag != SPI_SP8803COM_MODEM_PACKET_HEADER_TAG) {
		sp8803com_pr_err("error header tag = %08x, real tag = %08x \n", packet->header.head_tag, SPI_SP8803COM_MODEM_PACKET_HEADER_TAG);
		spi_sp8803com_show_header((unsigned char*) packet, sizeof(struct spi_sp8803com_modem_packet_t));
		/* read 4k, and avoid modem cash has dirty data, fix modem bug */
		ret = sp8803com_spi_read(sp8803com_dev, modem_dev.rx_buf.buf_8, SPI_SP8803COM_MODEM_BUFFER_SIZE);
		ret = -ERR_HEAD;
		FUNC_EXIT();
		return ret;
	}

	if (packet->header.packet_type != SPI_SP8803COM_MODEM_PACKET_TYPE) {
		sp8803com_pr_err("error header type = %08x, real type = %08x \n", packet->header.packet_type, SPI_SP8803COM_MODEM_PACKET_TYPE);
		spi_sp8803com_show_header((unsigned char*) packet, sizeof(struct spi_sp8803com_modem_packet_t));
		/* read 4k, and avoid modem cash has dirty data, fix modem bug */
		ret = sp8803com_spi_read(sp8803com_dev, modem_dev.rx_buf.buf_8, SPI_SP8803COM_MODEM_BUFFER_SIZE);
		ret = -ERR_TYPE;
		FUNC_EXIT();
		return ret;
	}

	/* begin to receive data */
	data_buf = modem_dev.rx_data_buf;
	raw_data_len = packet->header.len;
	modem_dev.rx_data_len = packet->header.len;
	checksum = packet->header.reserved;

	sp8803com_pr_info("data_len = %d\n", modem_dev.rx_data_len);

	if (packet->header.len > SPI_SP8803COM_BUFFER_SIZE) {
		sp8803com_pr_err("error header len = %08x\n", raw_data_len);
		spi_sp8803com_show_header((unsigned char*) packet, sizeof(struct spi_sp8803com_modem_packet_t));
		/* read 4k, and avoid modem cash has dirty data, fix modem bug */
		ret = sp8803com_spi_read(sp8803com_dev, modem_dev.rx_buf.buf_8, SPI_SP8803COM_MODEM_BUFFER_SIZE);
		ret = -ERR_LEN;
		FUNC_EXIT();
		return ret;
	}

	/* packet header lenth is 16 bytes */
	copy_len = 48;
	memcpy(data_buf, modem_dev.rx_buf.buf_8 + 16, copy_len);

	raw_data_len -= 48;
	data_buf += copy_len;


	if (raw_data_len > 0) {
		ret = sp8803com_spi_read(sp8803com_dev, modem_dev.rx_buf.buf_8, ((raw_data_len + 63)>>6)<<6);

		if (ret < 0) {
			sp8803com_pr_err("spi read fail\n");
			return ret;
		}
#ifdef SP8803COM_SPI_FIFO
		/* convert MSB to LSB */
		spi_sp8803com_msb_to_lsb(modem_dev.rx_buf.buf_8, raw_data_len);
#endif
		memcpy(data_buf, modem_dev.rx_buf.buf_8, raw_data_len);
	}
	cal_checksum = 0;
#ifdef SPI_SP8803_CHECKSUM
	cal_checksum = spi_sp8803com_calculate_checksum(modem_dev.rx_data_buf, modem_dev.rx_data_len);

	if (checksum != cal_checksum) {
		sp8803com_pr_err("error checksum = %d, cal_checksum = %d \n", checksum , cal_checksum);
		ret = -ERR_CRC;
		FUNC_EXIT();
		return ret;
	}
#endif
	spi_sp8803com_show_data(modem_dev.rx_data_buf, modem_dev.rx_data_len);

	FUNC_EXIT();

	return ret;
}

static void spi_sp8803com_rx(unsigned long data)
{
	int ret = 0;
	//u64 nsec_diff = 0;
	//u64 msec_diff = 0;
	//u64 nsec_ap_rdy_start = 0;

	FUNC_BEGIN_DECLARE_VAR2(spi_receive, spi_tty);

	FUNC_ENTER();

	down(&trans_rx_sem);
	ap_rdy(1);
	//nsec_ap_rdy_start = cpu_clock(UINT_MAX);
	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_RECEIVE_DATA);

	FUNC_BEGIN_CALCU_TIME(spi_receive);

	down(&spi_read_buf_sem);

	if (modem_dev.opened == 1) {
		ret = spi_sp8803com_process_modem_packet(0);
	}
	up(&spi_read_buf_sem);

	FUNC_END_CALCU_TIME(spi_receive);

	FUNC_BEGIN_CALCU_TIME(spi_tty);

	/* inform tty read when read normal data */
	if (ret == 0) {
		sp8803com_pr_info("spi_sp8803com_rx ret = %d\n", ret);
		spi_sp8803com_notify(NULL, SPI_EVENT_DATA);
#ifdef SPI_SP8803_RESEND_ENABLED
		ap_resend_set(0);
#endif
	} else {
		sp8803com_spi_read_buf_clear();
#ifdef SPI_SP8803_RESEND_ENABLED
		if (modem_dev.opened == 1) {
			sp8803com_pr_warn("need modem resend\n");
			ap_resend_set(1);
		}
#endif
	}

	modem_dev.modem_rts = 0;/* avoid enter again */
/*
	nsec_diff = cpu_clock(UINT_MAX) - nsec_ap_rdy_start;
	msec_diff = div64_u64(nsec_diff, 1000000);

	if (msec_diff < 1) {
		hr_msleep(1 - msec_diff);
	}
 */
	ap_rdy(0);
	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_VALID);
	if (modem_dev.opened == 0) {
		pr_info("test system closed, spi release2\n");
		wake_up(&(modem_dev.spi_tty_close_wq));
	}

	up(&trans_rx_sem);

	FUNC_END_CALCU_TIME(spi_tty);

	FUNC_EXIT();
}
#ifdef SPI_KTHREAD_ENABLE
static int spi_sp8803com_rx_thread(void *data)
{
	FUNC_ENTER();

	set_current_state(TASK_INTERRUPTIBLE);
	while (!kthread_should_stop()) {

		wait_event_interruptible(modem_dev.spi_read_wq,
			   (((1 == modem_dev.modem_rts) || (modem_dev.rx_data_len > 0)) && (modem_dev.suspended == 0)));

		mutex_lock(&spi_rx_lock);
		if (modem_dev.rx_data_len > 0) {
			if (wait_event_interruptible_timeout(modem_dev.spi_tty_unthrottle_wq, (spi_platform_tty_throttle_status() == 0), msecs_to_jiffies(300)) == 0) {
				sp8803com_pr_warn("do not receive unthrottle event\n");
			}
			spi_sp8803com_notify(NULL, SPI_EVENT_DATA);
		}

		if (1 == modem_dev.modem_rts) {
			if (modem_dev.rx_data_len == 0) {
				spi_sp8803com_rx(0);
			}
		}
		mutex_unlock(&spi_rx_lock);
	}
	set_current_state(TASK_RUNNING);

	sp8803com_pr_err(" the thread is stop, need check\n");
	FUNC_EXIT();
	return 0;
}
static int spi_sp8803com_tx_thread(void *data)
{
	FUNC_ENTER();

	set_current_state(TASK_INTERRUPTIBLE);
	while (!kthread_should_stop()) {

#ifdef SPI_SP8803_RESEND_ENABLED
		wait_event_interruptible(modem_dev.spi_write_wq,
					   (((!bp_rdy()) && (sp8803com_spi_write_buf_length() != 0))
					||((modem_dev.modem_resend == 1) && (!bp_rdy()))) && (modem_dev.opened == 1)) ;

#else
		wait_event_interruptible(modem_dev.spi_write_wq,
					   (!bp_rdy()) && (sp8803com_spi_write_buf_length() != 0) && (modem_dev.opened == 1));
#endif

		mutex_lock(&spi_tx_lock);
		spi_sp8803com_xmit_buf(modem_dev.tx_data_buf, modem_dev.tx_data_len);
		mutex_unlock(&spi_tx_lock);
	}
	set_current_state(TASK_RUNNING);

	sp8803com_pr_err(" the thread is stop, need check\n");
	FUNC_EXIT();
	return 0;
}
#else
static int spi_sp8803com_rx_thread(void *data)
{
	struct sched_param param = {.sched_priority = MAX_RT_PRIO - 1 };

	FUNC_ENTER();

	sched_setscheduler(current, SCHED_FIFO, &param);

	daemonize("spi_rx1");

	set_task_comm(current, "spi_rx1");

	while (1) {

		wait_event_interruptible(modem_dev.spi_read_wq,
			   (((1 == modem_dev.modem_rts) || (modem_dev.rx_data_len > 0)) && (modem_dev.suspended == 0)));

		mutex_lock(&spi_rx_lock);
		if (modem_dev.rx_data_len > 0) {
			 if (wait_event_interruptible_timeout(modem_dev.spi_tty_unthrottle_wq, (spi_platform_tty_throttle_status() == 0), msecs_to_jiffies(300)) == 0) {
				sp8803com_pr_warn("do not receive unthrottle event\n");
			}
			spi_sp8803com_notify(NULL, SPI_EVENT_DATA);
		}

		if (1 == modem_dev.modem_rts) {
			if (modem_dev.rx_data_len == 0) {
				spi_sp8803com_rx(0);
			}
		}

		mutex_unlock(&spi_rx_lock);
	}

	FUNC_EXIT();

	return 1;
}


static int spi_sp8803com_tx_thread(void *data)
{
	struct sched_param param = {.sched_priority = MAX_RT_PRIO - 2 };

	FUNC_ENTER();

	sched_setscheduler(current, SCHED_FIFO, &param);

	daemonize("spi_tx1");

	set_task_comm(current, "spi_tx1");


	while (1) {
#ifdef SPI_SP8803_RESEND_ENABLED
		wait_event_interruptible(modem_dev.spi_write_wq,
					   (((!bp_rdy()) && (sp8803com_spi_write_buf_length() != 0))
					||((modem_dev.modem_resend == 1) && (!bp_rdy()))) && (modem_dev.opened == 1)) ;

#else
		wait_event_interruptible(modem_dev.spi_write_wq,
					   (!bp_rdy()) && (sp8803com_spi_write_buf_length() != 0) && (modem_dev.opened == 1));
#endif
		mutex_lock(&spi_tx_lock);
		spi_sp8803com_xmit_buf(modem_dev.tx_data_buf, modem_dev.tx_data_len);
		mutex_unlock(&spi_tx_lock);
	}

	FUNC_EXIT();

	return 1;
}
#endif
static irqreturn_t modem_rts_handler(int irq, void *dev)
{
	FUNC_BEGIN_DECLARE_VAR(bp_rts_change);
	FUNC_ENTER();

	if (modem_dev.opened == 0) {
		sp8803com_pr_warn("tty devices isn't opened, so do not response rts\n");
		FUNC_EXIT();
		return IRQ_HANDLED;
		}

	modem_dev.modem_rts = bp_rts();
	if (1 == modem_dev.modem_rts) {
		FUNC_BEGIN_CALCU_TIME(bp_rts_change);
		wake_up_interruptible(&(modem_dev.spi_read_wq));
#ifdef SPI_SP8803COM_WORKQUEUE
		ret = queue_work(modem_dev.rx_workqueue, &modem_dev.rx_work_data);
		if (!ret) {
			sp8803com_pr_err(" queue work is under work queue\n");
		}
#endif
	} else {
		FUNC_END_CALCU_TIME(bp_rts_change);
		wake_up_interruptible(&(modem_dev.spi_write_wq));
	}

	FUNC_EXIT();
	return IRQ_HANDLED;
}

static irqreturn_t modem_rdy_handler(int irq, void *dev)
{
	FUNC_BEGIN_DECLARE_VAR(bp_rdy_change);
	FUNC_ENTER();

	modem_dev.modem_rdy = bp_rdy();
	if (modem_dev.modem_rdy == 1) {
		FUNC_BEGIN_CALCU_TIME(bp_rdy_change);
	} else {
		FUNC_END_CALCU_TIME(bp_rdy_change);
#ifdef SPI_SP8803_RESEND_ENABLED
		modem_dev.modem_resend = bp_resend();
#endif
	}

	wake_up_interruptible(&(modem_dev.spi_write_wq));

	FUNC_EXIT();
	return IRQ_HANDLED;
}

#ifdef MODEM_LIFE_HANDLER
static irqreturn_t modem_life_handler(int irq, void *dev)
{
	FUNC_ENTER();

	FUNC_EXIT();
	return IRQ_HANDLED;

}
#endif


static ssize_t spi_sp8803com_xmit_buf(unsigned char *buf, ssize_t len)
{
	int ret = 0;
	int retry_count = 0;

	FUNC_ENTER();

	/* call spi's send functions */
	begin_retry = 0;
	do {
		if (begin_retry != 0) {
			hr_msleep(2);
		}
		ret = spi_sp8803com_tx(buf, len);
		if (modem_dev.opened == 0) {
			return ret;
		}
		if (ret == -2) {
			begin_retry = 2; //spi transmit error
		} else {
			begin_retry = 1;
		}
	}
	while ((ret != 0) && (retry_count++ < 10));

	begin_retry = 0;

	if (ret != 0) {
		sp8803com_pr_err("modem no response, ret = %d\n", ret);
		spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_MODEM_NO_RESPONSE);
		sp8803com_spi_write_buf_clear();
		wake_up_interruptible(&(modem_dev.spi_tty_write_wq));
	}

	FUNC_EXIT();

	return ret;
}
#ifdef SPI_SP8803COM_WORKQUEUE
/* workqueue - pull messages from queue & process */
static void spi_sp8803com_tx_workq(struct work_struct *work)
{
	int actual = 0;
	struct spi_sp8803com_modem_dev_t      *dd =
		container_of(work, struct spi_sp8803com_modem_dev_t, tx_work_data);

	FUNC_ENTER();

	if (dd->tx_data_len > 0) {
		actual = spi_sp8803com_xmit_buf(dd->tx_data_buf, dd->tx_data_len);
	} else {
		pr_info("spi_sp8803com_tx_workq, tx_data_len = 0\n");
	}

	sp8803com_spi_write_buf_clear();
	FUNC_EXIT();

}

/* workqueue - pull messages from queue & process */
static void spi_sp8803com_rx_workq(struct work_struct *work)
{
	FUNC_ENTER();

	if (1 == modem_dev.modem_rts) {

		if (modem_dev.rx_data_len == 0) /* need tty read from buffer */{
			spi_sp8803com_rx(0);
		}
	}

	FUNC_EXIT();
}
#endif  /* SPI_SP8803COM_WORKQUEUE */
static int spi_sp8803com_probe(struct spi_device *sp8803com)
{
	int retval = 0;
	struct spi_sp8803com_platform_data *pdata;

	FUNC_ENTER();

	sp8803com_dev = sp8803com;

	if (!sp8803com_dev) {
		sp8803com_pr_err("spi sp8803 devices is null\n");
		return -EINVAL;
	}

	if (!sp8803com_dev->dev.platform_data) {
		sp8803com_pr_err("spi sp8803 devices platform data is null\n");
		return -EINVAL;
	}
	pdata = (struct spi_sp8803com_platform_data *) sp8803com_dev->dev.platform_data;
	memcpy(&modem_dev.pins, &pdata->pins, sizeof(struct bp_handshake_pins));

	sp8803com_dev->bits_per_word = 32;
	spi_setup(sp8803com_dev);

	/* system initialized */
	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_INITIALIZED);
	spi_sp8803com_notify = spi_sp8803com_do_nothing_notify;

#if 0 /* will do this in modem power on */
	ap_rts(0);
	ap_rdy(1);
	ap_resend(0);
#endif

	init_MUTEX(&trans_tx_sem);
	init_MUTEX(&trans_rx_sem);

	init_MUTEX(&spi_write_buf_sem);
	init_MUTEX(&spi_read_buf_sem);
	init_MUTEX(&spi_dma_write_sem);


	modem_dev.rbuf = (u8 *) kmalloc(SPI_SP8803COM_BUFFER_SIZE + SPI_SP8803COM_PACKET_HEADER_LEN + 64, GFP_KERNEL);
	if (modem_dev.rbuf == NULL) {
		sp8803com_pr_err("modem_dev.rbuf can not alloc buffer\n");
		goto err_alloc_rbuf;
	}

	modem_dev.tbuf = (u8 *) kmalloc(SPI_SP8803COM_BUFFER_SIZE + SPI_SP8803COM_PACKET_HEADER_LEN + 64, GFP_KERNEL);
	if (modem_dev.tbuf == NULL) {
		sp8803com_pr_err("modem_dev.tbuf can not alloc buffer\n");
		goto err_alloc_tbuf;
	}

	modem_dev.rx_buf.buf_8 = (unsigned char*)((((unsigned int)(modem_dev.rbuf) + 63) >> 6) << 6);
#ifdef SP8803COM_SPI_TX_FIFO
	modem_dev.tx_buf.buf_8 = (unsigned char*)((((unsigned int)(modem_dev.tbuf) + 63) >> 6) << 6) + 1;
#else
	modem_dev.tx_buf.buf_8 = (unsigned char*)((((unsigned int)(modem_dev.tbuf) + 63) >> 6) << 6);
#endif


	modem_dev.rx_data_buf = (u8 *) kmalloc(SPI_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
	if (NULL == modem_dev.rx_data_buf) {
		sp8803com_pr_err("modem_dev.rx_data_buf can not alloc buffer\n");
		goto err_alloc_rx_buf;
	}

	modem_dev.tx_data_buf = (u8 *) kmalloc(SPI_SP8803COM_BUFFER_SIZE, GFP_KERNEL);
	if (NULL == modem_dev.tx_data_buf) {
		sp8803com_pr_err("modem_dev.tx_data_buf can not alloc buffer\n");
		goto err_alloc_tx_buf;
	}

	modem_dev.rx_data_len = 0;
	modem_dev.tx_data_len = 0;
	modem_dev.rx_dma_data_len = 0;

	modem_dev.suspended = 0;
	modem_dev.opened = 0;
	modem_dev.modem_wakeup_irq = -1;

	modem_dev.modem_rdy = 0;
	modem_dev.modem_rts = 0;
	modem_dev.modem_resend = 0;
	modem_dev.modem_life = 0;


	init_waitqueue_head(&modem_dev.spi_write_wq);
	init_waitqueue_head(&modem_dev.spi_read_wq);

	init_waitqueue_head(&modem_dev.spi_write_thread_wq);
	init_waitqueue_head(&modem_dev.spi_read_thread_wq);

	init_waitqueue_head(&modem_dev.spi_tty_write_wq);
	init_waitqueue_head(&modem_dev.spi_tty_unthrottle_wq);
	init_waitqueue_head(&modem_dev.spi_tty_close_wq);

	modem_dev.enable_irq = false;

#ifdef SPI_KTHREAD_ENABLE
	spi_tx_task = kthread_create(spi_sp8803com_tx_thread, NULL, "spi_sp8803_tx");
	spi_rx_task = kthread_create(spi_sp8803com_rx_thread, NULL, "spi_sp8803_rx");

	wake_up_process(spi_tx_task);
	wake_up_process(spi_rx_task);
#else
	/* add rx thread */
	retval = kernel_thread(spi_sp8803com_rx_thread, NULL, 0);

	/* add tx thread */
	retval = kernel_thread(spi_sp8803com_tx_thread, NULL, 0);
#endif


#ifdef SPI_SP8803COM_WORKQUEUE
	INIT_WORK(&modem_dev.tx_work_data, spi_sp8803com_tx_workq);
	modem_dev.tx_workqueue = create_singlethread_workqueue("spi_tx1");
	if (!modem_dev.tx_workqueue) {
		goto err_probe_tx_workq;
	}

	INIT_WORK(&modem_dev.rx_work_data, spi_sp8803com_rx_workq);
	modem_dev.rx_workqueue = create_singlethread_workqueue("spi_rx1");
	if (!modem_dev.rx_workqueue) {
		goto err_probe_rx_workq;
	}
#endif
	spi_sp8803com_update_modem_state(SPI_SP8803COM_STATUS_VALID);

	FUNC_EXIT();
	return 0;

#ifdef SPI_SP8803COM_WORKQUEUE
err_probe_rx_workq:
err_probe_tx_workq:
	kfree(modem_dev.tx_data_buf);
#endif

err_alloc_tx_buf:
	kfree(modem_dev.rx_data_buf);
err_alloc_rx_buf:
	kfree(modem_dev.tbuf);
err_alloc_tbuf:
	kfree(modem_dev.rbuf);
err_alloc_rbuf:

#ifdef SPI_KTHREAD_ENABLE
	kthread_stop(spi_tx_task);
	kthread_stop(spi_rx_task);
#endif

	FUNC_EXIT();
	return retval;
}

/*
static void spi_sp8803com_prevent_sleep(void)
{
	wake_lock(&wakelock);
	wake_lock(&idlelock);
}

static void spi_sp8803com_allow_sleep(void)
{
	wake_unlock(&idlelock);
	wake_unlock(&wakelock);
}
*/

#ifdef CONFIG_PM
static int spi_sp8803com_suspend(struct spi_device *sp8803com, pm_message_t pmsg)
{
	FUNC_ENTER();
	pr_info("spi_sp8803com_suspend\n");
	if (modem_dev.opened == 0) {
		return 0;
	}
	pr_info("spi_sp8803com_suspend2\n");
	modem_dev.modem_wakeup_irq = gpio_to_irq(modem_dev.pins.bp_rts_gpio);
	enable_irq_wake(gpio_to_irq(modem_dev.pins.bp_rts_gpio));
	modem_dev.suspended = 1;
	FUNC_EXIT();
	return 0;
}


static int spi_sp8803com_resume(struct spi_device *sp8803com)
{
	FUNC_ENTER();
	pr_info("spi_sp8803com_resume\n");
	if (modem_dev.opened == 0) {
		return 0;
	}
	pr_info("spi_sp8803com_resume2\n");
	disable_irq_wake(gpio_to_irq(modem_dev.pins.bp_rts_gpio));
	modem_dev.modem_wakeup_irq = -1;
	modem_dev.suspended = 0;
	wake_up_interruptible(&(modem_dev.spi_read_wq));
	FUNC_EXIT();
	return 0;
}
#else
#define spi_sp8803com_suspend NULL
#define spi_sp8803com_resume NULL
#endif /* CONFIG_PM */

static int spi_sp8803com_remove(struct spi_device *sp8803com)
{
	FUNC_ENTER();
#ifdef SPI_KTHREAD_ENABLE
	kthread_stop(spi_tx_task);
	kthread_stop(spi_rx_task);
#endif
	FUNC_EXIT();
	return 0;
}

static struct spi_driver spi_sp8803com = {
	.driver = {
		.name = "spi_sp8803com",
		.owner = THIS_MODULE,
	},
	.suspend	= spi_sp8803com_suspend,
	.resume		= spi_sp8803com_resume,
	.probe = spi_sp8803com_probe,
	.remove = __devexit_p(spi_sp8803com_remove),
};

static int __init spi_sp8803com_init(void)
{
	int ret = 0;

	FUNC_ENTER();

	ret = spi_register_driver(&spi_sp8803com);

	if (ret < 0) {
		sp8803com_pr_err("failed to register spi driver\n");
		return ret;
	}

	//spi_platform_tty_register();

	FUNC_EXIT();

	/* define spi print level */
	g_spi_print_level = MSG_WARNING;

	return 0;
}

module_init(spi_sp8803com_init);

static void __exit spi_sp8803com_exit(void)
{
	FUNC_ENTER();

	spi_unregister_driver(&spi_sp8803com);

	FUNC_EXIT();
	return;
}
module_exit(spi_sp8803com_exit);

MODULE_DESCRIPTION("HTC with spreadtrum SC8803 SPI Controller driver");
MODULE_AUTHOR("Huifang Li <Huifang_li@htc.com>");
MODULE_LICENSE("GPL");
MODULE_ALIAS("platform:PRO#TD");
