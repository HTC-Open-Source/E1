/* Copyright (c) 2011, Code Aurora Forum. All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */

#include "rawchip.h"

#define MSM_RAWCHIP_NAME "rawchip"

struct msm_rawchip_device {
	struct platform_device *pdev;
	struct resource        *mem;
	int                     irq;
	void                   *base;

	struct device *device;
	struct cdev   cdev;
	struct mutex  lock;
	char	  open_count;
	uint8_t       op_mode;
};

static struct class *msm_rawchip_class;
static dev_t msm_rawchip_devno;
static struct msm_rawchip_device *msm_rawchip_device_p;

struct platform_device *yushan_pdev;

atomic_t interrupt, interrupt2;
struct yushan_int_t yushan_int;
struct yushan_int_t {
	spinlock_t yushan_spin_lock;
	wait_queue_head_t yushan_wait;
	atomic_t frame_count;
};

int rawchip_init;

static irqreturn_t yushan_irq_handler(int irq, void *dev_id){

	unsigned long flags;

	//smp_mb();
	spin_lock_irqsave(&yushan_int.yushan_spin_lock,flags);
	//CDBG("[CAM] %s detect INT0, interrupt:%d \n",__func__, interrupt);
	//if (atomic_read(&start_counting))
	//atomic_set(&yushan_int.frame_count, 1);
	//smp_mb();
	atomic_set(&interrupt, 1);
	pr_info("[CAM] %s after detect INT0, interrupt:%d \n",__func__, atomic_read(&interrupt));
	//interrupt = 1;
	//Yushan_ISR();
	//CDBG("[CAM] %s atomic_set\n",__func__);
	//Yushan_ClearInterruptEvent(1);
	wake_up(&yushan_int.yushan_wait);
	spin_unlock_irqrestore(&yushan_int.yushan_spin_lock,flags);

	return IRQ_HANDLED;
}

static irqreturn_t yushan_irq_handler2(int irq, void *dev_id){

	unsigned long flags;

	spin_lock_irqsave(&yushan_int.yushan_spin_lock,flags);
	atomic_set(&interrupt2, 1);
	pr_info("[CAM] %s after detect INT1, interrupt:%d \n", __func__, atomic_read(&interrupt2));
	wake_up(&yushan_int.yushan_wait);
	spin_unlock_irqrestore(&yushan_int.yushan_spin_lock,flags);

	return IRQ_HANDLED;
}

static int yushan_create_irq(void)
{
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;

	CDBG("[CAM] yushan_create_irq");
	init_waitqueue_head(&yushan_int.yushan_wait);
	//udwListOfInterrupts	= (uint32_t *) kmalloc(96, GFP_KERNEL);
	return request_irq(MSM_GPIO_TO_INT(sdata->rawchip_intr0), yushan_irq_handler, IRQF_TRIGGER_RISING, "yushan_irq", 0);
}

static int yushan_create_irq2(void)
{
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;

	CDBG("[CAM]yushan_create_irq2");
	init_waitqueue_head(&yushan_int.yushan_wait);
	return  request_irq(MSM_GPIO_TO_INT(sdata->rawchip_intr1), yushan_irq_handler2, IRQF_TRIGGER_RISING, "yushan_irq2", 0);
}


