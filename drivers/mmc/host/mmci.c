/*
 *  linux/drivers/mmc/host/mmci.c - ARM PrimeCell MMCI PL180/1 driver
 *
 *  Copyright (C) 2003 Deep Blue Solutions, Ltd, All Rights Reserved.
 *  Copyright (C) 2010 ST-Ericsson SA
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/init.h>
#include <linux/ioport.h>
#include <linux/device.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/highmem.h>
#include <linux/log2.h>
#include <linux/mmc/pm.h>
#include <linux/mmc/host.h>
#include <linux/mmc/card.h>
#include <linux/amba/bus.h>
#include <linux/clk.h>
#include <linux/scatterlist.h>
#include <linux/gpio.h>
#include <linux/regulator/consumer.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/amba/mmci.h>
#include <linux/pm_runtime.h>
#include <linux/timer.h>

#include <asm/div64.h>
#include <asm/io.h>
#include <asm/sizes.h>

#include "mmci.h"

#define DRIVER_NAME "mmci-pl18x"

#define MAX_CBP_WAIT_TIMEOUT	600

#define SDIOIT_PIN	76

static unsigned int fmax = 515633;

/**
 * struct variant_data - MMCI variant-specific quirks
 * @clkreg: default value for MCICLOCK register
 * @clkreg_enable: enable value for MMCICLOCK register
 * @dma_sdio_req_ctrl: enable value for DMAREQCTL register for SDIO write
 * @datalength_bits: number of bits in the MMCIDATALENGTH register
 * @fifosize: number of bytes that can be written when MMCI_TXFIFOEMPTY
 *	      is asserted (likewise for RX)
 * @fifohalfsize: number of bytes that can be written when MCI_TXFIFOHALFEMPTY
 *		  is asserted (likewise for RX)
 * @sdio: variant supports SDIO
 * @st_clkdiv: true if using a ST-specific clock divider algorithm
 * @blksz_datactrl16: true if Block size is at b16..b30 position in datactrl register
 * @non_power_of_2_blksize: true if block sizes can be other than power of two
 * @pwrreg_powerup: power up value for MMCIPOWER register
 * @signal_direction: input/out direction of bus signals can be indicated
 * @pwrreg_ctrl_power: bits in MMCIPOWER register controls ext. power supply
 */
struct variant_data {
	unsigned int		clkreg;
	unsigned int		clkreg_enable;
	unsigned int		dma_sdio_req_ctrl;
	unsigned int		datalength_bits;
	unsigned int		fifosize;
	unsigned int		fifohalfsize;
	bool			sdio;
	bool			st_clkdiv;
	bool			blksz_datactrl16;
	bool			non_power_of_2_blksize;
	unsigned int		pwrreg_powerup;
	bool			signal_direction;
	bool			pwrreg_ctrl_power;
};

static struct variant_data variant_arm = {
	.fifosize		= 16 * 4,
	.fifohalfsize		= 8 * 4,
	.datalength_bits	= 16,
	.pwrreg_powerup		= MCI_PWR_UP,
	.pwrreg_ctrl_power	= true,
};

static struct variant_data variant_arm_extended_fifo = {
	.fifosize		= 128 * 4,
	.fifohalfsize		= 64 * 4,
	.datalength_bits	= 16,
	.pwrreg_powerup		= MCI_PWR_UP,
	.pwrreg_ctrl_power	= true,
};

static struct variant_data variant_u300 = {
	.fifosize		= 16 * 4,
	.fifohalfsize		= 8 * 4,
	.clkreg_enable		= MCI_ST_U300_HWFCEN,
	.datalength_bits	= 16,
	.sdio			= true,
	.pwrreg_powerup		= MCI_PWR_ON,
	.signal_direction	= true,
};

static struct variant_data variant_ux500 = {
	.fifosize		= 30 * 4,
	.fifohalfsize		= 8 * 4,
	.clkreg			= MCI_CLK_ENABLE,
	.clkreg_enable		= MCI_ST_UX500_HWFCEN,
	.dma_sdio_req_ctrl	= MCI_ST_DPSM_DMAREQCTL,
	.datalength_bits	= 24,
	.sdio			= true,
	.st_clkdiv		= true,
	.pwrreg_powerup		= MCI_PWR_ON,
	.signal_direction	= true,
};

static struct variant_data variant_ux500v2 = {
	.fifosize		= 30 * 4,
	.fifohalfsize		= 8 * 4,
	.clkreg			= MCI_CLK_ENABLE,
	.clkreg_enable		= MCI_ST_UX500_HWFCEN,
	.dma_sdio_req_ctrl	= MCI_ST_DPSM_DMAREQCTL,
	.datalength_bits	= 24,
	.sdio			= true,
	.st_clkdiv		= true,
	.blksz_datactrl16	= true,
	.non_power_of_2_blksize	= true,
	.pwrreg_powerup		= MCI_PWR_ON,
	.signal_direction	= true,
};

static char *mmc_type_str(unsigned int slot_type)
{
	switch (slot_type) {
	case MMC_TYPE_MMC:	return "MMC";
	case MMC_TYPE_SD:	return "SD";
	case MMC_TYPE_SDIO:	return "SDIO";
	default:		return "Unknown type";
	}
}
static int is_wifi_slot(struct mmci_platform_data *plat)
{
	if (plat->slot_type && *plat->slot_type == MMC_TYPE_SDIO_WIFI)
		return 1;

	return 0;
}

static int is_sd_platform(struct mmci_platform_data *plat)
{
	if (plat->slot_type && *plat->slot_type == MMC_TYPE_SD)
		return 1;

	return 0;
}
static int is_mmc_platform(struct mmci_platform_data *plat)
{
	if (plat->slot_type && *plat->slot_type == MMC_TYPE_MMC)
		return 1;

	return 0;
}

static int is_cbp_slot(struct mmci_platform_data *plat)
{
	if (plat->slot_type && *plat->slot_type == MMC_TYPE_SDIO_CBP)
		return 1;

	return 0;
}

static int is_sp_slot(struct mmci_platform_data *plat)
{
	if (plat->slot_type && *plat->slot_type == MMC_TYPE_SDIO_SP)
		return 1;

	return 0;
}

static int mmci_dump_state(struct mmci_host *host)
{
	u32 pwr, clk, arg, cmd, rspcmd, r0, r1, r2, r3;
	u32 dtimer, dlength, dctrl, dcnt;
	u32 sta, clear, mask0, mask1, fifocnt;

	pwr = readl(host->base + MMCIPOWER);
	clk = readl(host->base + MMCICLOCK);
	arg = readl(host->base + MMCIARGUMENT);
	cmd = readl(host->base + MMCICOMMAND);
	rspcmd = readl(host->base + MMCIRESPCMD);
	r0 = readl(host->base + MMCIRESPONSE0);
	r1 = readl(host->base + MMCIRESPONSE1);
	r2 = readl(host->base + MMCIRESPONSE2);
	r3 = readl(host->base + MMCIRESPONSE3);
	dtimer = readl(host->base + MMCIDATATIMER);
	dlength = readl(host->base + MMCIDATALENGTH);
	dctrl = readl(host->base + MMCIDATACTRL);
	dcnt = readl(host->base + MMCIDATACNT);
	sta = readl(host->base + MMCISTATUS);
	clear = readl(host->base + MMCICLEAR);
	mask0 = readl(host->base + MMCIMASK0);
	mask1 = readl(host->base + MMCIMASK1);
	fifocnt = readl(host->base + MMCIFIFOCNT);

	printk(KERN_INFO "================mmci regs dump===================\n");
	printk(KERN_INFO "mmci_power = 0x%x\n", pwr);
	printk(KERN_INFO "mmci_clock = 0x%x\n", clk);
	printk(KERN_INFO "mmci_arg = 0x%x\n", arg);
	printk(KERN_INFO "mmci_cmd = 0x%x\n", cmd);
	printk(KERN_INFO "mmci_respcmd = 0x%x\n", rspcmd);
	printk(KERN_INFO "mmci_resp0 = 0x%x\n", r0);
	printk(KERN_INFO "mmci_resp1 = 0x%x\n", r1);
	printk(KERN_INFO "mmci_resp2 = 0x%x\n", r2);
	printk(KERN_INFO "mmci_resp = 0x%x\n", r3);
	printk(KERN_INFO "mmci_datatime = 0x%x\n", dtimer);
	printk(KERN_INFO "mmci_datalen = 0x%x\n", dlength);
	printk(KERN_INFO "mmci_datactrl = 0x%x\n", dctrl);
	printk(KERN_INFO "mmci_datacnt = 0x%x\n", dcnt);
	printk(KERN_INFO "mmci_status = 0x%x\n", sta);
	printk(KERN_INFO "mmci_iclear = 0x%x\n", clear);
	printk(KERN_INFO "mmci_imask0 = 0x%x\n", mask0);
	printk(KERN_INFO "mmci_imask1 = 0x%x\n", mask1);
	printk(KERN_INFO "mmci_fifocnt = 0x%x\n", fifocnt);
	printk(KERN_INFO "================================================\n");

	return 0;
}

