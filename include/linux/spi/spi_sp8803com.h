/* include/linux/spi/spi_sp8803com.h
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
 */

#ifndef __SPI_SP8803COM_H__
#define __SPI_SP8803COM_H__

#include <linux/semaphore.h>

/* for code migration */
#ifndef init_MUTEX
#define init_MUTEX(sem)    sema_init(sem,1)
#endif

#ifndef init_MUTEX_LOCKED
#define init_MUTEX_LOCKED(sem) sema_init(sem,0)
#endif

/* handshake pin with bp modem */
struct bp_handshake_pins {
	int ap_rts_gpio; /* AP_RTS */
	int ap_rdy_gpio; /* AP_RDY */
	int ap_rsd_gpio; /* AP_RESEND */
	int bp_rts_gpio; /* BP_RTS */
	int bp_rdy_gpio; /* BP_RDY */
	int bp_rsd_gpio; /* BP_RESEND */
};

struct spi_sp8803com_platform_data {
	struct bp_handshake_pins pins;
	int resend_enable;
};


/*if mark it will enable DMA feature*/

#define SPI_EVENT_DATA 1
#define SPI_EVENT_OPEN 2
#define SPI_EVENT_CLOSE 3
#define SPI_EVENT_STATUS 4
#define SPI_EVENT_REOPEN_READY 5

enum {
	MSG_MSGDUMP,
	MSG_DEBUG,
	MSG_INFO,
	MSG_WARNING,
	MSG_LIGHT,
	MSG_ERROR,
	MSG_NONE
};

#define SPI_SP8803COM_DEBUG

#ifdef SPI_SP8803COM_DEBUG

/* Special ioctl() for setting debug level */
#define SPI_SP8803COM_DEBUG_LEVEL 0x5483

extern int g_spi_print_level;

static const char strLog[6] = {
	'M',
	'D',
	'I',
	'W',
	'L',
	'E',
};

#define spi_print(level, fmt, args...) do { \
	if (level >= g_spi_print_level) \
		printk(KERN_WARNING "[SPI_SP8803COM]<%c>[%s:%d]: " fmt, \
			strLog[level], __func__, __LINE__, ##args); \
} while (0)

#define sp8803com_pr_info( fmt, args...)  do { \
	spi_print(MSG_INFO, fmt, ##args );\
} while (0)

#define sp8803com_pr_err( fmt, args...)  do { \
	spi_print(MSG_ERROR, fmt, ##args );\
} while (0)

#define sp8803com_pr_warn( fmt, args...) do { \
	spi_print(MSG_WARNING, fmt, ##args );\
} while (0)

#define sp8803com_pr_light( fmt, args...) do { \
	spi_print(MSG_LIGHT, fmt, ##args );\
} while (0)

#define FUNC_ENTER() do { \
	spi_print(MSG_MSGDUMP, "enter\n");\
} while (0)

#define FUNC_EXIT() do { \
	spi_print(MSG_MSGDUMP, "exit\n");\
} while (0)

#else /* SPI_SP8803COM_DEBUG */

#define spi_print(level, fmt, args...) do { } while (0)
#define sp8803com_pr_info( fmt, args...)  do { } while (0)
#define sp8803com_pr_err( fmt, args...)  do { } while (0)
#define sp8803com_pr_warn( fmt, args...) do { } while (0)
#define sp8803com_pr_light( fmt, args...) do { } while (0)
#define FUNC_ENTER() do { } while (0)
#define FUNC_EXIT() do { } while (0)

#endif /* SPI_SP8803COM_DEBUG */


#if 0 /* SPI profile enable */

#ifdef SPI_SP8803COM_C

extern int gcalcu_time = 0;
extern struct timeval start, stop, diff;
extern int start1 , stop1;
#endif

#define FUNC_BEGIN_DECLARE_VAR(s) \
static unsigned int  u ## s = 0;\
static unsigned int  u1 ## s = 0;\
static unsigned int  u2 ## s = 0;

#define FUNC_BEGIN_DECLARE_VAR2(s ,s1) \
static unsigned int  u ## s = 0;\
static unsigned int  u1 ## s = 0;\
static unsigned int  u2 ## s = 0;\
static unsigned int  u ## s1 = 0;\
static unsigned int  u1 ## s1 = 0;\
static unsigned int  u2 ## s1 = 0;\

#define FUNC_BEGIN_DECLARE_VAR3(s ,s1, s2) \
static unsigned int  u ## s = 0;\
static unsigned int  u1 ## s = 0;\
static unsigned int  u2 ## s = 0;\
static unsigned int  u ## s1 = 0;\
static unsigned int  u1 ## s1 = 0;\
static unsigned int  u2 ## s1 = 0;\
static unsigned int  u ## s2 = 0;\
static unsigned int  u1 ## s2 = 0;\
static unsigned int  u2 ## s2 = 0;


/*jiffies_to_msecs(jiffies)*/
#define FUNC_BEGIN_CALCU_TIME(s) do { \
       u1 ## s = jiffies;\
}while (0)

#define FUNC_END_CALCU_TIME(s) do { \
	static unsigned int calcu_count ## s = 0;\
	static int i = 1;\
	static unsigned min = 0xbbbbbbbb;\
        if (u1 ## s == 0 ) break;\
	u2 ## s = jiffies;\
	min = min < (u2 ## s - u1 ## s)? min:(u2 ## s - u1 ## s);\
	u ## s += u2 ## s - u1 ## s ;\
		if ( calcu_count ## s ++ >=(5000*i) ){\
	printk(KERN_ERR "[SPI_SP8803COM] %s-line %d count = %d, t_time = %d, min_time = %d", \
__func__, __LINE__, calcu_count ## s, jiffies_to_msecs(u ## s),  jiffies_to_msecs(min) );\
		i++;\
	};\
}while(0)
#else

#define FUNC_BEGIN_DECLARE_VAR(s) do { } while (0)
#define FUNC_BEGIN_DECLARE_VAR2(s ,s1) do { } while (0)
#define FUNC_BEGIN_DECLARE_VAR3(s ,s1, s2)  do { } while (0)
#define FUNC_BEGIN_CALCU_TIME(s) do { } while (0)
#define FUNC_END_CALCU_TIME(s) do { } while (0)

#endif /* profile end */

extern ssize_t sp8803com_tty_read(struct file *file, unsigned char *buf, size_t count );
extern ssize_t sp8803com_tty_write(struct file *file, unsigned char *buf, size_t count );
extern int sp8803com_tty_open(const char *name, void *priv, void (*notify)(void *, unsigned));
extern int sp8803com_tty_close(void);
extern int sp8803com_tty_read_avail(void);
extern int sp8803com_tty_write_avail(void);
extern int sp8803com_tty_chars_in_buffer(void);
extern int sp8803com_tty_ioctl(unsigned int cmd, unsigned long arg);
extern void spi_sp8803com_tty_retry_read(void);
extern int  spi_platform_tty_register(void);
extern int  spi_platform_tty_throttle_status(void);

#endif  /*__SPI_SP8803COM_H__*/