int rawchip_set_size(struct rawchip_sensor_data data)
{
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;
	struct rawchip_sensor_init_data rawchip_init_data;
	Yushan_New_Context_Config_t sYushanNewContextConfig;
	int bit_cnt = 1;

	if (rawchip_init == 0) {
		switch (data.datatype) {
		case CSI_RAW8:
			bit_cnt = 8;
			break;
		case CSI_RAW10:
			bit_cnt = 10;
			break;
		case CSI_RAW12:
			bit_cnt = 12;
			break;
		}
		rawchip_init_data.spi_clk = sdata->rawchip_spi_freq;
		rawchip_init_data.ext_clk = sdata->rawchip_mclk_freq;
		rawchip_init_data.lane_cnt = data.lane_cnt;
		rawchip_init_data.bitrate = (data.pixel_clk * bit_cnt / data.lane_cnt) / 1000000;
		rawchip_init_data.width = data.fullsize_width;
		rawchip_init_data.height = data.fullsize_height;
		rawchip_init_data.blk_pixels = data.fullsize_line_length_pclk - data.fullsize_width;
		rawchip_init_data.blk_lines = data.fullsize_frame_length_lines - data.fullsize_height;

		pr_info("[CAM] rawchip init spi_clk=%d ext_clk=%d lane_cnt=%d bitrate=%d %d %d %d %d\n",
			rawchip_init_data.spi_clk, rawchip_init_data.ext_clk,
			rawchip_init_data.lane_cnt, rawchip_init_data.bitrate,
			rawchip_init_data.width, rawchip_init_data.height,
			rawchip_init_data.blk_pixels, rawchip_init_data.blk_lines);

		Yushan_sensor_open_init(rawchip_init_data);
		mdelay(100);
		rawchip_init = 1;
	}


	pr_info("[CAM] rawchip set size %d %d %d %d\n",
		data.width, data.height, data.line_length_pclk, data.frame_length_lines);

	sYushanNewContextConfig.uwActivePixels = data.width;
	sYushanNewContextConfig.uwLineBlank = data.line_length_pclk - data.width;
	sYushanNewContextConfig.uwActiveFrameLength = data.height;
	sYushanNewContextConfig.bSelectStillVfMode = YUSHAN_FRAME_FORMAT_VF_MODE;
	sYushanNewContextConfig.uwPixelFormat = 0x0A0A;

	Yushan_ContextUpdate_Wrapper(&sYushanNewContextConfig);
	return 0;
}

void rawchip_release(void)
{
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;

	pr_info("[CAM] %s\n", __func__);

	Yushan_common_deinit();

	CDBG("[CAM] rawchip free irq");
	free_irq(MSM_GPIO_TO_INT(sdata->rawchip_intr0), 0);
	free_irq(MSM_GPIO_TO_INT(sdata->rawchip_intr1), 0);
}

int rawchip_open_init(void)
{
	int32_t rc = 0;

	pr_info("[CAM] %s\n", __func__);

	Yushan_common_init();

	/*create irq*/
	rc = yushan_create_irq();
	rc = yushan_create_irq2();
	pr_info("[CAM] after yushan_create_irq");
	if (rc < 0)
		pr_err("[CAM] request GPIO irq error");

	rawchip_init = 0;

	return 0;
}

int rawchip_vreg_enable(void)
{
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;
	int rc;
	pr_info("[CAM]%s camera vreg on\n", __func__);

	if (sdata->camera_rawchip_power_on == NULL) {
		pr_err("[CAM]sensor platform_data didnt register\n");
		return -EIO;
	}
	rc = sdata->camera_rawchip_power_on();
	return rc;
}

int Yushan_common_init(void)
{
	int32_t rc = 0;
	uint32_t check_yushan_id;
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;

	pr_info("%s\n", __func__);

	//afsu_info.active_number = 0;

	/*RESET*/
	pr_info("request RAW_RSTN\n");
	rc = gpio_request(sdata->rawchip_reset, "yushan");
	if (!rc) {
		gpio_direction_output(sdata->rawchip_reset, 1);
	} else {
		pr_err("GPIO (%d) request failed\n", sdata->rawchip_reset);
		goto init_fail;
	}
	gpio_free(sdata->rawchip_reset);

	yushan_spi_write(0x0008, 0x7f);

	//mdelay(10);
	msleep(1);

	SPI_Read(0x5c04, 4, (uint8_t*)(&check_yushan_id));
	pr_info("[CAM]Yushan power on id: 0x%x \n", check_yushan_id);

	if (check_yushan_id == 0x02030200)
	{
		pr_info("[CAM]Yushan read ID correct\n");
		goto init_done;
	}
	init_fail:
		pr_err("[CAM]Yushan power on failed\n");
	init_done:
		return rc;
}

int rawchip_vreg_disable(void)
{
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;
	int rc;
	pr_info("%s camera vreg off\n", __func__);

	if (sdata->camera_rawchip_power_off == NULL) {
		pr_err("sensor platform_data didnt register\n");
		return -EIO;
	}
	rc = sdata->camera_rawchip_power_off();
	return rc;
}