static int mmci_validate_data(struct mmci_host *host,
							struct mmc_data *data)
{
	if (!data)
		return 0;

	if (!host->variant->non_power_of_2_blksize &&
		!is_power_of_2(data->blksz)) {
		dev_err(mmc_dev(host->mmc),
			"unsupported block size (%d bytes)\n", data->blksz);
		return -EINVAL;
	}

	if (data->sg->offset & 3) {
		dev_err(mmc_dev(host->mmc),
			"unsupported alginment (0x%x)\n", data->sg->offset);
		return -EINVAL;
	}

	return 0;
}

static void mmci_write_clkreg(struct mmci_host *host, u32 clk)
{
	if (host->clk_reg != clk) {
		host->clk_reg = clk;
		writel(clk, host->base + MMCICLOCK);
	}
}

static void mmci_write_pwrreg(struct mmci_host *host, u32 pwr)
{
	if (host->pwr_reg != pwr) {
		host->pwr_reg = pwr;
		writel(pwr, host->base + MMCIPOWER);
	}
}

static void mmci_set_clkreg(struct mmci_host *host, unsigned int desired)
{
	struct variant_data *variant = host->variant;
	u32 clk = variant->clkreg;

	if (desired) {
		if (desired >= host->mclk) {
			clk = MCI_CLK_BYPASS;
			if (variant->st_clkdiv)
				clk |= MCI_ST_UX500_NEG_EDGE;
			host->cclk = host->mclk;
		} else if (variant->st_clkdiv) {
			clk = DIV_ROUND_UP(host->mclk, desired) - 2;
			if (clk >= 256)
				clk = 255;
			host->cclk = host->mclk / (clk + 2);
		} else {
			clk = host->mclk / (2 * desired) - 1;
			if (clk >= 256)
				clk = 255;
			host->cclk = host->mclk / (2 * (clk + 1));
		}

		clk |= variant->clkreg_enable;
		clk |= MCI_CLK_ENABLE;
		
		
	}

	if (host->mmc->ios.bus_width == MMC_BUS_WIDTH_4)
		clk |= MCI_4BIT_BUS;
	if (host->mmc->ios.bus_width == MMC_BUS_WIDTH_8)
		clk |= MCI_ST_8BIT_BUS;

	if (host->mmc->ios.timing == MMC_TIMING_UHS_DDR50)
		clk |= MCI_ST_UX500_NEG_EDGE;

	mmci_write_clkreg(host, clk);
}

static void
mmci_request_end(struct mmci_host *host, struct mmc_request *mrq)
{
	writel(0, host->base + MMCICOMMAND);

	if (is_cbp_slot(host->plat) || is_sp_slot(host->plat) ||
	    is_sd_platform(host->plat) || is_wifi_slot(host->plat))
		del_timer(&host->req_tout_timer);

	BUG_ON(host->data);

	host->mrq = NULL;
	host->cmd = NULL;

	mmc_request_done(host->mmc, mrq);

	pm_runtime_mark_last_busy(mmc_dev(host->mmc));
	pm_runtime_put_autosuspend(mmc_dev(host->mmc));
}

static void mmci_set_mask1(struct mmci_host *host, unsigned int mask)
{
	void __iomem *base = host->base;

	if (host->singleirq) {
		unsigned int mask0 = readl(base + MMCIMASK0);

		mask0 &= ~MCI_IRQ1MASK;
		mask0 |= mask;

		writel(mask0, base + MMCIMASK0);
	}

	writel(mask, base + MMCIMASK1);
}

static void mmci_stop_data(struct mmci_host *host)
{
	struct mmci_platform_data *plat = host->plat;

	if (is_wifi_slot(plat) || is_cbp_slot(plat)) {
		
		host->datactrl_reg &= MCI_ST_DPSM_BUSYMODE;
		writel(host->datactrl_reg, host->base + MMCIDATACTRL);
	} else {
		writel(0, host->base + MMCIDATACTRL);
	}

	mmci_set_mask1(host, 0);
	host->data = NULL;
	host->datactrl_reg = 0;
}

static void mmci_init_sg(struct mmci_host *host, struct mmc_data *data)
{
	unsigned int flags = SG_MITER_ATOMIC;

	if (data->flags & MMC_DATA_READ)
		flags |= SG_MITER_TO_SG;
	else
		flags |= SG_MITER_FROM_SG;

	sg_miter_start(&host->sg_miter, data->sg, data->sg_len, flags);
}

#ifdef CONFIG_DMA_ENGINE
static void __devinit mmci_dma_setup(struct mmci_host *host)
{
	struct mmci_platform_data *plat = host->plat;
	const char *rxname, *txname;
	dma_cap_mask_t mask;

	if (!plat || !plat->dma_filter) {
		dev_info(mmc_dev(host->mmc), "no DMA platform data\n");
		return;
	}

	
	host->next_data.cookie = 1;

	
	dma_cap_zero(mask);
	dma_cap_set(DMA_SLAVE, mask);

	if (plat->dma_rx_param) {
		host->dma_rx_channel = dma_request_channel(mask,
								plat->dma_filter,
								plat->dma_rx_param);
		
		if (!host->dma_rx_channel)
			dev_err(mmc_dev(host->mmc), "no RX DMA channel\n");
	}

	if (plat->dma_tx_param) {
		host->dma_tx_channel = dma_request_channel(mask,
								plat->dma_filter,
								plat->dma_tx_param);
		if (!host->dma_tx_channel)
			dev_warn(mmc_dev(host->mmc), "no TX DMA channel\n");
	} else {
		host->dma_tx_channel = host->dma_rx_channel;
	}

	if (host->dma_rx_channel)
		rxname = dma_chan_name(host->dma_rx_channel);
	else
		rxname = "none";

	if (host->dma_tx_channel)
		txname = dma_chan_name(host->dma_tx_channel);
	else
		txname = "none";

	dev_info(mmc_dev(host->mmc), "DMA channels RX %s, TX %s\n",
		 rxname, txname);

	if (host->dma_tx_channel) {
		struct device *dev = host->dma_tx_channel->device->dev;
		unsigned int max_seg_size = dma_get_max_seg_size(dev);

		if (max_seg_size < host->mmc->max_seg_size)
			host->mmc->max_seg_size = max_seg_size;
	}
	if (host->dma_rx_channel) {
		struct device *dev = host->dma_rx_channel->device->dev;
		unsigned int max_seg_size = dma_get_max_seg_size(dev);

		if (max_seg_size < host->mmc->max_seg_size)
			host->mmc->max_seg_size = max_seg_size;
	}
}

static inline void mmci_dma_release(struct mmci_host *host)
{
	struct mmci_platform_data *plat = host->plat;

	if (host->dma_rx_channel)
		dma_release_channel(host->dma_rx_channel);
	if (host->dma_tx_channel && plat->dma_tx_param)
		dma_release_channel(host->dma_tx_channel);
	host->dma_rx_channel = host->dma_tx_channel = NULL;
}

static void mmci_dma_data_error(struct mmci_host *host, struct mmc_data *data)
{
	
	dev_err(mmc_dev(host->mmc),
	
	"error during DMA transfer!\n"
	"\tSDI_PWR=0x%8x,\tSDI_CLKCR=0x%8x,\tSDI_ARG=0x%8x\n"
	"\tSDI_CMD=0x%8x,\tSDI_RESPCMD=0x%8x,\tSDI_RESP0=0x%8x\n"
	"\tSDI_RESP1=0x%8x,\tSDI_RESP2=0x%8x,\tSDI_RESP3=0x%8x\n"
	"\tSDI_DTIMER=0x%8x,\tSDI_DLEN=0x%8x,\tSDI_DCTRL=0x%8x\n"
	"\tSDI_DCOUNT=0x%8x,\tSDI_STA=0x%8x,\tSDI_ICR=0x%8x\n"
	"\tSDI_MASK0=0x%8x,\tSDI_MASK1=0x%8x,\tSDI_FIFOCNT=0x%8x\n"
	"\tSDI_FIFO=0x%8x\n"
	"\tCard Spefic data\n"
	"\tTAAC=0x%x,\tNSAC =0x%x\n",
	readl(host->base+MMCIPOWER), readl(host->base+MMCICLOCK), readl(host->base+MMCIARGUMENT),
	readl(host->base+MMCICOMMAND), readl(host->base+MMCIRESPCMD), readl(host->base+MMCIRESPONSE0),
	readl(host->base+MMCIRESPONSE1), readl(host->base+MMCIRESPONSE2), readl(host->base+MMCIRESPONSE3),
	readl(host->base+MMCIDATATIMER), readl(host->base+MMCIDATALENGTH), readl(host->base+MMCIDATACTRL),
	readl(host->base+MMCIDATACNT), readl(host->base+MMCISTATUS), readl(host->base+MMCICLEAR),
	readl(host->base+MMCIMASK0), readl(host->base+MMCIMASK1), readl(host->base+MMCIFIFOCNT),
	readl(host->base+MMCIFIFO),
	host->mmc->card == NULL ? 0xFFFFFFFF : host->mmc->card->csd.tacc_ns,
	host->mmc->card == NULL ? 0xFFFFFFFF : host->mmc->card->csd.tacc_clks);

	if(host->dma_current)
		dmaengine_terminate_all(host->dma_current);
	else
		dev_err(mmc_dev(host->mmc), "host->dma_current is NULL\n");
	host->dma_current = NULL;
	host->dma_desc_current = NULL;
	if(data)
		data->host_cookie = 0;
}

