#ifndef __SDIO_SP8803COM_H__
#define __SDIO_SP8803COM_H__

enum { MSG_MSGDUMP, MSG_DEBUG, MSG_INFO, MSG_WARNING, MSG_LIGHT, MSG_ERROR, MSG_NONE };

#define SDIO_SP8803COM_DEBUG 1

#ifdef SDIO_SP8803COM_DEBUG

/* Special ioctl() for setting debug level */
#define SDIO_SP8803COM_DEBUG_LEVEL 0x5483
#define SDIO_TTY_DEBUG 1
int g_sdio_print_level = 3;

static const char Logstr[6] = {
	'M',
	'D',
	'I',
	'W',
	'L',
	'E',
};

#define sdio_print(level, fmt, args...) do { \
	if (level >= g_sdio_print_level) \
		printk(KERN_WARNING "[SDIO_SP8803COM]<%c>[%s:%d]: " fmt, \
			Logstr[level], __func__, __LINE__, ##args); \
} while (0)

#define sp8803com_pr_info(fmt, args...)  do { \
	sdio_print(MSG_INFO, fmt, ##args);\
} while (0)

#define sp8803com_pr_err(fmt, args...)  do { \
	sdio_print(MSG_ERROR, fmt, ##args);\
} while (0)

#define sp8803com_pr_warn(fmt, args...) do { \
	sdio_print(MSG_WARNING, fmt, ##args);\
} while (0)

#define sp8803com_pr_light(fmt, args...) do { \
	sdio_print(MSG_LIGHT, fmt, ##args);\
} while (0)

#define FUNC_ENTER() do { \
	sdio_print(MSG_MSGDUMP, "enter\n");\
} while (0)

#define FUNC_EXIT() do { \
	sdio_print(MSG_MSGDUMP, "exit\n");\
} while (0)


#else /* SDIO_SP8803COM_DEBUG */

#define sdio_print(level, fmt, args...) do { } while (0)

#define sp8803com_pr_info(fmt, args...)  do { } while (0)

#define sp8803com_pr_err(fmt, args...)  do { } while (0)

#define sp8803com_pr_warn(fmt, args...) do { } while (0)

#define sp8803com_pr_light(fmt, args...) do { } while (0)

#define FUNC_ENTER() do { } while (0)

#define FUNC_EXIT() do { } while (0)

#endif /* SDIO_SP8803COM_DEBUG */

int sdio_platform_tty_throttle_status(void);

static void sdio_tty_read(void);

static struct sdio_tty_dev *sdio_dev;

extern void modem_detect(bool,unsigned int);

/*#define SDIO_SP8803COM_WRITE	1*/
#define SDIO_WORKER_WRITE 	1

#define BP_TO_AP 			(81)

#define SP8803COM_ADDR          	(0x00)
#define SDIO_SP8803COM_BUFFER_SIZE	(4096)
#ifdef SDIO_WORKER_WRITE
#define FIFO_SIZE 			SDIO_SP8803COM_BUFFER_SIZE
#endif
#define SP8803COM_VENDOR		(0x0)
#define SP8803COM_DEVICE		(8800)
#define SDIO_SP8803COM_MODEM_PACKET_HEADER_TAG 		0x7E7F
#define SDIO_SP8803COM_MODEM_PACKET_TYPE		0xAA55
#define SDIO_BLOCK_SIZE			(256)

#define SDIO_VALID			(0x01)
#define SDIO_IO_ONGOING			(0x02)
#define SDIO_OPENING			(0X03)

#define UART_NR			1	/* Number of UARTs this driver can handle */

struct sdio_tty_dev {
	struct tty_port		port;
	struct kref		kref;
	struct tty_struct	*tty;
	unsigned int		index;
	unsigned int		status;
	struct sdio_func	*func;
	struct mutex		func_lock;
	struct task_struct	*in_sdio_uart_irq;
	unsigned int		regs_offset;

	union {
		char 		*buf_8;
		short 		*buf_16;
		int 		*buf_32;
	} rx_buf;

	char 			*rx_data_buf;

	int 			throttle_flag;
	volatile int 		mdm_to_ap2;

	wait_queue_head_t 	sdio_read_wq;
	wait_queue_head_t	sdio_tty_unthrottle_wq;
	wait_queue_head_t	sdio_tty_close_wq;
	int			mdm_ap2_irq;


	struct task_struct	*sdio_rx_task;
	unsigned char 		*rbuf;
	volatile short 		rx_data_len;
	struct timer_list 	buf_req_timer;
	int			open_count;
	bool  			suspended;
	bool   			opened;
	bool   			enable_irq;
	bool			header_read;
	bool			remove_pending;
	struct wake_lock 	sdio_wake_lock;
	bool			wakelock_held;
#ifdef SDIO_SP8803COM_WRITE
	union {
		char 		*buf_8;
		short 		*buf_16;
		int 		*buf_32;
	} tx_buf;

	char 			*tx_data_buf;
	volatile short 		tx_data_len;
	struct task_struct	*sdio_tx_task;

	unsigned char 		*tbuf;
	wait_queue_head_t 	sdio_write_wq;
	wait_queue_head_t 	sdio_tty_write_wq;
#endif
#ifdef SDIO_WORKER_WRITE
	unsigned char *trans_buffer;
	spinlock_t		write_lock;
	struct kfifo		transmit_fifo;
	char *work_name;
	struct workqueue_struct *write_q;
	struct work_struct	write_work;

#endif

};

struct sdio_sp8803com_modem_packet_header_t {
	unsigned short head_tag;		/*0x0x7E7F */
	unsigned short packet_type;		/*0xAA55 */
	unsigned int   len;
	unsigned int   reserved;
};

struct sdio_sp8803com_modem_packet_t {
	struct sdio_sp8803com_modem_packet_header_t header;
};

#endif  /*__SDIO_SP8803COM_H__*/