int Yushan_common_deinit(void)
{
	int32_t rc = 0;
	struct msm_camera_rawchip_info *sdata = yushan_pdev->dev.platform_data;

	pr_info("%s\n", __func__);
	/*FPGA's RESET to low*/
	rc = gpio_request(sdata->rawchip_reset, "yushan");
	if (!rc) {
		gpio_direction_output(sdata->rawchip_reset, 0);
	} else {
		pr_err("GPIO (%d) request failed\n", sdata->rawchip_reset);
		goto init_fail;
	}
	gpio_free(sdata->rawchip_reset);

	msleep(1);
	//rawchip_vreg_disable(yushan_pdev);
	goto init_done;

	init_fail:
		pr_err("Yushan power off failed\n");
	init_done:
		return rc;
}

static int msm_rawchip_open(struct inode *inode, struct file *filp)
{
	int rc;

	struct msm_rawchip_device *pgmn_dev = container_of(inode->i_cdev,
		struct msm_rawchip_device, cdev);
	filp->private_data = pgmn_dev;

	pr_info("%s:%d]\n", __func__, __LINE__);

	rc = 0;//Yushan_sensor_open_init();//__msm_rawchip_open(pgmn_dev);

	//pr_err(KERN_INFO "%s:%d] %s open_count = %d\n", __func__, __LINE__,
	//	filp->f_path.dentry->d_name.name, pgmn_dev->open_count);

	return rc;
}
#if 0
static int msm_rawchip_release(struct inode *inode, struct file *filp)
{
	int rc;

	struct msm_rawchip_device *pgmn_dev = filp->private_data;

	pr_err(KERN_INFO "%s:%d]\n", __func__, __LINE__);

	rc = __msm_rawchip_release(pgmn_dev);

	pr_err(KERN_INFO "%s:%d] %s open_count = %d\n", __func__, __LINE__,
		filp->f_path.dentry->d_name.name, pgmn_dev->open_count);
	return rc;
}
#endif