static void mmci_dma_unmap(struct mmci_host *host, struct mmc_data *data)
{
	struct dma_chan *chan;
	enum dma_data_direction dir;

	if (data->flags & MMC_DATA_READ) {
		dir = DMA_FROM_DEVICE;
		chan = host->dma_rx_channel;
	} else {
		dir = DMA_TO_DEVICE;
		chan = host->dma_tx_channel;
	}

	dma_unmap_sg(chan->device->dev, data->sg, data->sg_len, dir);
}

static void mmci_dma_finalize(struct mmci_host *host, struct mmc_data *data)
{
	u32 status;
	int i;

	
	for (i = 0; ; i++) {
		status = readl(host->base + MMCISTATUS);
		if (!(status & MCI_RXDATAAVLBLMASK) || i >= 100)
			break;
		udelay(10);
	}

	if (status & MCI_RXDATAAVLBLMASK) {
		data->error = -EIO;
		mmci_dma_data_error(host, data);
	}

	if (!data->host_cookie)
		mmci_dma_unmap(host, data);

	if (status & MCI_RXDATAAVLBLMASK) {
		dev_err(mmc_dev(host->mmc), "buggy DMA detected. Taking evasive action.\n");
		mmci_dma_release(host);
	}

	host->dma_current = NULL;
	host->dma_desc_current = NULL;
}

static void mmci_req_tout_timer_hdlr(unsigned long data)
{
	struct mmci_host *host;
	unsigned long flags;
	struct mmc_request *mrq;

	host = (struct mmci_host *)data;
	mrq = host->mrq;

	printk(KERN_INFO "%s: %s %d!!\n", mmc_hostname(host->mmc),
			__func__, __LINE__);

	spin_lock_irqsave(&host->lock, flags);

	if (mrq && mrq->cmd) {
		pr_info("%s: CMD%u: Request timeout\n",
				mmc_hostname(host->mmc), mrq->cmd->opcode);

		mmci_dump_state(host);

		if (!mrq->cmd->error)
			mrq->cmd->error = -ETIMEDOUT;

		
		if (dma_inprogress(host)) {
			mmci_dma_data_error(host, host->mrq->data);
			mmci_dma_unmap(host, host->mrq->data);
		}

		if (host->data) {
			if (mrq->data && !mrq->data->error)
				mrq->data->error = -ETIMEDOUT;
			mmci_stop_data(host);
		}

		mmci_request_end(host, host->mrq);
	}

	spin_unlock_irqrestore(&host->lock, flags);
}

static int __mmci_dma_prep_data(struct mmci_host *host, struct mmc_data *data,
				struct dma_chan **dma_chan,
				struct dma_async_tx_descriptor **dma_desc)
{
	struct variant_data *variant = host->variant;
	struct dma_slave_config conf = {
		.src_addr = host->phybase + MMCIFIFO,
		.dst_addr = host->phybase + MMCIFIFO,
		.src_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES,
		.dst_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES,
		.src_maxburst = variant->fifohalfsize >> 2, 
		.dst_maxburst = variant->fifohalfsize >> 2, 
	};
	struct dma_chan *chan;
	struct dma_device *device;
	struct dma_async_tx_descriptor *desc;
	int nr_sg;

	if (data->flags & MMC_DATA_READ) {
		conf.direction = DMA_FROM_DEVICE;
		chan = host->dma_rx_channel;
	} else {
		conf.direction = DMA_TO_DEVICE;
		chan = host->dma_tx_channel;
	}

	
	if (!chan)
		return -EINVAL;

	if (data->blksz * data->blocks <= variant->fifosize ||
		(data->blksz * data->blocks) & 3)
		return -EINVAL;

	device = chan->device;
	nr_sg = dma_map_sg(device->dev, data->sg, data->sg_len, conf.direction);
	if (nr_sg == 0)
		return -EINVAL;

	dmaengine_slave_config(chan, &conf);
	desc = device->device_prep_slave_sg(chan, data->sg, nr_sg,
						conf.direction, DMA_CTRL_ACK);
	if (!desc)
		goto unmap_exit;

	*dma_chan = chan;
	*dma_desc = desc;

	return 0;

 unmap_exit:
	dma_unmap_sg(device->dev, data->sg, data->sg_len, conf.direction);
	return -ENOMEM;
}

static int inline mmci_dma_prep_data(struct mmci_host *host,
									struct mmc_data *data)
{
	
	if (host->dma_current && host->dma_desc_current)
		return 0;

	
	return __mmci_dma_prep_data(host, data, &host->dma_current,
					&host->dma_desc_current);
}

static inline int mmci_dma_prep_next(struct mmci_host *host,
					struct mmc_data *data)
{
	struct mmci_host_next *nd = &host->next_data;
	return __mmci_dma_prep_data(host, data, &nd->dma_chan, &nd->dma_desc);
}

static int mmci_dma_start_data(struct mmci_host *host)
{
	int ret;
	struct mmc_data *data = host->data;
	struct variant_data *variant = host->variant;

	ret = mmci_dma_prep_data(host, host->data);
	if (ret)
		return ret;

	
	dev_vdbg(mmc_dev(host->mmc),
		 "Submit MMCI DMA job, sglen %d blksz %04x blks %04x flags %08x\n",
		 data->sg_len, data->blksz, data->blocks, data->flags);
	dmaengine_submit(host->dma_desc_current);
	dma_async_issue_pending(host->dma_current);

	host->datactrl_reg |= MCI_DPSM_DMAENABLE;

	
	if (variant->sdio && host->mmc->card && mmc_card_sdio(host->mmc->card)
		&& (data->flags & MMC_DATA_WRITE))
		host->datactrl_reg |= variant->dma_sdio_req_ctrl;

	
	writel(host->datactrl_reg, host->base + MMCIDATACTRL);

	writel(readl(host->base + MMCIMASK0) | MCI_DATAENDMASK,
			host->base + MMCIMASK0);
	return 0;
}

static void mmci_get_next_data(struct mmci_host *host, struct mmc_data *data)
{
	struct mmci_host_next *next = &host->next_data;

	WARN_ON(data->host_cookie && data->host_cookie != next->cookie);
	WARN_ON(!data->host_cookie && (next->dma_desc || next->dma_chan));

	host->dma_desc_current = next->dma_desc;
	host->dma_current = next->dma_chan;
	next->dma_desc = NULL;
	next->dma_chan = NULL;
}

static void mmci_pre_request(struct mmc_host *mmc, struct mmc_request *mrq,
				bool is_first_req)
{
	struct mmci_host *host = mmc_priv(mmc);
	struct mmc_data *data = mrq->data;
	struct mmci_host_next *nd = &host->next_data;

	if (!data)
		return;

	BUG_ON(data->host_cookie);

	if (mmci_validate_data(host, data))
		return;

	if (!is_first_req && !mmci_dma_prep_next(host, data))
		data->host_cookie = ++nd->cookie < 0 ? 1 : nd->cookie;
}

static void mmci_post_request(struct mmc_host *mmc, struct mmc_request *mrq,
					int err)
{
	struct mmci_host *host = mmc_priv(mmc);
	struct mmc_data *data = mrq->data;

	if (!data || !data->host_cookie)
		return;

	mmci_dma_unmap(host, data);

	if (err) {
		struct mmci_host_next *next = &host->next_data;
		struct dma_chan *chan;
		if (data->flags & MMC_DATA_READ)
			chan = host->dma_rx_channel;
		else
			chan = host->dma_tx_channel;
		dmaengine_terminate_all(chan);

		next->dma_desc = NULL;
		next->dma_chan = NULL;
	}
}

#else
static void mmci_get_next_data(struct mmci_host *host, struct mmc_data *data)
{
}
static inline void mmci_dma_setup(struct mmci_host *host)
{
}

static inline void mmci_dma_release(struct mmci_host *host)
{
}

static inline void mmci_dma_unmap(struct mmci_host *host, struct mmc_data *data)
{
}

static inline void mmci_dma_finalize(struct mmci_host *host, struct mmc_data *data)
{
}