#if 0
static long msm_rawchip_ioctl(struct file *filp, unsigned int cmd,
	unsigned long arg)
{
	int rc;
	void __user *argp = (void __user *)arg;
	//struct msm_rawchip_device *pgmn_dev = filp->private_data;

	//pr_err("%s:%d cmd = %d\n", __func__, __LINE__, _IOC_NR(cmd));

	//rc = __msm_rawchip_ioctl(pgmn_dev, cmd, arg);
	switch (cmd) {
		case MSM_CAM_IOCTL_SET_AFSU: {
			if (copy_from_user(&afsu_info, argp, sizeof(struct msm_AFSU_info))) {
				pr_info("<ChenC>copy_from_user error\n");
				rc = -EFAULT;
			}
			pr_info("<ChenC>msm_rawchip_ioctl :AFSU:active number:%d, xstart:%d %d %d %d \n", afsu_info.active_number, afsu_info.sYushanAfRoi[0].bXStart, afsu_info.sYushanAfRoi[0].bYStart, afsu_info.sYushanAfRoi[0].bXEnd, afsu_info.sYushanAfRoi[0].bYEnd); 		
			if(afsu_info.active_number == 0)
			{
				pr_info("<ChenC>stop AFSU\n");
				//break;
			}
			Yushan_Dxo_Dop_Af_Run((Yushan_AF_ROI_t*)&afsu_info.sYushanAfRoi, (uint32_t *)&pAfStatsGreen, afsu_info.active_number);
			AF_STAT_INT = 0;
			break;
		}
		case MSM_CAM_IOCTL_GET_AFSU_DATA: {
			uint8_t		bStatus = SUCCESS;

			bStatus = WaitForInterruptEvent2(EVENT_DXODOP7_NEWFRAMEPROC_ACK, TIME_50MS);
			if(bStatus)
			{
				Yushan_Read_AF_Statistics(pAfStatsGreen);
				pr_info("<ChenC>kernal:GET_AFSU:G:%d, R:%d, B:%d, confi:%d\n",  pAfStatsGreen[0], pAfStatsGreen[1], pAfStatsGreen[2], pAfStatsGreen[3]);  		
					if (copy_to_user((void *)argp,
						pAfStatsGreen,
						sizeof(uint32_t)*20))
					{
						pr_info("<ChenC>copy_from_user error\n");
						rc = -EFAULT;
					}
			}
			else
				pr_info("<ChenC>kernal:%s:Get AFSU statistic data fail\n", __func__);
			break;
		}
		case MSM_CAM_IOCTL_RAWCHIP_ISR: {
				Yushan_ISR();
				//pr_info("<ChenC>kernal:%s:MSM_CAM_IOCTL_RAWCHIP_ISR\n", __func__);
			break;
		}
		case MSM_CAM_IOCTL_SET_AWB:
		{
			//Yushan_GainsExpTime_t sGainsExpTime;	
			uint8_t awb_info[2];			
			if (copy_from_user(&awb_info, argp, sizeof(uint8_t)*2)) {
				pr_info("<ChenC>copy_from_user error\n");
				rc = -EFAULT;
			}
			//pr_info("<ChenC>msm_rawchip_ioctl :awb_info[0]:%d, awb_info[1]:%d\n", awb_info[0], awb_info[1]); 		
			
			sGainsExpTime.bRedGreenRatio=(uint8_t)awb_info[0]; 
			sGainsExpTime.bBlueGreenRatio=(uint8_t)awb_info[1];
			break;
			//Yushan_Update_SensorParameters(&sGainsExpTime);
		}			
		case MSM_CAM_IOCTL_GET_ORIENTATION:
		{
			uint8_t orientation = 0;

			orientation = sImageChar.bImageOrientation; 
			pr_info("<ChenC>kernel: orientation:%d\n", orientation);			
			if (copy_to_user((void *)argp,
				&orientation,
				sizeof(uint8_t))) 
			{
				pr_info("<ChenC>copy_from_user error\n");
				rc = -EFAULT;
			}		
			break;
		}	
		case MSM_CAM_IOCTL_GET_DOP_FRAME_COUNTER:
		{
			uint16_t dop_frame_counter = 0;
			
			SPI_Read((0x82A2), 2, (uint8_t *)(&spidata));	
			//pr_err("DxO DOP 0x82A2 : %x \n",spidata);
			dop_frame_counter = spidata;
			//pr_err("DxO DOP dop_frame_counter : %x \n",dop_frame_counter);				
			if (copy_to_user((void *)argp,
				&dop_frame_counter,
				sizeof(uint16_t))) 
			{
				pr_info("<ChenC>copy_from_user error\n");
				rc = -EFAULT;
			}	
			break;
		}
		case MSM_CAM_IOCTL_SET_AF_STEP:
		{
			int8_t af_info[2];			
			if (copy_from_user(&af_info, argp, sizeof(int8_t)*2)) {
				pr_info("<ChenC>copy_from_user error\n");
				rc = -EFAULT;
			}
			//pr_info("<ChenC>msm_rawchip_ioctl :af_info[0]:%d, af_info[1]:%d\n", af_info[0], af_info[1]); 		
			s5k3h2yx_move_focus((int)af_info[0], (int32_t)af_info[1]);
			break;
		}				
		case MSM_CAM_IOCTL_GET_CUR_STEP:
		{
			extern int16_t cur_step_pos;	

			pr_info("<ChenC>kernel: cur_step_pos:%d\n", cur_step_pos);			
			if (copy_to_user((void *)argp,
				&cur_step_pos,
				sizeof(int16_t))) 
			{
				pr_info("<ChenC>copy_to_user error\n");
				rc = -EFAULT
			}		
			break;
		}	
	}
	//pr_err("%s:%d\n", __func__, __LINE__);
	return rc;
}
#endif

static  const struct  file_operations msm_rawchip_fops = {
	.owner	  = THIS_MODULE,
	.open	   = msm_rawchip_open,
//	.release	= msm_rawchip_release,
//	.unlocked_ioctl = msm_rawchip_ioctl,
};

int setup_rawchip_dev(int node, char *device_name)
{
	return 0;
}

struct msm_rawchip_device *__msm_rawchip_init(struct platform_device *pdev)
{
	struct msm_rawchip_device *pgmn_dev;

	pgmn_dev = kzalloc(sizeof(struct msm_rawchip_device), GFP_ATOMIC);
	if (!pgmn_dev) {
		pr_err("%s:%d]no mem\n", __func__, __LINE__);
		return NULL;
	}

	mutex_init(&pgmn_dev->lock);

	pgmn_dev->pdev = pdev;

	return pgmn_dev;
}

static int msm_rawchip_init(struct platform_device *pdev)
{
	int rc = -1;
	struct device *dev;

	pr_info("%s:%d]\n", __func__, __LINE__);

	rc = rawchip_spi_init();
	if (rc < 0) {
		pr_err("%s: failed to register spi driver\n", __func__);
		goto fail;
	}

	msm_rawchip_device_p = __msm_rawchip_init(pdev);
	if (msm_rawchip_device_p == NULL) {
		pr_err("%s: initialization failed\n", __func__);
		goto fail;
	}

	rc = alloc_chrdev_region(&msm_rawchip_devno, 0, 1, MSM_RAWCHIP_NAME);
	if (rc < 0) {
		pr_err("%s: failed to allocate chrdev\n", __func__);
		goto fail_1;
	}

	if (!msm_rawchip_class) {
		msm_rawchip_class = class_create(THIS_MODULE, MSM_RAWCHIP_NAME);
		if (IS_ERR(msm_rawchip_class)) {
			rc = PTR_ERR(msm_rawchip_class);
			pr_err("%s: create device class failed\n",
				__func__);
			goto fail_2;
		}
	}

	dev = device_create(msm_rawchip_class, NULL,
		MKDEV(MAJOR(msm_rawchip_devno), MINOR(msm_rawchip_devno)), NULL,
		"%s%d", MSM_RAWCHIP_NAME, 0);

	if (IS_ERR(dev)) {
		pr_err("%s: error creating device\n", __func__);
		rc = -ENODEV;
		goto fail_3;
	}
	cdev_init(&msm_rawchip_device_p->cdev, &msm_rawchip_fops);
	msm_rawchip_device_p->cdev.owner = THIS_MODULE;
	msm_rawchip_device_p->cdev.ops   =
		(const struct file_operations *) &msm_rawchip_fops;
	rc = cdev_add(&msm_rawchip_device_p->cdev, msm_rawchip_devno, 1);
	if (rc < 0) {
		pr_err("%s: error adding cdev\n", __func__);
		rc = -ENODEV;
		goto fail_4;
	}
	printk(KERN_INFO "%s %s: success\n", __func__, MSM_RAWCHIP_NAME);

	return rc;

fail_4:
	device_destroy(msm_rawchip_class, msm_rawchip_devno);

fail_3:
	class_destroy(msm_rawchip_class);

fail_2:
	unregister_chrdev_region(msm_rawchip_devno, 1);

fail_1:
	//__msm_rawchip_exit(msm_rawchip_device_p);

fail:
	return rc;
}

static void msm_rawchip_exit(void)
{
	cdev_del(&msm_rawchip_device_p->cdev);
	device_destroy(msm_rawchip_class, msm_rawchip_devno);
	class_destroy(msm_rawchip_class);
	unregister_chrdev_region(msm_rawchip_devno, 1);

	//__msm_rawchip_exit(msm_rawchip_device_p);
	//Yushan_common_deinit();
}

static int __msm_rawchip_probe(struct platform_device *pdev)
{
	int rc;
	pr_err("%s\n", __func__);
	yushan_pdev = pdev;
	rc = msm_rawchip_init(pdev);
	return rc;
}

static int __msm_rawchip_remove(struct platform_device *pdev)
{
	msm_rawchip_exit();
	return 0;
}

static struct  platform_driver msm_rawchip_driver = {
	.probe  = __msm_rawchip_probe,
	.remove = __msm_rawchip_remove,
	.driver = {
		.name = "rawchip",
		.owner = THIS_MODULE,
	},
};

static int __init msm_rawchip_driver_init(void)
{
	int rc;
	rc = platform_driver_register(&msm_rawchip_driver);
	return rc;
}

static void __exit msm_rawchip_driver_exit(void)
{
	platform_driver_unregister(&msm_rawchip_driver);
}

MODULE_DESCRIPTION("msm rawchip driver");
MODULE_VERSION("msm rawchip 0.1");

module_init(msm_rawchip_driver_init);
module_exit(msm_rawchip_driver_exit);