static inline void mmci_dma_data_error(struct mmci_host *host, struct mmc_data *data)
{
}

static inline int mmci_dma_start_data(struct mmci_host *host)
{
	return -ENOSYS;
}

static inline int mmci_dma_prep_data(struct mmci_host *host, struct mmc_data *data)
{
	return -ENOSYS;
}

#define mmci_pre_request NULL
#define mmci_post_request NULL

#endif

static void mmci_check_busy(struct mmci_host *host)
{
	struct mmci_platform_data *plat = host->plat;

	if (is_wifi_slot(plat) || is_cbp_slot(plat)) {
		
		if (host->variant->sdio && host->mmc->card &&
				mmc_card_sdio(host->mmc->card)) {
			int count = 0;
			while (readl(host->base + MMCISTATUS) & MCI_ST_CARDBUSY) {
				udelay(10);
				if (++count > 50000) {
					dev_err(mmc_dev(host->mmc),
							"Time out 500msec.!!!!\n");
					break;
				}
			}
		}
	}
}

static void mmci_setup_datactrl(struct mmci_host *host, struct mmc_data *data)
{
	struct mmci_platform_data *plat = host->plat;  
	struct variant_data *variant = host->variant;
	unsigned int datactrl, timeout;
	unsigned long long clks;
	void __iomem *base;
	int blksz_bits;

	dev_dbg(mmc_dev(host->mmc), "blksz %04x blks %04x flags %08x\n",
		data->blksz, data->blocks, data->flags);

	mmci_check_busy(host); 

	host->data = data;
	host->size = data->blksz * data->blocks;
	data->bytes_xfered = 0;

	clks = (unsigned long long)data->timeout_ns * host->cclk;
	do_div(clks, 1000000000UL);

	timeout = data->timeout_clks + (unsigned int)clks;

	base = host->base;
	writel(timeout, base + MMCIDATATIMER);
	writel(host->size, base + MMCIDATALENGTH);

	blksz_bits = ffs(data->blksz) - 1;

	if (variant->blksz_datactrl16)
		datactrl = MCI_DPSM_ENABLE | (data->blksz << 16);
	else
		datactrl = MCI_DPSM_ENABLE | blksz_bits << 4;

	if (data->flags & MMC_DATA_READ)
		datactrl |= MCI_DPSM_DIRECTION;

	
	if (variant->sdio && host->mmc->card)
		if (mmc_card_sdio(host->mmc->card)) {

			u32 clk;
			if ((host->size < 8) && (data->flags & MMC_DATA_WRITE))
				clk = host->clk_reg & ~variant->clkreg_enable;
			else
				clk = host->clk_reg | variant->clkreg_enable;

			mmci_write_clkreg(host, clk);

			if (is_wifi_slot(plat) || is_cbp_slot(plat)) {
				datactrl |= MCI_ST_DPSM_SDIOEN | MCI_ST_DPSM_BUSYMODE;
			} else {
				datactrl |= MCI_ST_DPSM_SDIOEN;
			}
		}

	if (host->mmc->ios.timing == MMC_TIMING_UHS_DDR50)
		datactrl |= MCI_ST_DPSM_DDRMODE;

	host->datactrl_reg = datactrl;
	writel(datactrl, base + MMCIDATACTRL);
}

static void mmci_start_data(struct mmci_host *host, struct mmc_data *data)
{
	unsigned int irqmask;
	struct variant_data *variant = host->variant;
	void __iomem *base = host->base;

	mmci_check_busy(host); 

	if (!mmci_dma_start_data(host))
		return;

	
	mmci_init_sg(host, data);

	if (data->flags & MMC_DATA_READ) {
		irqmask = MCI_RXFIFOHALFFULLMASK;

		if (host->size < variant->fifohalfsize)
			irqmask |= MCI_RXDATAAVLBLMASK;
	} else {
		irqmask = MCI_TXFIFOHALFEMPTYMASK;
	}

	writel(readl(base + MMCIMASK0) & ~MCI_DATAENDMASK, base + MMCIMASK0);
	mmci_set_mask1(host, irqmask);
}

static void
mmci_start_command(struct mmci_host *host, struct mmc_command *cmd, u32 c)
{
	void __iomem *base = host->base;

	dev_dbg(mmc_dev(host->mmc), "op %02x arg %08x flags %08x\n",
			cmd->opcode, cmd->arg, cmd->flags);

	mmci_check_busy(host); 

	if (readl(base + MMCICOMMAND) & MCI_CPSM_ENABLE) {
		writel(0, base + MMCICOMMAND);
		udelay(1);
	}

	c |= cmd->opcode | MCI_CPSM_ENABLE;
	if (cmd->flags & MMC_RSP_PRESENT) {
		if (cmd->flags & MMC_RSP_136)
			c |= MCI_CPSM_LONGRSP;
		c |= MCI_CPSM_RESPONSE;
	}
	if (0)
		c |= MCI_CPSM_INTERRUPT;
#if 1
	host->cclk_desired = host->cclk;
	if (host->plat->levelshifter && (host->cclk_desired > 25000000))
		mmci_set_clkreg(host, 25000000);
#endif
	host->cmd = cmd;

	writel(cmd->arg, base + MMCIARGUMENT);
	writel(c, base + MMCICOMMAND);
}

static void mmci_req_tout_timer_hdlr_sd(unsigned long data)
{
	struct mmci_host *host;
	unsigned long flags;
	struct mmc_request *mrq;
	struct mmc_data *mdata = NULL;
	struct irq_desc *desc = NULL;
	u32 status;

	host = (struct mmci_host *)data;
	desc = irq_to_desc(host->irq_num);
	mrq = host->mrq;
	mdata = host->data;

	pr_info("%s: %s\n", mmc_hostname(host->mmc), __func__);
	pr_info("irq %d, desc: %p, depth: %x, count: %d, unhandled: %d\n",
	                       host->irq_num, desc, desc->depth, desc->irq_count, desc->irqs_unhandled);

	spin_lock_irqsave(&host->lock, flags);

       status = readl(host->base + MMCISTATUS);
       status &= readl(host->base + MMCIMASK0);
       writel(status, host->base + MMCICLEAR);

	if (mrq && mrq->cmd) {
	       pr_info("%s: CMD%u: Request timeout\n",
	                       mmc_hostname(host->mmc), mrq->cmd->opcode);

	       mmci_dump_state(host);

	       if (!mrq->cmd->error)
	               mrq->cmd->error = -ETIMEDOUT;

	       
	       if (dma_inprogress(host)) {
	               mmci_dma_data_error(host, host->mrq->data);
	               mmci_dma_unmap(host, host->mrq->data);
	       }

	       if (host->data) {
	               if (mrq->data && !mrq->data->error)
	                       mrq->data->error = -ETIMEDOUT;
	               mmci_stop_data(host);
	       }

	       if(mdata && mdata->stop)
	               mmci_start_command(host, mdata->stop, 0);
	       else
	               mmci_request_end(host, host->mrq);
	}

	spin_unlock_irqrestore(&host->lock, flags);
}

static void
mmci_data_irq(struct mmci_host *host, struct mmc_data *data,
				unsigned int status)
{
#if 1
	if (host->plat->levelshifter && (host->cclk_desired > host->cclk))
		mmci_set_clkreg(host, host->cclk_desired);
#endif
	
	if (status & (MCI_DATACRCFAIL|MCI_DATATIMEOUT|MCI_STARTBITERR|
			MCI_TXUNDERRUN|MCI_RXOVERRUN)) {
		u32 remain, success;

		
		if (dma_inprogress(host)) {
			
			dev_err(mmc_dev(host->mmc),"dma data error status 0x%x, transfered data %d\n",
					status, data->bytes_xfered);
			mmci_dma_data_error(host, data);
			mmci_dma_unmap(host, data);
		}

		remain = readl(host->base + MMCIDATACNT);
		success = data->blksz * data->blocks - remain;

		dev_err(mmc_dev(host->mmc), "MCI ERROR IRQ, status 0x%08x at 0x%08x\n",
			status, success);
		if (status & MCI_DATACRCFAIL) {
			
			success -= 1;
			data->error = -EILSEQ;
			printk("%s: Data Crc Fail.\n", mmc_hostname(host->mmc));
		} else if (status & MCI_DATATIMEOUT) {
			data->error = -ETIMEDOUT;
			printk("%s: Data Time Out.\n", mmc_hostname(host->mmc));
		} else if (status & MCI_STARTBITERR) {
			data->error = -ECOMM;
		} else if (status & MCI_TXUNDERRUN) {
			data->error = -EIO;
		} else if (status & MCI_RXOVERRUN) {
			if (success > host->variant->fifosize)
				success -= host->variant->fifosize;
			else
				success = 0;
			data->error = -EIO;
		}
		data->bytes_xfered = round_down(success, data->blksz);
	}

	if (status & MCI_DATABLOCKEND)
		dev_err(mmc_dev(host->mmc), "stray MCI_DATABLOCKEND interrupt\n");

	if (status & MCI_DATAEND || data->error) {
		if (dma_inprogress(host))
			mmci_dma_finalize(host, data);
		mmci_stop_data(host);

		if (!data->error)
			
			data->bytes_xfered = data->blksz * data->blocks;

		if (!data->stop || host->mrq->sbc) {
			mmci_request_end(host, data->mrq);
		} else {
			mmci_start_command(host, data->stop, 0);
		}
	}
}

static void
mmci_cmd_irq(struct mmci_host *host, struct mmc_command *cmd,
				unsigned int status)
{
	void __iomem *base = host->base;
	bool sbc = (cmd == host->mrq->sbc);

	host->cmd = NULL;

	if (status & MCI_CMDTIMEOUT) {
		cmd->error = -ETIMEDOUT;
		printk("%s: CMD%u Timeout.\n", mmc_hostname(host->mmc), cmd->opcode);
	} else if (status & MCI_CMDCRCFAIL && cmd->flags & MMC_RSP_CRC) {
		cmd->error = -EILSEQ;
		printk("%s: CMD%u CRC Fail.\n", mmc_hostname(host->mmc), cmd->opcode);
	} else {
		cmd->resp[0] = readl(base + MMCIRESPONSE0);
		cmd->resp[1] = readl(base + MMCIRESPONSE1);
		cmd->resp[2] = readl(base + MMCIRESPONSE2);
		cmd->resp[3] = readl(base + MMCIRESPONSE3);
	}
#if 1
	if (host->plat->levelshifter && (host->cclk_desired > host->cclk))
		mmci_set_clkreg(host, host->cclk_desired);
#endif
	if ((!sbc && !cmd->data) || cmd->error) {
		
		if (dma_inprogress(host)) {
			mmci_dma_data_error(host, host->mrq->data);
			mmci_dma_unmap(host, host->mrq->data);
		}
		if (host->data)
			mmci_stop_data(host);
		mmci_request_end(host, host->mrq);
	} else if (sbc) {
		mmci_start_command(host, host->mrq->cmd, 0);
	} else if (!(cmd->data->flags & MMC_DATA_READ)) {
		mmci_setup_datactrl(host, cmd->data);
		mmci_start_data(host, cmd->data);
	}
}

static int mmci_pio_read(struct mmci_host *host, char *buffer, unsigned int remain)
{
	void __iomem *base = host->base;
	char *ptr = buffer;
	u32 status;
	int host_remain = host->size;

	do {
		int count = host_remain - (readl(base + MMCIFIFOCNT) << 2);

		if (count > remain)
			count = remain;

		if (count <= 0)
			break;

		if (unlikely(count & 0x3)) {
			if (count < 4) {
				unsigned char buf[4];
				readsl(base + MMCIFIFO, buf, 1);
				memcpy(ptr, buf, count);
			} else {
				readsl(base + MMCIFIFO, ptr, count >> 2);
				count &= ~0x3;
			}
		} else {
			readsl(base + MMCIFIFO, ptr, count >> 2);
		}

		ptr += count;
		remain -= count;
		host_remain -= count;

		if (remain == 0)
			break;

		status = readl(base + MMCISTATUS);
	} while (status & MCI_RXDATAAVLBL);

	return ptr - buffer;
}

static int mmci_pio_write(struct mmci_host *host, char *buffer, unsigned int remain, u32 status)
{
	struct variant_data *variant = host->variant;
	void __iomem *base = host->base;
	char *ptr = buffer;

	do {
		unsigned int count, maxcnt;

		maxcnt = status & MCI_TXFIFOEMPTY ?
			 variant->fifosize : variant->fifohalfsize;
		count = min(remain, maxcnt);

		writesl(base + MMCIFIFO, ptr, (count + 3) >> 2);

		ptr += count;
		remain -= count;

		if (remain == 0)
			break;

		status = readl(base + MMCISTATUS);
	} while (status & MCI_TXFIFOHALFEMPTY);

	return ptr - buffer;
}

static irqreturn_t mmci_pio_irq(int irq, void *dev_id)
{
	struct mmci_host *host = dev_id;
	struct sg_mapping_iter *sg_miter = &host->sg_miter;
	struct variant_data *variant = host->variant;
	void __iomem *base = host->base;
	unsigned long flags;
	u32 status;

	status = readl(base + MMCISTATUS);

	dev_dbg(mmc_dev(host->mmc), "irq1 (pio) %08x\n", status);

	local_irq_save(flags);

	do {
		unsigned int remain, len;
		char *buffer;

		if (!(status & (MCI_TXFIFOHALFEMPTY|MCI_RXDATAAVLBL)))
			break;

		if (!sg_miter_next(sg_miter))
			break;

		buffer = sg_miter->addr;
		remain = sg_miter->length;

		len = 0;
		if (status & MCI_RXACTIVE)
			len = mmci_pio_read(host, buffer, remain);
		if (status & MCI_TXACTIVE)
			len = mmci_pio_write(host, buffer, remain, status);

		sg_miter->consumed = len;

		host->size -= len;
		remain -= len;

		if (remain)
			break;

		status = readl(base + MMCISTATUS);
	} while (1);

	sg_miter_stop(sg_miter);

	local_irq_restore(flags);

	if (status & MCI_RXACTIVE && host->size < variant->fifohalfsize)
		mmci_set_mask1(host, MCI_RXDATAAVLBLMASK);

	if (host->size == 0) {
		mmci_set_mask1(host, 0);
		writel(readl(base + MMCIMASK0) | MCI_DATAENDMASK, base + MMCIMASK0);
	}

	return IRQ_HANDLED;
}

static irqreturn_t sdio_irq(int irq, void *dev_id)
{
	struct mmc_host *host = dev_id;

	
	if (!gpio_get_value(SDIOIT_PIN))
		mmc_signal_sdio_irq(host);

	return IRQ_HANDLED;
}

static irqreturn_t mmci_irq(int irq, void *dev_id)
{
	struct mmci_host *host = dev_id;
	u32 status;
	int ret = 0;

	spin_lock(&host->lock);

	do {
		struct mmc_command *cmd;
		struct mmc_data *data;

		status = readl(host->base + MMCISTATUS);

		if (host->singleirq) {
			if (status & readl(host->base + MMCIMASK1))
				mmci_pio_irq(irq, dev_id);

			status &= ~MCI_IRQ1MASK;
		}

		dev_dbg(mmc_dev(host->mmc), "irq0 (data+cmd) %08x\n", status);

		status &= readl(host->base + MMCIMASK0);
		writel(status, host->base + MMCICLEAR);

		data = host->data;
		if (status & (MCI_DATACRCFAIL|MCI_DATATIMEOUT|MCI_STARTBITERR|
				MCI_TXUNDERRUN|MCI_RXOVERRUN|MCI_DATAEND|
				MCI_DATABLOCKEND) && data)
			mmci_data_irq(host, data, status);

		cmd = host->cmd;
		if (status & (MCI_CMDCRCFAIL|MCI_CMDTIMEOUT|MCI_CMDSENT|MCI_CMDRESPEND) && cmd)
			mmci_cmd_irq(host, cmd, status);

		ret = 1;
	} while (status);

	spin_unlock(&host->lock);

	return IRQ_RETVAL(ret);
}

static void mmci_request(struct mmc_host *mmc, struct mmc_request *mrq)
{
	struct mmci_host *host = mmc_priv(mmc);
	unsigned long flags;
	bool dmaprep_after_cmd = false;

	WARN_ON(host->mrq != NULL);

	if (is_cbp_slot(host->plat) || is_sp_slot(host->plat) || is_wifi_slot(host->plat))
		mod_timer(&host->req_tout_timer,
			(jiffies + msecs_to_jiffies(7000)));
	else if(is_sd_platform(host->plat))
		mod_timer(&host->req_tout_timer, (jiffies + msecs_to_jiffies(10000)));

	mrq->cmd->error = mmci_validate_data(host, mrq->data);
	if (mrq->cmd->error) {
		mmc_request_done(mmc, mrq);
		return;
	}

	pm_runtime_get_sync(mmc_dev(mmc));

	spin_lock_irqsave(&host->lock, flags);

	host->mrq = mrq;

	if (mrq->data) {
		dmaprep_after_cmd =
			(host->variant->clkreg_enable &&
			 (mrq->data->flags & MMC_DATA_READ)) ||
			!(mrq->data->flags & MMC_DATA_READ);
		mmci_get_next_data(host, mrq->data);
		if (mrq->data->flags & MMC_DATA_READ) {
			mmci_setup_datactrl(host, mrq->data);
			if (!dmaprep_after_cmd)
				mmci_start_data(host, mrq->data);
		}
	}

	if (mrq->sbc)
		mmci_start_command(host, mrq->sbc, 0);
	else
		mmci_start_command(host, mrq->cmd, 0);

	if (mrq->data && dmaprep_after_cmd) {
		mmci_dma_prep_data(host, mrq->data);

		if (mrq->data->flags & MMC_DATA_READ)
			mmci_start_data(host, mrq->data);
	}

	spin_unlock_irqrestore(&host->lock, flags);
}

static void mmci_set_ios(struct mmc_host *mmc, struct mmc_ios *ios)
{
	struct mmci_host *host = mmc_priv(mmc);
	struct variant_data *variant = host->variant;
	u32 pwr = 0;
	unsigned long flags;
	int ret;

	pm_runtime_get_sync(mmc_dev(mmc));

	if (host->plat->ios_handler &&
		host->plat->ios_handler(mmc_dev(mmc), ios, RPM_ACTIVE))
			dev_err(mmc_dev(mmc), "platform ios_handler failed\n");

	switch (ios->power_mode) {
	case MMC_POWER_OFF:
		
		dev_info(mmc_dev(host->mmc),"MMC_POWER_OFF\n");
		if (host->vcc)
			ret = mmc_regulator_set_ocr(mmc, host->vcc, 0);
		break;
	case MMC_POWER_UP:
		
		dev_info(mmc_dev(host->mmc),"MMC_POWER_UP\n");
		if (host->vcc) {
			ret = mmc_regulator_set_ocr(mmc, host->vcc, ios->vdd);
			if (ret) {
				dev_err(mmc_dev(mmc), "unable to set OCR\n");
				goto out;
			}
		}
		pwr |= variant->pwrreg_powerup;

		break;
	case MMC_POWER_ON:
		pwr |= MCI_PWR_ON;
		break;
	}

	if (variant->signal_direction && ios->power_mode != MMC_POWER_OFF) {
		pwr |= host->plat->sigdir;

		if (ios->bus_width == MMC_BUS_WIDTH_4)
			pwr &= ~MCI_ST_DATA74DIREN;
		else if (ios->bus_width == MMC_BUS_WIDTH_1)
			pwr &= (~MCI_ST_DATA74DIREN &
				~MCI_ST_DATA31DIREN &
				~MCI_ST_DATA2DIREN);
	}

	if (ios->bus_mode == MMC_BUSMODE_OPENDRAIN) {
		if (host->hw_designer != AMBA_VENDOR_ST)
			pwr |= MCI_ROD;
		else {
			pwr |= MCI_OD;
		}
	}

	spin_lock_irqsave(&host->lock, flags);

	mmci_set_clkreg(host, ios->clock);
	mmci_write_pwrreg(host, pwr);

	spin_unlock_irqrestore(&host->lock, flags);

 out:
	pm_runtime_mark_last_busy(mmc_dev(mmc));
	pm_runtime_put_autosuspend(mmc_dev(mmc));
}

static int mmci_get_ro(struct mmc_host *mmc)
{
	struct mmci_host *host = mmc_priv(mmc);

	if (host->gpio_wp == -ENOSYS)
		return -ENOSYS;

	return gpio_get_value_cansleep(host->gpio_wp);
}

static int mmci_get_cd(struct mmc_host *mmc)
{
	struct mmci_host *host = mmc_priv(mmc);
	struct mmci_platform_data *plat = host->plat;
	unsigned int status;

	if (host->gpio_cd == -ENOSYS) {
		if (!plat->status)
			return 1; 

		status = plat->status(mmc_dev(host->mmc));
	} else
		status = !!gpio_get_value_cansleep(host->gpio_cd)
			^ plat->cd_invert;

	return status;
}

static int mmci_sig_volt_switch(struct mmc_host *mmc, struct mmc_ios *ios)
{
	struct mmci_host *host = mmc_priv(mmc);
	int ret = 0;

	if (host->plat->ios_handler) {
		pm_runtime_get_sync(mmc_dev(mmc));
		ret = host->plat->ios_handler(mmc_dev(mmc), ios, RPM_ACTIVE);
		pm_runtime_mark_last_busy(mmc_dev(mmc));
		pm_runtime_put_autosuspend(mmc_dev(mmc));
	}

	return ret;
}
void mmci_debounce_timerFunc(unsigned long data)
{
	struct mmci_host *host = (struct mmci_host *)data;
	unsigned int status;

	status = mmci_get_cd(host->mmc);
	host->eject = !status;
	if (status ^ host->oldstat) {
		pr_info("%s: Slot status change detected (%d -> %d)\n",
			mmc_hostname(host->mmc), host->oldstat, status);
		mmc_detect_change(host->mmc, 0);
	}

	host->mmc->eject = !status;
	host->oldstat = status;
}

static irqreturn_t mmci_cd_irq(int irq, void *dev_id)
{
	struct mmci_host *host = dev_id;
	dev_info(mmc_dev(host->mmc), "Card detect interrupt\n");
	
	mod_timer(&host->timer, jiffies+msecs_to_jiffies(300));

	return IRQ_HANDLED;
}

static void mmci_status_notify_cb(int card_present, void *dev_id)
{
	struct mmci_host *host = dev_id;
	unsigned int status;

	printk("%s: card_present %d\n", mmc_hostname(host->mmc),
			card_present);

	status = host->plat->status(mmc_dev(host->mmc));
	host->eject = !status;
	pr_info("%s: Slot status change detected (%d -> %d)\n",
			mmc_hostname(host->mmc), host->oldstat, status);
	if (status != host->oldstat) {
		if (status)
			mmc_detect_change(host->mmc, msecs_to_jiffies(500));
		else
			mmc_detect_change(host->mmc, msecs_to_jiffies(100));
	}
	host->oldstat = status;
}

static void mmci_enable_sdio_irq(struct mmc_host *mmc, int enable)
{
	unsigned long flags;
	unsigned int mask0;
	struct mmci_host *host = mmc_priv(mmc);

	spin_lock_irqsave(&host->lock, flags);

	mask0 = readl(host->base + MMCIMASK0);
	if (enable)
		mask0 |= MCI_ST_SDIOIT;
	else
		mask0 &= ~MCI_ST_SDIOIT;
	writel(mask0, host->base + MMCIMASK0);

	spin_unlock_irqrestore(&host->lock, flags);
}

static const struct mmc_host_ops mmci_ops = {
	.request	= mmci_request,
	.pre_req	= mmci_pre_request,
	.post_req	= mmci_post_request,
	.set_ios	= mmci_set_ios,
	.get_ro		= mmci_get_ro,
	.get_cd		= mmci_get_cd,
	.start_signal_voltage_switch = mmci_sig_volt_switch,
	.enable_sdio_irq = mmci_enable_sdio_irq,
};

static int __devinit mmci_probe(struct amba_device *dev,
	const struct amba_id *id)
{
	struct mmci_platform_data *plat = dev->dev.platform_data;
	struct variant_data *variant = id->data;
	struct mmci_host *host;
	struct mmc_host *mmc;
	int ret;

	
	if (!plat) {
		ret = -EINVAL;
		goto out;
	}

	ret = amba_request_regions(dev, DRIVER_NAME);
	if (ret)
		goto out;

	mmc = mmc_alloc_host(sizeof(struct mmci_host), &dev->dev);
	if (!mmc) {
		ret = -ENOMEM;
		goto rel_regions;
	}

	host = mmc_priv(mmc);
	host->mmc = mmc;

	host->gpio_wp = -ENOSYS;
	host->gpio_cd = -ENOSYS;
	host->gpio_cd_irq = -1;

	host->hw_designer = amba_manf(dev);
	host->hw_revision = amba_rev(dev);
	dev_dbg(mmc_dev(mmc), "designer ID = 0x%02x\n", host->hw_designer);
	dev_dbg(mmc_dev(mmc), "revision = 0x%01x\n", host->hw_revision);

	host->clk = clk_get(&dev->dev, NULL);
	if (IS_ERR(host->clk)) {
		ret = PTR_ERR(host->clk);
		host->clk = NULL;
		goto host_free;
	}

	ret = clk_enable(host->clk);
	if (ret) {
		
		dev_err(mmc_dev(host->mmc),"error to enable clock\n");
		goto clk_free;
	}

	host->plat = plat;
	host->variant = variant;
	host->mclk = clk_get_rate(host->clk);
	if (host->mclk > 100000000) {
		ret = clk_set_rate(host->clk, 100000000);
		if (ret < 0) {
		
			dev_err(mmc_dev(host->mmc),"Error to set clock\n");
			goto clk_disable;
		}
		host->mclk = clk_get_rate(host->clk);
		dev_info(mmc_dev(mmc), "eventual mclk rate: %u Hz\n",
			host->mclk);
	}
	dev_info(mmc_dev(mmc), "eventual mclk rate: %u Hz\n",
				host->mclk);
	host->phybase = dev->res.start;
	host->base = ioremap(dev->res.start, resource_size(&dev->res));
	if (!host->base) {
		ret = -ENOMEM;
		dev_err(mmc_dev(host->mmc),"ioremap failed\n");
		goto clk_disable;
	}

	mmc->ops = &mmci_ops;
#if 0
	if (variant->st_clkdiv)
		mmc->f_min = DIV_ROUND_UP(host->mclk, 257);
	else
		mmc->f_min = DIV_ROUND_UP(host->mclk, 512);
#else
	mmc->f_min = 392000;
#endif
	if (plat->f_max)
		mmc->f_max = min(host->mclk, plat->f_max);
	else
		mmc->f_max = min(host->mclk, fmax);
	dev_dbg(mmc_dev(mmc), "clocking block at %u Hz\n", mmc->f_max);

#ifdef CONFIG_REGULATOR
	
	host->vcc = regulator_get(&dev->dev, "vmmc");

	if (IS_ERR(host->vcc))
		host->vcc = NULL;
	else {
		int mask = mmc_regulator_get_ocrmask(host->vcc);
		if (mask < 0)
			dev_err(&dev->dev, "error getting OCR mask (%d)\n",
				mask);
		else {
			if (!plat->ocr_mask){
				dev_warn(&dev->dev,
				 "Provided ocr_mask/setpower will not be used "
				 "(using regulator instead)\n");
				host->mmc->ocr_avail = (u32) mask;
			}else{
				host->mmc->ocr_avail = (u32) mask & plat->ocr_mask;
			}
		}
	}
#endif
	
	if (host->vcc == NULL)
		mmc->ocr_avail = plat->ocr_mask;
	mmc->caps = plat->capabilities;
	mmc->caps2 = plat->capabilities2;

	if (is_sd_platform(host->plat))
		mmc->caps2 &= ~MMC_CAP2_DETECT_ON_ERR;

	if (is_sd_platform(host->plat) || is_mmc_platform(host->plat))
		mmc->caps |= MMC_CAP_ERASE;
	
	mmc->pm_caps = MMC_PM_KEEP_POWER;

	if (is_wifi_slot(plat) || is_cbp_slot(plat) || is_sp_slot(host->plat))
		mmc->pm_flags |= MMC_PM_IGNORE_PM_NOTIFY;

	mmc->rq_time = MAX_SCHEDULE_TIMEOUT;

	mmc->max_segs = NR_SG;

	mmc->max_req_size = (1 << variant->datalength_bits) - 1;

	mmc->max_seg_size = mmc->max_req_size;

	mmc->max_blk_size = 1 << 11;

	mmc->max_blk_count = mmc->max_req_size >> 11;

	if (plat->status) {
		host->oldstat = plat->status(mmc_dev(host->mmc));
		host->eject = !host->oldstat;
	}

	spin_lock_init(&host->lock);

	writel(0, host->base + MMCIMASK0);
	writel(0, host->base + MMCIMASK1);
	writel(0xfff, host->base + MMCICLEAR);

	if (gpio_is_valid(plat->gpio_cd)) {
		ret = gpio_request(plat->gpio_cd, DRIVER_NAME " (cd)");
		if (ret == 0)
			ret = gpio_direction_input(plat->gpio_cd);
		if (ret == 0)
			host->gpio_cd = plat->gpio_cd;
		else if (ret != -ENOSYS)
			goto err_gpio_cd;

		host->eject = !(!!gpio_get_value_cansleep(host->gpio_cd)
			^ plat->cd_invert);
		host->oldstat = !host->eject;
		ret = request_any_context_irq(gpio_to_irq(plat->gpio_cd),
				mmci_cd_irq,
				IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
				DRIVER_NAME " (cd)", host);
		if (ret >= 0)
			host->gpio_cd_irq = gpio_to_irq(plat->gpio_cd);
		ret = irq_set_irq_wake(host->gpio_cd_irq, 1);
		if (ret < 0) {
			free_irq(host->gpio_cd_irq, 0);
			gpio_free(host->gpio_cd_irq);
		}
		memset(&host->timer, 0, sizeof(host->timer));
		init_timer(&host->timer);
		host->timer.data = (unsigned long)host;
		host->timer.function = mmci_debounce_timerFunc;
		host->timer.expires = jiffies + msecs_to_jiffies(500);

	} else if (plat->register_status_notify) {
		plat->register_status_notify(mmci_status_notify_cb, host);
	} else if (!plat->status) {
		printk("%s: No card detect facilities available\n",
				mmc_hostname(mmc));
	}
	if (gpio_is_valid(plat->gpio_wp)) {
		ret = gpio_request(plat->gpio_wp, DRIVER_NAME " (wp)");
		if (ret == 0)
			ret = gpio_direction_input(plat->gpio_wp);
		if (ret == 0)
			host->gpio_wp = plat->gpio_wp;
		else if (ret != -ENOSYS)
			goto err_gpio_wp;
	}

	if (!is_wifi_slot(plat)) {
		if ((host->plat->status || host->gpio_cd != -ENOSYS)
			&& host->gpio_cd_irq < 0
			&& !(mmc->caps & MMC_CAP_NONREMOVABLE))
			mmc->caps |= MMC_CAP_NEEDS_POLL;
	}

	ret = request_irq(dev->irq[0], mmci_irq, IRQF_SHARED, DRIVER_NAME " (cmd)", host);
	if (ret)
		goto unmap;
	host->irq_num = dev->irq[0];

	if (dev->irq[1] == NO_IRQ)
		host->singleirq = true;
	else {
		ret = request_irq(dev->irq[1], mmci_pio_irq, IRQF_SHARED,
					DRIVER_NAME " (pio)", host);
		if (ret)
			goto irq0_free;
	}

#if 1
	if (is_cbp_slot(plat)) {
		ret = gpio_request(SDIOIT_PIN, "sdio irq");
		if (ret < 0) {
			printk(KERN_ERR "Fail to request sdio int gpio %d ret = %d!!\n",
					SDIOIT_PIN, ret);
			goto irq1_free;
		}

		gpio_direction_input(SDIOIT_PIN);
		ret = request_irq(gpio_to_irq(SDIOIT_PIN), sdio_irq, IRQF_SHARED | IRQF_TRIGGER_FALLING,
							DRIVER_NAME "(sdio)", mmc);
		if (ret) {
			printk(KERN_ERR "Fail to request irq for sdio int ret = %d!!\n", ret);
			goto err_req_sdioit_pin;
		}

		
		disable_irq(gpio_to_irq(SDIOIT_PIN));
	}
#endif
	writel(MCI_IRQENABLE, host->base + MMCIMASK0);

	amba_set_drvdata(dev, mmc);

	dev_info(&dev->dev, "%s: PL%03x manf %x rev%u at 0x%08llx irq %d,%d (pio)\n",
			mmc_hostname(mmc), amba_part(dev), amba_manf(dev),
			amba_rev(dev), (unsigned long long)dev->res.start,
			dev->irq[0], dev->irq[1]);

	mmci_dma_setup(host);

	if (is_cbp_slot(host->plat) || is_sp_slot(host->plat) || is_wifi_slot(host->plat))
		setup_timer(&host->req_tout_timer, mmci_req_tout_timer_hdlr,
				(unsigned long) host);
	else if (is_sd_platform(plat))
		setup_timer(&host->req_tout_timer, mmci_req_tout_timer_hdlr_sd,
				(unsigned long) host);

	if (is_sd_platform(plat))
		pm_runtime_set_autosuspend_delay(&dev->dev, 200);
	else
		pm_runtime_set_autosuspend_delay(&dev->dev, 50);

	pm_runtime_use_autosuspend(&dev->dev);
	pm_runtime_put(&dev->dev);

	mmc_add_host(mmc);
	pr_info("%s: Platform slot type: %s\n", mmc_hostname(mmc),
		(plat->slot_type) ? mmc_type_str(*plat->slot_type) : "N/A");

	return 0;

 err_req_sdioit_pin:
	gpio_free(SDIOIT_PIN);
 irq1_free:
	 free_irq(dev->irq[1], host);
 irq0_free:
	free_irq(dev->irq[0], host);
 unmap:
	if (host->gpio_wp != -ENOSYS)
		gpio_free(host->gpio_wp);
 err_gpio_wp:
	if (host->gpio_cd_irq >= 0)
		free_irq(host->gpio_cd_irq, host);
	if (host->gpio_cd != -ENOSYS)
		gpio_free(host->gpio_cd);
 err_gpio_cd:
	iounmap(host->base);
 clk_disable:
	clk_disable(host->clk);
 clk_free:
	clk_put(host->clk);
 host_free:
	mmc_free_host(mmc);
 rel_regions:
	amba_release_regions(dev);
 out:
	return ret;
}

static int __devexit mmci_remove(struct amba_device *dev)
{
	struct mmc_host *mmc = amba_get_drvdata(dev);

	amba_set_drvdata(dev, NULL);

	if (mmc) {
		struct mmci_host *host = mmc_priv(mmc);

		pm_runtime_get_sync(&dev->dev);

		if (is_cbp_slot(host->plat) || is_sp_slot(host->plat) ||
		    is_sd_platform(host->plat) || is_wifi_slot(host->plat))
			del_timer_sync(&host->req_tout_timer);

		mmc_remove_host(mmc);

		writel(0, host->base + MMCIMASK0);
		writel(0, host->base + MMCIMASK1);

		writel(0, host->base + MMCICOMMAND);
		writel(0, host->base + MMCIDATACTRL);

		mmci_dma_release(host);
		free_irq(dev->irq[0], host);
		if (!host->singleirq)
			free_irq(dev->irq[1], host);

		if (host->gpio_wp != -ENOSYS)
			gpio_free(host->gpio_wp);
		if (host->gpio_cd_irq >= 0)
			free_irq(host->gpio_cd_irq, host);
		if (host->gpio_cd != -ENOSYS)
			gpio_free(host->gpio_cd);

		iounmap(host->base);
		clk_disable(host->clk);
		clk_put(host->clk);

		if (host->vcc)
			mmc_regulator_set_ocr(mmc, host->vcc, 0);
		regulator_put(host->vcc);

		mmc_free_host(mmc);

		amba_release_regions(dev);
	}

	return 0;
}

#if defined(CONFIG_SUSPEND) || defined(CONFIG_PM_RUNTIME)
static int mmci_save(struct amba_device *dev)
{
	struct mmc_host *mmc = amba_get_drvdata(dev);
	struct amba_device *adev = to_amba_device(dev);  
	struct mmci_platform_data *plat = adev->dev.platform_data;  
	unsigned long flags;
	int ret = 0;

	if (mmc) {
		struct mmci_host *host = mmc_priv(mmc);

		spin_lock_irqsave(&host->lock, flags);

		writel(0, host->base + MMCIMASK0);
		writel(0, host->base + MMCIPOWER);
		writel(0, host->base + MMCICLOCK);
		if (is_wifi_slot(plat) || is_cbp_slot(plat))
			writel(0, host->base + MMCIDATACTRL);

		spin_unlock_irqrestore(&host->lock, flags);

		clk_disable(host->clk);
		amba_vcore_disable(dev);

		
		if (host->plat->ios_handler) {
			ret = host->plat->ios_handler(mmc_dev(mmc),
											&mmc->ios,
											RPM_SUSPENDING);
			if (ret)
				return ret;
		}

	}

	return ret;
}

static int mmci_restore(struct amba_device *dev)
{
	struct mmc_host *mmc = amba_get_drvdata(dev);
	struct amba_device *adev = to_amba_device(dev);  
	struct mmci_platform_data *plat = adev->dev.platform_data;  
	unsigned long flags;

	if (mmc) {
		struct mmci_host *host = mmc_priv(mmc);
		
		if (host->plat->ios_handler)
			host->plat->ios_handler(mmc_dev(mmc),
						&mmc->ios,
						RPM_RESUMING);

		amba_vcore_enable(dev);
		clk_enable(host->clk);

		spin_lock_irqsave(&host->lock, flags);

		
		if (is_wifi_slot(plat) || is_cbp_slot(plat))
			writel(host->datactrl_reg, host->base + MMCIDATACTRL);
		writel(host->clk_reg, host->base + MMCICLOCK);
		writel(host->pwr_reg, host->base + MMCIPOWER);
		writel(MCI_IRQENABLE, host->base + MMCIMASK0);

		spin_unlock_irqrestore(&host->lock, flags);


	}

	return 0;
}
#endif

#ifdef CONFIG_SUSPEND
static int mmci_suspend(struct device *dev)
{
	struct amba_device *adev = to_amba_device(dev);
	struct mmc_host *mmc = amba_get_drvdata(adev);
	struct mmci_platform_data *plat = adev->dev.platform_data;  
	int ret = 0;

	if (mmc) {
		if (!is_wifi_slot(plat) && !is_cbp_slot(plat) && !is_sp_slot(plat))  
			ret = mmc_suspend_host(mmc);

		if (ret == 0) {
			pm_runtime_get_sync(dev);
			mmci_save(adev);
			amba_pclk_disable(adev);
		}
	}

	
	if (!ret) {
		
		if(is_mmc_platform(plat)){
			printk(KERN_INFO "%s: mmci_suspend emmc ++\n", dev_name(mmc_dev(mmc)));
			pincfg_emmc_suspend();
			printk(KERN_INFO "%s: mmci_suspend emmc --\n", dev_name(mmc_dev(mmc)));
		}

#ifdef CONFIG_VIATELECOM
		if (is_cbp_slot(plat)) {
			pr_info("[CPB SDIO]%s: config suspend pin\n", dev_name(mmc_dev(mmc)));
			pincfg_cbp_sdio_suspend();
		}
#endif
	}
	

	return ret;
}

static int mmci_resume(struct device *dev)
{
	struct amba_device *adev = to_amba_device(dev);
	struct mmc_host *mmc = amba_get_drvdata(adev);
	struct mmci_platform_data *plat = adev->dev.platform_data;  
	int ret = 0;

	if (mmc) {
		
		
		if(is_mmc_platform(plat)){
			printk(KERN_INFO "%s: mmci_resume emmc ++\n", dev_name(mmc_dev(mmc)));
			pincfg_emmc_resume();
			printk(KERN_INFO "%s: mmci_resume emmc --\n", dev_name(mmc_dev(mmc)));
		}
		

#ifdef CONFIG_VIATELECOM
		if (is_cbp_slot(plat)) {
			pr_info("[CPB SDIO]%s: config resume pin\n", dev_name(mmc_dev(mmc)));
			pincfg_cbp_sdio_resume();
		}
#endif

		amba_pclk_enable(adev);
		mmci_restore(adev);
		pm_runtime_put(dev);
		if (!is_wifi_slot(plat) && !is_cbp_slot(plat) && !is_sp_slot(plat))  
			ret = mmc_resume_host(mmc);
	}

	return ret;
}
#endif

#ifdef CONFIG_PM_RUNTIME
static int mmci_runtime_suspend(struct device *dev)
{
	struct amba_device *adev = to_amba_device(dev);
	struct mmc_host *mmc = amba_get_drvdata(adev);

	int ret = 0;

	if (mmc) {
		struct mmci_host *host = mmc_priv(mmc);
		struct variant_data *variant = host->variant;

		if (!variant->pwrreg_ctrl_power)
			ret = mmci_save(adev);
	}

	return ret;
}

static int mmci_runtime_resume(struct device *dev)
{
	struct amba_device *adev = to_amba_device(dev);
	struct mmc_host *mmc = amba_get_drvdata(adev);
	int ret = 0;

	if (mmc) {
		struct mmci_host *host = mmc_priv(mmc);
		struct variant_data *variant = host->variant;
		if (!variant->pwrreg_ctrl_power)
			ret = mmci_restore(adev);
	}

	return ret;
}
#endif

static const struct dev_pm_ops mmci_dev_pm_ops = {
	SET_SYSTEM_SLEEP_PM_OPS(mmci_suspend, mmci_resume)
	SET_RUNTIME_PM_OPS(mmci_runtime_suspend, mmci_runtime_resume, NULL)
};

static struct amba_id mmci_ids[] = {
	{
		.id	= 0x00041180,
		.mask	= 0xff0fffff,
		.data	= &variant_arm,
	},
	{
		.id	= 0x01041180,
		.mask	= 0xff0fffff,
		.data	= &variant_arm_extended_fifo,
	},
	{
		.id	= 0x00041181,
		.mask	= 0x000fffff,
		.data	= &variant_arm,
	},
	
	{
		.id     = 0x00180180,
		.mask   = 0x00ffffff,
		.data	= &variant_u300,
	},
	{
		.id     = 0x00280180,
		.mask   = 0x00ffffff,
		.data	= &variant_u300,
	},
	{
		.id     = 0x00480180,
		.mask   = 0xf0ffffff,
		.data	= &variant_ux500,
	},
	{
		.id     = 0x10480180,
		.mask   = 0xf0ffffff,
		.data	= &variant_ux500v2,
	},
	{ 0, 0 },
};

static struct amba_driver mmci_driver = {
	.drv		= {
		.name	= DRIVER_NAME,
		.pm	= &mmci_dev_pm_ops,
	},
	.probe		= mmci_probe,
	.remove		= __devexit_p(mmci_remove),
	.id_table	= mmci_ids,
};

static int __init mmci_init(void)
{
	return amba_driver_register(&mmci_driver);
}

static void __exit mmci_exit(void)
{
	amba_driver_unregister(&mmci_driver);
}

module_init(mmci_init);
module_exit(mmci_exit);
module_param(fmax, uint, 0444);

MODULE_DESCRIPTION("ARM PrimeCell PL180/181 Multimedia Card Interface driver");
MODULE_LICENSE("GPL");
