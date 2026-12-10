#include <linux/kernel.h>
#include <linux/string.h>
#include "yushan_registermap.h"
#include "DxODOP_regMap.h"
#include "DxODPP_regMap.h"
#include "DxOPDP_regMap.h"
#include "Yushan_API.h"
#include "Yushan_Platform_Specific.h"
#include "Yushan_HTC_Specific.h"
#include <linux/mutex.h>

#include <linux/delay.h>
#include <linux/types.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>
#include <linux/miscdevice.h>
#include <linux/earlysuspend.h>
#include <linux/wakelock.h>
#include <linux/slab.h>
#include <linux/fs.h>
#include <linux/list.h>
#include <linux/cdev.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/device.h>

#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/mmio.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/regulator/consumer.h>
#include <linux/vmalloc.h>
#include <asm/mach-types.h>
#include <plat/pincfg.h>
#include <mach/gpio.h>
#include <mach/devices.h>
#include <mach/hardware.h>

#include <linux/debugfs.h>

#include <linux/spi/spi.h> 
#include <linux/gpio.h>
#include <mach/gpio.h>
#include <plat/pincfg.h>
#include <linux/clk.h>
#include <linux/module.h>
#include <asm/irq.h>
#include <linux/signal.h>
#include <linux/sched.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/Yushan_IOCTL_Code.h>

#include <linux/spi/spi.h>
#include <linux/spi/spidev.h>
#include <asm/mach-types.h>
#include <mach/gpio.h>
#include <linux/kthread.h>

#define PRIMARY_CAMERA 1
#define SECONDARY_CAMERA 0
int isMainCamera=1;
struct msm_AFSU_info afsu_info;
static struct spi_device *rawchip_dev;
int logSPI;

struct yushan_spi_ctrl_blk *yushan_spi_ctrl;
Yushan_Init_Dxo_Struct_t	sDxoStruct;

atomic_t interrupt, interrupt2;
int AF_STAT_INT = 0;
struct yushan_int_t yushan_int;

Yushan_ImageChar_t sImageChar;
uint32_t	*udwListOfInterrupts;
Yushan_New_Context_Config_t* 	sYushanAEContextConfig;
Yushan_New_Context_Config_t 	sYushan4E1PreviewContextConfig;
uint32_t	udwProtoInterruptList[3];
uint32_t check_yushan_id;

uint8_t i;
uint8_t pData = 1;
uint32_t yushan_mode = 0;
Yushan_AF_ROI_t sYushanAfRoi[5];
uint32_t pAfStatsGreen[20];
uint8_t active_number = 1;
int32_t M;
volatile bool bIsYushan_Init = false;
static struct rawchip_ctrl *rawchipCtrl;
volatile static bool bYushan_init_function_done = false;
uint32_t error_cnt = 0;
bool bCanDoSnapshot = true;
extern int board_mfg_mode(void);
static int camera_times = 0;

static u32 rawchiplog_enable=0;

extern bool bCamPrimarySensorType; 

static int32_t Yushan_spi_write_table( uint16_t uwIndex , uint16_t uwCount , uint8_t * pData);
#define CDBGE(fmt, args...) if (error_cnt < 10) printk("[CAM]" fmt, ##args)

DEFINE_MUTEX(spi_rw_lock);
bool_t Yushan_WaitForInterruptEvent(uint8_t bInterruptId , uint32_t udwTimeOut)
{
	int					 counterLimit;
	
	bool_t				fStatus = 0, INTStatus = 0;
#ifdef API_DUAL_PIN
	bool_t		bInterruptPad = 0;
	uint32_t	*pudwProtoInterruptList;
#endif

	switch (udwTimeOut) {
	case TIME_5MS :
		counterLimit = 100 ;
		break;
	case TIME_10MS :
		counterLimit = 200 ;
		break;
	case TIME_20MS :
		counterLimit = 400 ;
		break;
	case TIME_50MS :
		counterLimit = 1000 ;
		break;
	default :
		counterLimit = 50 ;
		break;
	}

	
	wait_event_timeout(yushan_int.yushan_wait,
	atomic_read(&interrupt),
		counterLimit/200);
	CDBG(" %s end interrupt: 0x%x; interrupt id:0x%x wait\n", __func__, atomic_read(&interrupt), bInterruptId);
	if (atomic_read(&interrupt)) {
		INTStatus = 1;
		atomic_set(&interrupt, 0);
	}

#ifdef API_DUAL_PIN
		
		bInterruptPad = Yushan_Check_Pad_For_IntrID(bInterruptId);

		if(bInterruptPad==INTERRUPT_PAD_0)
		{
			
			Yushan_Interrupt_Manager_Pad0();
			
			pudwProtoInterruptList	= (uint32_t *)udwProtoInterruptList_Pad0;
		}
		else
		{
			
			Yushan_Interrupt_Manager_Pad1();
			
			pudwProtoInterruptList	= (uint32_t *)udwProtoInterruptList_Pad1;
		}
	fStatus = Yushan_CheckForInterruptIDInList(bInterruptId, pudwProtoInterruptList);		
	CDBG(" %s Yushan_CheckForInterruptIDInList:%d \n", __func__, fStatus);
	
	Yushan_AddnRemoveIDInList(bInterruptId, pudwProtoInterruptList, DEL_INTR_FROM_LIST);
#else
	Yushan_ISR();
	fStatus = Yushan_CheckForInterruptIDInList(bInterruptId, udwProtoInterruptList);		
	
	Yushan_AddnRemoveIDInList(bInterruptId, udwProtoInterruptList, DEL_INTR_FROM_LIST);
#endif 

	if ((fStatus) || (INTStatus))
		return SUCCESS;
	else
		return FAILURE;
}

bool_t Yushan_WaitForInterruptEvent2(uint8_t bInterruptId , uint32_t udwTimeOut)
{
	int					 counterLimit;
	
	bool_t				fStatus = 0, INTStatus = 0;
#ifdef API_DUAL_PIN
	bool_t			 bInterruptPad = 0;
	uint32_t			*pudwProtoInterruptList;
#endif

	switch (udwTimeOut) {
	case TIME_5MS :
		counterLimit = 100 ;
		break;
	case TIME_10MS :
		counterLimit = 200 ;
		break;
	case TIME_20MS :
		counterLimit = 400 ;
		break;
	case TIME_50MS :
		counterLimit = 1000 ;
		break;
	default :
		counterLimit = 50 ;
		break;
	}

	CDBG(" %s begin interrupt wait\n", __func__);
	
	wait_event_timeout(yushan_int.yushan_wait,
	atomic_read(&interrupt),
		counterLimit/200);
	CDBG(" %s end interrupt: %d; interrupt id:%d wait\n", __func__, atomic_read(&interrupt), bInterruptId);
	if (atomic_read(&interrupt)) {
		INTStatus = 1;
		atomic_set(&interrupt, 0);
	}

#ifdef API_DUAL_PIN
		
		bInterruptPad = Yushan_Check_Pad_For_IntrID(bInterruptId);

		if(bInterruptPad==INTERRUPT_PAD_0)
		{
			
			Yushan_Interrupt_Manager_Pad0();
			
			pudwProtoInterruptList	= (uint32_t *)udwProtoInterruptList_Pad0;
		}
		else
		{
			
			Yushan_Interrupt_Manager_Pad1();
			
			pudwProtoInterruptList	= (uint32_t *)udwProtoInterruptList_Pad1;
		}
	fStatus = Yushan_CheckForInterruptIDInList(bInterruptId, pudwProtoInterruptList);		
	CDBG(" %s Yushan_CheckForInterruptIDInList:%d \n", __func__, fStatus);
	
	Yushan_AddnRemoveIDInList(bInterruptId, pudwProtoInterruptList, DEL_INTR_FROM_LIST);
#else
	Yushan_Interrupt_Manager_Pad1();
	fStatus = Yushan_CheckForInterruptIDInList(bInterruptId, udwProtoInterruptList);		
	CDBG(" %s Yushan_CheckForInterruptIDInList:%d \n", __func__, fStatus);
	
	Yushan_AddnRemoveIDInList(bInterruptId, udwProtoInterruptList, DEL_INTR_FROM_LIST);
#endif 

	CDBG(" %s Del Yushan_CheckForInterruptIDInList:%d \n", __func__, fStatus);
	if ((fStatus) || (INTStatus))
		return SUCCESS;
	else
		return FAILURE;
}

void Yushan_Interrupt_Manager_Pad1()
{
	uint8_t		bCurrentInterruptID = 0;
	uint8_t		bAssertOrDeassert=0, bInterruptWord = 0;
	
	
	uint32_t	*udwListOfInterrupts;

	
	udwListOfInterrupts	= (uint32_t *) kmalloc(12, GFP_KERNEL);

	
	
	Yushan_Intr_Status_Read ((uint8_t *)udwListOfInterrupts, INTERRUPT_PAD_1);
	
	
	Yushan_Intr_Status_Clear((uint8_t *) udwListOfInterrupts);

	
	while(bCurrentInterruptID<TOTAL_INTERRUPT_COUNT)
	{
		bAssertOrDeassert = ((udwListOfInterrupts[bInterruptWord])>>(bCurrentInterruptID%32))&0x01;

		if(bAssertOrDeassert)
			Yushan_AddnRemoveIDInList((uint8_t)(bCurrentInterruptID+1), udwProtoInterruptList, ADD_INTR_TO_LIST);

			CDBG(" %s:bCurrentInterruptID:%d\n",__func__, bCurrentInterruptID+1);

		bCurrentInterruptID++;

		if(bCurrentInterruptID%32==0)
			bInterruptWord++;

	}	
	kfree(udwListOfInterrupts);
}

static irqreturn_t yushan_irq_handler(int irq, void *dev_id){
	unsigned long flags;
  
  if (bIsYushan_Init) {
		spin_lock_irqsave(&yushan_int.yushan_spin_lock,flags);
		atomic_set(&interrupt, 1);
		CDBG("kuei, %s after detect gpio%d INT, interrupt:%d\n",__func__, RAWCHIP_GPIO_IRQ, atomic_read(&interrupt));
		wake_up(&yushan_int.yushan_wait);
		spin_unlock_irqrestore(&yushan_int.yushan_spin_lock,flags);
	} else {
		atomic_set(&interrupt, 1);
	}
	return IRQ_HANDLED;
}

static irqreturn_t yushan_irq_handler2(int irq, void *dev_id){
	unsigned long flags;
	
	if (bIsYushan_Init) {
		spin_lock_irqsave(&yushan_int.yushan_spin_lock,flags);
		atomic_set(&interrupt2, 1);
		CDBG("kuei, %s after detect gpio%d INT, interrupt:%d \n",__func__, RAWCHIP_GPIO_IRQ2, atomic_read(&interrupt));
		wake_up(&yushan_int.yushan_wait);
		spin_unlock_irqrestore(&yushan_int.yushan_spin_lock,flags);
	} else {
		atomic_set(&interrupt2, 1);
	}	
	return IRQ_HANDLED;
}

static int yushan_create_irq(void){
	unsigned int irq;
	irq = (unsigned int)gpio_to_irq(RAWCHIP_GPIO_IRQ);
	CDBG("kuei, yushan_create_irq\n");
	init_waitqueue_head(&yushan_int.yushan_wait);
	
 	return request_irq(irq, yushan_irq_handler, IRQF_TRIGGER_RISING, "yushan_irq", 0);
}

static int yushan_create_irq2(void){
	unsigned int irq2;
	CDBG("kuei, yushan_create_irq2\n");
	irq2 = (unsigned int)gpio_to_irq(RAWCHIP_GPIO_IRQ2);
	init_waitqueue_head(&yushan_int.yushan_wait);
 	return  request_irq(irq2, yushan_irq_handler2, IRQF_TRIGGER_RISING, "yushan_irq2", 0);
}

static int PDP_enable(uint8_t	enable)
{
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;

	CDBG("[kuei]%s:%d\n",__func__, enable); 

	if(enable)
		bSpiData = 0x01;
	else
		bSpiData = 0x00;
			
	fStatus = SPI_Write(DXO_PDP_BASE_ADDR + DxOPDP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_PDP_BASE_ADDR + DxOPDP_execCmd, 1, &pData);	
	return fStatus;
}

static int black_level_enable(uint8_t	enable)
{
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;

	CDBG("kuei, %s:%d\n",__func__, enable); 

	SPI_Read(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0,1,&bSpiData);

	if(enable == 0)
		bSpiData = bSpiData |(1<<3); 
	else if (enable == 1)
		bSpiData = bSpiData &(~ (1<<3));			
	fStatus = SPI_Write(DXO_PDP_BASE_ADDR+DxOPDP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_PDP_BASE_ADDR+DxOPDP_execCmd, 1, &pData);	
	return fStatus;
}

static int dead_pixel_enable(uint8_t	enable) {
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;

	CDBG("[kuei]%s:%d\n",__func__, enable); 

	SPI_Read(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0,1,&bSpiData);

	if(enable == 0)
		bSpiData = bSpiData |(1<<4); 
	else if (enable == 1)
		bSpiData = bSpiData &(~ (1<<4));				
	fStatus = SPI_Write(DXO_PDP_BASE_ADDR+DxOPDP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_PDP_BASE_ADDR+DxOPDP_execCmd, 1, &pData);	
	return fStatus;
}

static int DPP_enable(uint8_t	enable) {
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;
	uint32_t udwSpiData;	

	CDBG("[kuei]%s:%d\n",__func__, enable); 

	if(enable)
		bSpiData = 0x03;
	else
		bSpiData = 0x00;
	
	udwSpiData = 0x10000 ;
	SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS,4,(uint8_t *)&udwSpiData);
	
	SPI_Write(DXO_DPP_BASE_ADDR+DxODPP_mode_7_0-0x8000, 1, &bSpiData);
	udwSpiData = 0x18000 ;
	SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS,4,(uint8_t *)&udwSpiData);
	
	SPI_Write(DXO_DPP_BASE_ADDR+DxODPP_execCmd-0x10000, 1, &pData);

	
	udwSpiData = 0x8000 ;
	SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS,4,(uint8_t *)&udwSpiData);
  
	return fStatus;
}

static int DOP_enable(uint8_t	enable) {
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;

	CDBG("[kuei]%s:%d\n",__func__, enable); 

	if(enable == 1)
		bSpiData = 0x01; 
	else if (enable == 2 ) 		
		bSpiData = 0x02; 
	else if (enable == 0)
		bSpiData = 0x00;				
	fStatus = SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_execCmd, 1, &pData);	
	msleep(20);
	fStatus = SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_execCmd, 1, &pData);		
	return fStatus;
}

static int AFSU_enable(uint8_t enable) {
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;

	CDBG("[kuei]%s:%d\n",__func__, enable); 

	SPI_Read(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0,1,&bSpiData);

	if(enable == 0)
		bSpiData = bSpiData |(1<<2); 
	else if (enable == 1)
		bSpiData = bSpiData &(~ (1<<2)); 			
	fStatus = SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_execCmd, 1, &pData);	
	return fStatus;
}

static int Denoise_enable(uint8_t enable)
{
	uint8_t	bSpiData;
	bool_t fStatus = SUCCESS;

	CDBG("[kuei]%s:%d\n",__func__, enable); 

	SPI_Read(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0,1,&bSpiData);

	if(enable == 0) {
		
		bSpiData = 0x11;
	}		
	else if (enable == 1) {
		
		bSpiData = 0x1;
	}
	fStatus = SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_mode_7_0, 1, (uint8_t*)(&bSpiData));
	SPI_Write(DXO_DOP_BASE_ADDR+DxODOP_execCmd, 1, &pData);
	msleep(1000);
	return fStatus;
}

void select_mode(uint8_t mode)
{
	
	switch ( mode )
	{
		case PDP_DISABLE :
#if 0
			uwSpiData = 0xFFFF;
			SPI_Write(YUSHAN_IOR_NVM_INTR_STATUS, 2, (uint8_t *)(&uwSpiData));
#endif
			PDP_enable(0);
			break;
		case PDP_ENABLE :			
			PDP_enable(1) ;
			break;
		case DPP_DISABLE :
			DPP_enable(0);
			break;
		case DPP_ENABLE :
			DPP_enable(1);
			break;
		case DOP_DISABLE :
			DOP_enable(0) ;
			break;
		case DOP_PREVIEW_ENABLE :
			DOP_enable(1) ;
			break;
		case DOP_VIDEO_ENABLE :
			DOP_enable(2);
			break;
		case AFSU_DISABLE :
			AFSU_enable(0);
			break;			
		case AFSU_ENABLE :
			AFSU_enable(1) ;
			break;
		case DENOISE_DISABLE :
			Denoise_enable(0);
			break;
		case DENOISE_ENABLE:
			Denoise_enable(1);
			break;
		case BLACKLEVEL_DISABLE :
			black_level_enable(0);
			break;
		case BLACKLEVEL_ENABLE:
			black_level_enable(1);
			break;
		case DEADPIXEL_DISABLE :
			dead_pixel_enable(0);
			break;
		case DEADPIXEL_ENABLE:
			dead_pixel_enable(1);
			break;	
		  case ALL_IP_OFF:
			Yushan_Update_Commit(0,0,0);
		  	break;
		  case ALL_IP_ON:
			Yushan_Update_Commit(1,3,1);
		  	break;		  	
		default :
			CDBG("kuei,yushan_mode error= %d\n", yushan_mode);			
			break;		
	}	
	msleep(600);
}
#if 0
static ssize_t yushan_mode_change(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	uint32_t tmp = 0;
	tmp = buf[0] - 0x30; 

#if 0
	if (strcmp(current->comm,"com.android.camera")!=0){
		CDBG("kuei, No permission : not camera ap\n");
		return -EINVAL;
	}
#endif

	yushan_mode = tmp;
	CDBG("kuei, yushan_mode = 0x%x\n", yushan_mode);
	logSPI=0;
	select_mode	(yushan_mode);
	logSPI=0;
	return count;
}
#endif

static ssize_t yushan_mode_change(struct device *dev,
		                              struct device_attribute *attr,
		                              const char *buf, size_t count)
{
	return 0;
}


static ssize_t yushan_mode_get(struct device *dev,
		                           struct device_attribute *attr,
		                           const char *buf, size_t count)
{
	Yushan_Power_ON();
	Yushan_Power_OFF();
	return sprintf(buf, "0x0%x\n", check_yushan_id);
}

static DEVICE_ATTR(rawchip_mode, 644, yushan_mode_get, yushan_mode_change);

static struct kobject *android_yushan = NULL;


struct clk* spiClk = NULL;
struct clk* spiParentClk = NULL;

int spi_rawchip_probe(struct spi_device *rawchip) {
	
	

	CDBG(" kuei, spi_rawchip_probe\n");
	rawchip_dev = rawchip;
	
	ConfigPinsToSuspend();

	
	yushan_spi_ctrl = kzalloc(sizeof(*yushan_spi_ctrl), GFP_KERNEL);
	if (!yushan_spi_ctrl)
		return -ENOMEM;

	yushan_spi_ctrl->spi = rawchip;

	if (yushan_spi_ctrl->spi == NULL) {
		CDBG(KERN_ERR "kuei, yushan_spi_ctrl->spi == NULL !!!\n");
	}
	
	if(yushan_spi_write_addr == NULL) {
		
		yushan_spi_write_addr = kcalloc(yushan_MAX_ALLOCATE + 3, sizeof(uint8_t), GFP_KERNEL); 
	}
	
	spin_lock_init(&yushan_spi_ctrl->spinlock);
	spin_lock_init(&yushan_int.yushan_spin_lock);
	spi_set_drvdata(rawchip, yushan_spi_ctrl);

	return 0;
}

static int spi_rawchip_suspend(struct spi_device *rawchip, pm_message_t pmsg) {
	CDBG("%s\n", __func__);
	ConfigPinsToSuspend();
	return 0;
}

static int spi_rawchip_resume(struct spi_device *rawchip) {
	CDBG("%s\n", __func__);
	ConfigPinsToResume();
	return 0;
}

static int spi_rawchip_remove(struct spi_device *rawchip) {
	CDBG("%s\n", __func__);
	return 0;
}

static struct spi_driver spi_rawchip = {
	.driver = {
		.name = SPI_RAWCHIP_DEVICENAME,
		.owner = THIS_MODULE,
	},
	.probe = spi_rawchip_probe,
	.suspend = spi_rawchip_suspend,
	.resume = spi_rawchip_resume,
	.remove = spi_rawchip_remove,
};

void ConfigPinsToSuspend()
{
	nmk_config_pins(SUSPEND_GPIOS, ARRAY_SIZE(SUSPEND_GPIOS));
}

void ConfigPinsToResume()
{
	nmk_config_pins(RESUME_GPIOS, ARRAY_SIZE(RESUME_GPIOS));
}

int spi_rawchip_init(void) {
	int ret = 0;
	
	CDBG("\n> kuei, spi_rawchip_init\n");
	ret = spi_register_driver(&spi_rawchip);
	CDBG("kuei,register raw chip, ret = %d\n", ret);
	if (ret < 0) {
		CDBG("kuei,%s:failed to register spi driver(%d) for camera\n", __func__, ret);
		return ret;
	}
	CDBG("< kuei, spi_rawchip_init\n");
	return 1;
}
module_init(spi_rawchip_init);

void Reset_Yushan(void)
{
	uint8_t	bSpiData;
	CDBG("[kuei]%s\n",__func__);
	Yushan_Assert_Reset(0x001F0F10, RESET_MODULE);
	bSpiData =1;
	Yushan_DXO_Sync_Reset_Dereset(bSpiData);
	Yushan_Assert_Reset(0x001F0F10, DERESET_MODULE);
	bSpiData = 0;
	Yushan_DXO_Sync_Reset_Dereset(bSpiData);	
	Yushan_Init_Dxo(&sDxoStruct, 1);
	msleep(10);
	Yushan_sensor_open_init();
}

void Yushan_ISR()
{

	uint8_t		bCurrentInterruptID = 0;
	uint8_t		bAssertOrDeassert=0, bInterruptWord = 0;
	uint32_t	*udwListOfInterrupts;
	uint8_t	bSpiData;
	uint32_t udwSpiBaseIndex;
	uint8_t interrupt_type = 0;

	udwListOfInterrupts	= (uint32_t *) kmalloc(96, GFP_KERNEL);

	
	
	Yushan_Intr_Status_Read((uint8_t *)udwListOfInterrupts, INTERRUPT_PAD_0);
	
	
	Yushan_Intr_Status_Clear((uint8_t *) udwListOfInterrupts);

	
	while (bCurrentInterruptID < (TOTAL_INTERRUPT_COUNT + 1)) {
		bAssertOrDeassert = ((udwListOfInterrupts[bInterruptWord])>>(bCurrentInterruptID%32))&0x01;

		if (bAssertOrDeassert) {
			Yushan_AddnRemoveIDInList((uint8_t)(bCurrentInterruptID+1), udwProtoInterruptList, ADD_INTR_TO_LIST);

			CDBG(" %s:bCurrentInterruptID:%d\n",__func__, bCurrentInterruptID+1);
			switch (bCurrentInterruptID + 1) {
				case EVENT_PDP_EOF_EXECCMD :
					CDBG(" %s:[AF_INT]EVENT_PDP_EOF_EXECCMD\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_PDP_EOF_EXECCMD;
					break;

				case EVENT_DPP_EOF_EXECCMD :
					CDBG(" %s:[AF_INT]EVENT_DPP_EOF_EXECCMD\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_DPP_EOF_EXECCMD;
					break;

				case EVENT_DOP7_EOF_EXECCMD :
					CDBG(" %s:[AF_INT]EVENT_DOP7_EOF_EXECCMD\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_DOP_EOF_EXECCMD;
					break;

				case EVENT_DXODOP7_NEWFRAMEPROC_ACK :
					CDBG(" %s:[AF_INT]EVENT_DXODOP7_NEWFRAMEPROC_ACK\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_NEW_FRAME;
					break;

				case EVENT_CSI2RX_ECC_ERR :
					CDBGE(" %s:[ERR]EVENT_CSI2RX_ECC_ERR\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_CSI2RX_CHKSUM_ERR :
					CDBGE(" %s:[ERR]EVENT_CSI2RX_CHKSUM_ERR\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_CSI2RX_SYNCPULSE_MISSED :
					CDBGE(" %s:[ERR]EVENT_CSI2RX_SYNCPULSE_MISSED\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_DXOPDP_NEWFRAME_ERR :
					SPI_Read(DXO_PDP_BASE_ADDR + DxOPDP_error_code_7_0, 1, &bSpiData);
					CDBGE(" %s:[ERR]EVENT_DXOPDP_NEWFRAME_ERR, error code =%d\n", __func__, bSpiData);
					
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_DXODPP_NEWFRAME_ERR :
					udwSpiBaseIndex = 0x010000;
					SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS, 4, (uint8_t *)(&udwSpiBaseIndex));

					SPI_Read(DXO_DPP_BASE_ADDR + DxODPP_error_code_7_0-0x8000, 1, &bSpiData);
					CDBGE(" %s:[ERR]EVENT_DXODPP_NEWFRAME_ERR, error code =%d\n", __func__, bSpiData);

					udwSpiBaseIndex = 0x08000;
					SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS, 4, (uint8_t *)(&udwSpiBaseIndex));
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_DXODOP7_NEWFRAME_ERR :
					SPI_Read(DXO_DOP_BASE_ADDR + DxODOP_error_code_7_0, 1, &bSpiData);
					CDBGE(" %s:[ERR]EVENT_DXODOP7_NEWFRAME_ERR, error code =%d\n", __func__, bSpiData);
					
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_CSI2TX_SP_ERR :
					CDBGE(" %s:[ERR]EVENT_CSI2TX_SP_ERR\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR_FATAL;
					break;

				case EVENT_CSI2TX_LP_ERR :
					CDBGE(" %s:[ERR]EVENT_CSI2TX_LP_ERR\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_CSI2TX_DATAINDEX_ERR :
					CDBGE(" %s:[ERR]EVENT_CSI2TX_DATAINDEX_ERR\n", __func__);
					interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_SOFT_DL1 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_HARD_DL1 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_EOT_DL1 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_ESC_DL1 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_CTRL_DL1 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_SOFT_DL2 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_HARD_DL2 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_EOT_DL2 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_ESC_DL2 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_CTRL_DL2 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_SOFT_DL3 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_HARD_DL3 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_EOT_DL3 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_ESC_DL3 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_CTRL_DL3:
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_SOFT_DL4 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_SOT_HARD_DL4 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_EOT_DL4:
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_ESC_DL4:
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_PHY_ERR_CTRL_DL4 :
					CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TXPHY_CTRL_ERR_D1 :
					CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TXPHY_CTRL_ERR_D2 :
					CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TXPHY_CTRL_ERR_D3 :
					CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TXPHY_CTRL_ERR_D4 :
					CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_UNMATCHED_IMAGE_SIZE_ERROR :
					CDBGE(" %s:[ERR]EVENT_UNMATCHED_IMAGE_SIZE_ERROR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case PRE_DXO_WRAPPER_PROTOCOL_ERR :
					CDBGE(" %s:[ERR]PRE_DXO_WRAPPER_PROTOCOL_ERR\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case PRE_DXO_WRAPPER_FIFO_OVERFLOW :
					CDBGE(" %s:[ERR]PRE_DXO_WRAPPER_FIFO_OVERFLOW\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_BAD_FRAME_DETECTION :
					CDBGE(" %s:[ERR]EVENT_BAD_FRAME_DETECTION\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TX_DATA_FIFO_OVERFLOW :
					CDBGE(" %s:[ERR]EVENT_TX_DATA_FIFO_OVERFLOW\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TX_INDEX_FIFO_OVERFLOW :
					CDBGE(" %s:[ERR]EVENT_TX_INDEX_FIFO_OVERFLOW\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_CHAR_COLOR_BAR_0_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_0_ERR\n", __func__);
				  
					break;

				case EVENT_RX_CHAR_COLOR_BAR_1_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_1_ERR\n", __func__);
				  
					break;

				case EVENT_RX_CHAR_COLOR_BAR_2_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_2_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_CHAR_COLOR_BAR_3_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_3_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_CHAR_COLOR_BAR_4_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_4_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_CHAR_COLOR_BAR_5_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_5_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_CHAR_COLOR_BAR_6_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_6_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_RX_CHAR_COLOR_BAR_7_ERR :
					CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_7_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_POST_DXO_WRAPPER_PROTOCOL_ERR :
					CDBGE(" %s:[ERR]EVENT_POST_DXO_WRAPPER_PROTOCOL_ERR\n",__func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_POST_DXO_WRAPPER_FIFO_OVERFLOW :
					CDBGE(" %s:[ERR]EVENT_POST_DXO_WRAPPER_FIFO_OVERFLOW\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TX_DATA_UNDERFLOW :
					CDBGE(" %s:[ERR]EVENT_TX_DATA_UNDERFLOW\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;

				case EVENT_TX_INDEX_UNDERFLOW :
					CDBGE(" %s:[ERR]EVENT_TX_INDEX_UNDERFLOW\n", __func__);
					
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
					break;
				case EVENT_DOP7_BOOT:
					CDBG(" %s:[ERR]EVENT_DOP7_BOOT\n", __func__);
					break;
			}
		}
		bCurrentInterruptID++;

		if (interrupt_type & RAWCHIP_INT_TYPE_ERROR) {
			 error_cnt++;
			 if (bCanDoSnapshot) {
			 	 bCanDoSnapshot = false;
			 	 Yushan_Status_Snapshot();
		         }
		}

		if (bCurrentInterruptID%32 == 0)
			bInterruptWord++;
	}

	kfree(udwListOfInterrupts);

	if (gpio_get_value(rawchip_intr0) == 1) {
		atomic_set(&interrupt, 1);
		wake_up(&yushan_int.yushan_wait);
	}
	if (gpio_get_value(rawchip_intr1) == 1) {
		atomic_set(&interrupt2, 1);
		wake_up(&yushan_int.yushan_wait);
	}
}

void Yushan_ISR2(void) 
{

	uint8_t		bCurrentInterruptID = 16;
	uint8_t		bAssertOrDeassert = 0, bInterruptWord = 0;
	uint32_t	*udwListOfInterrupts;
	uint8_t	bSpiData;

	udwListOfInterrupts	= (uint32_t *) kmalloc(96, GFP_KERNEL);

	
	
	Yushan_Intr_Status_Read((uint8_t *)udwListOfInterrupts, INTERRUPT_PAD_1);

#if 1

	
	while(bCurrentInterruptID<21)  
	{		
		bAssertOrDeassert = ((udwListOfInterrupts[bInterruptWord])>>(bCurrentInterruptID%32))&0x01;

		if(bAssertOrDeassert)
		{				
			Yushan_AddnRemoveIDInList((uint8_t)(bCurrentInterruptID+1), udwProtoInterruptList, ADD_INTR_TO_LIST);
#if 1
			CDBG("[CAM] %s:bCurrentInterruptID:%d\n", __func__, bCurrentInterruptID+1);
			switch(bCurrentInterruptID+1)
			{
			case EVENT_DXODOP7_NEWFRAMEPROC_ACK :
				CDBG("[CAM] %s:[AF_INT]EVENT_DXODOP7_NEWFRAMEPROC_ACK\n", __func__);
				break;
			case EVENT_DXODOP7_NEWFRAME_ERR :
				{
					SPI_Read(DXO_DOP_BASE_ADDR + DxODOP_error_code_7_0, 1, &bSpiData);
						CDBG(" %s:[ERR]EVENT_DXODOP7_NEWFRAME_ERR, error code =%d\n",__func__, bSpiData);
					
					break;
				}
			}
#endif
		}			
		bCurrentInterruptID++;

		if(bCurrentInterruptID % 32 == 0)
			bInterruptWord++;			
	}
	
	Yushan_Intr_Status_Clear((uint8_t *) udwListOfInterrupts);
#endif

	kfree(udwListOfInterrupts);
}

void Yushan_ClearInterruptEvent(uint8_t bInterruptID, uint32_t *udwProtoInterruptList)
{
	Yushan_AddnRemoveIDInList(bInterruptID, udwProtoInterruptList, DEL_INTR_FROM_LIST);
}

void Yushan_Dump_Info(void)
{
	
	
	
		
		frame_counter_in_yushan(1);
		
	
	
	
	
#if 0			
			frame_counter_in_yushan(1);
			count++;
			
			if (bIsYushan_Init == true || count == 30)
			{
				Yushan_Status_Snapshot();
				bIsYushan_Init = false;
			}
			else
			{
				frame_counter_in_yushan(1);
			}
#endif
}

void Yushan_Change_Resolition_To_4X(void)
{
	uint8_t bCurrentStreamingMode;
	
	uint8_t  bUpdate_4X_Status;
	
	Yushan_New_Context_Config_t sYushanNewContextConfig;
	Yushan_ImageChar_t snewImageChar;
	
	CDBG("> kuei, Yushan_Change_Resolition_To_4X\n");
	bCurrentStreamingMode = Yushan_GetCurrentStreamingMode();
	if(bCurrentStreamingMode==YUSHAN_FRAME_FORMAT_STILL_MODE)
	{
		CDBG("kuei, Yushan_Change_Resolition_To_4X, Switch to VF mode\n");
		
		sYushanNewContextConfig.bSelectStillVfMode = YUSHAN_FRAME_FORMAT_VF_MODE;
	}
	else
	{
		CDBG("kuei, Yushan_Change_Resolition_To_4X, Switch to STILL mode\n");
		
		sYushanNewContextConfig.bSelectStillVfMode = YUSHAN_FRAME_FORMAT_STILL_MODE;
	}

       if(!bCamPrimarySensorType){
           sYushanNewContextConfig.uwActivePixels 			 = SENSOR_WIDTH_4X_OV5693;
           sYushanNewContextConfig.uwLineBlank					 = LINE_BLANKING_4X_OV5693;
           sYushanNewContextConfig.uwActiveFrameLength  = SENSOR_HEIGHT_4X_OV5693;
           sYushanNewContextConfig.uwPixelFormat 			 = PIXEL_FORMAT_4X;
       }
	else{
           sYushanNewContextConfig.uwActivePixels 			 = SENSOR_WIDTH_4X;
           sYushanNewContextConfig.uwLineBlank					 = LINE_BLANKING_4X;
           sYushanNewContextConfig.uwActiveFrameLength  = SENSOR_HEIGHT_4X;
           sYushanNewContextConfig.uwPixelFormat 			 = PIXEL_FORMAT_4X;
	}
	Yushan_Context_Config_Update(&sYushanNewContextConfig);

	if(!bCamPrimarySensorType){
	    snewImageChar.bImageOrientation  = IMAGE_ORIENTATION_OV5693;
	    snewImageChar.uwXAddrStart		   = IMGCHAR_X_START_4X_OV5693;
	    snewImageChar.uwYAddrStart		   = IMGCHAR_Y_START_4X_OV5693;
	    snewImageChar.uwXAddrEnd		   = IMGCHAR_X_END_4X_OV5693;
	    snewImageChar.uwYAddrEnd		   = IMGCHAR_Y_END_4X_OV5693;
	    snewImageChar.uwXEvenInc		   = IMGCHAR_XEVENINC_4X;
	    snewImageChar.uwXOddInc                    = IMGCHAR_XOddInc_4X;
	    snewImageChar.uwYEvenInc                   = IMGCHAR_YEvenInc_4X;
	    snewImageChar.uwYOddInc	                   = IMGCHAR_YOddInc_4X;
	    snewImageChar.bBinning           = IMGCHAR_BINNING_4X;
	}
	else{
	    snewImageChar.bImageOrientation  = IMAGE_ORIENTATION;
	    snewImageChar.uwXAddrStart		   = IMGCHAR_X_START_4X;
	    snewImageChar.uwYAddrStart		   = IMGCHAR_Y_START_4X;
	    snewImageChar.uwXAddrEnd		   = IMGCHAR_X_END_4X;
	    snewImageChar.uwYAddrEnd		   = IMGCHAR_Y_END_4X;
	    snewImageChar.uwXEvenInc		   = IMGCHAR_XEVENINC_4X;
	    snewImageChar.uwXOddInc                    = IMGCHAR_XOddInc_4X;
	    snewImageChar.uwYEvenInc                   = IMGCHAR_YEvenInc_4X;
	    snewImageChar.uwYOddInc	                   = IMGCHAR_YOddInc_4X;
	    snewImageChar.bBinning           = IMGCHAR_BINNING_4X;
	}
	
	Yushan_Update_SensorParameters(&sGainsExpTime);
	Yushan_Update_ImageChar(&snewImageChar); 
	Yushan_Update_DxoDpp_TuningParameters(&sDxoDppTuning);
	Yushan_Update_DxoDop_TuningParameters(&sDxoDopTuning);
	Yushan_Update_DxoPdp_TuningParameters(&sDxoPdpTuning);
	
	bUpdate_4X_Status = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);
	if (bUpdate_4X_Status) {
		CDBG("\n< kuei, Yushan_Change_Resolition_To_4X, Update success\n");
	} else {
		CDBG("\n< kuei, Yushan_Change_Resolition_To_4X, Update fail\n");
	}	
	CDBG("< kuei, Yushan_Change_Resolition_To_4X\n");
}

void Yushan_Change_Resolition_To_1X(void)
{
       uint8_t bCurrentStreamingMode;
	uint8_t bUpdate_1X_Status;

	Yushan_New_Context_Config_t sYushanNewContextConfig;
	Yushan_ImageChar_t snewImageChar;

	bCurrentStreamingMode = Yushan_GetCurrentStreamingMode();
	printk("> hanker, Yushan_Change_Resolition_To_1X bCurrentStreamingMode %d\n", bCurrentStreamingMode);
	#if 1
	if(bCurrentStreamingMode==YUSHAN_FRAME_FORMAT_STILL_MODE)
	{
		printk("hanker, Yushan_Change_Resolition_To_1X, Switch to VF mode\n");
		
		sYushanNewContextConfig.bSelectStillVfMode    = YUSHAN_FRAME_FORMAT_VF_MODE;
	}
	else
	{
		printk("hanker, Yushan_Change_Resolition_To_1X, Switch to STILL mode\n");
		
		sYushanNewContextConfig.bSelectStillVfMode     = YUSHAN_FRAME_FORMAT_STILL_MODE;
	}
	#else
	sYushanNewContextConfig.bSelectStillVfMode     = YUSHAN_FRAME_FORMAT_NORMAL_MODE;
       #endif
	   
       sYushanNewContextConfig.uwActivePixels 			 = PREVIEW_SENSOR_WIDTH_1X;
	sYushanNewContextConfig.uwLineBlank			 = LINE_BLANK_1X;
	sYushanNewContextConfig.uwActiveFrameLength       = PREVIEW_SENSOR_HEIGHT_1X;
	sYushanNewContextConfig.uwPixelFormat 			 = PIXEL_FORMAT;

	Yushan_Context_Config_Update(&sYushanNewContextConfig);

	snewImageChar.bImageOrientation       = IMAGE_ORIENTATION;
	snewImageChar.uwXAddrStart		   = IMGCHAR_X_START_1X;
	snewImageChar.uwYAddrStart		   = IMGCHAR_Y_START_1X;
	snewImageChar.uwXAddrEnd		   = IMGCHAR_X_END_1X ;
	snewImageChar.uwYAddrEnd		   = IMGCHAR_Y_END_1X ;
	snewImageChar.uwXEvenInc	          = IMGCHAR_XEVENINC;
	snewImageChar.uwXOddInc                   = IMGCHAR_XOddInc;
	snewImageChar.uwYEvenInc                  = IMGCHAR_YEvenInc;
	snewImageChar.uwYOddInc	                   = IMGCHAR_YOddInc;
	snewImageChar.bBinning                        = IMGCHAR_BINNING;

	printk("[CAM] hanker change to normal xEnd %d yEnd %d\n",snewImageChar.uwXAddrEnd,snewImageChar.uwYAddrEnd);

	Yushan_Update_SensorParameters(&sGainsExpTime);
	Yushan_Update_ImageChar(&snewImageChar); 
	Yushan_Update_DxoDpp_TuningParameters(&sDxoDppTuning);
	Yushan_Update_DxoDop_TuningParameters(&sDxoDopTuning);
	Yushan_Update_DxoPdp_TuningParameters(&sDxoPdpTuning);
	
	bUpdate_1X_Status = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);
	if (bUpdate_1X_Status) {
		printk("\n< hanker, Yushan_Change_Resolition_To_1X, Update success\n");
	} else {
		printk("\n< hanker, Yushan_Change_Resolition_To_1X, Update fail\n");
	}	
	printk("< hanker, Yushan_Change_Resolition_To_1X\n");

}

void Yushan_Change_Resolition_To_Normal(void)
{
	uint8_t bCurrentStreamingMode;
	uint8_t bUpdate_Normal_Status;
	
	Yushan_New_Context_Config_t sYushanNewContextConfig;
	Yushan_ImageChar_t snewImageChar;
	
	bCurrentStreamingMode = Yushan_GetCurrentStreamingMode();
	if(bCurrentStreamingMode==YUSHAN_FRAME_FORMAT_STILL_MODE)
	{
		
		sYushanNewContextConfig.bSelectStillVfMode = YUSHAN_FRAME_FORMAT_VF_MODE;
	}
	else
	{
		
		sYushanNewContextConfig.bSelectStillVfMode = YUSHAN_FRAME_FORMAT_STILL_MODE;
	}

	if(isMainCamera	== PRIMARY_CAMERA){
		if(!bCamPrimarySensorType){
		    sYushanNewContextConfig.uwActivePixels 			 = PREVIEW_SENSOR_WIDTH_OV5693;
		    sYushanNewContextConfig.uwLineBlank					 = LINE_BLANK_OV5693;
		    sYushanNewContextConfig.uwActiveFrameLength  = PREVIEW_SENSOR_HEIGHT_OV5693;
		    sYushanNewContextConfig.uwPixelFormat 			 = PIXEL_FORMAT;
		    Yushan_Context_Config_Update(&sYushanNewContextConfig);
	
		    snewImageChar.bImageOrientation  = IMAGE_ORIENTATION_OV5693;
		    snewImageChar.uwXAddrStart		   = 0;
		    snewImageChar.uwYAddrStart		   = 0;
		    snewImageChar.uwXAddrEnd		     = PREVIEW_SENSOR_WIDTH_OV5693  - 1;
		    snewImageChar.uwYAddrEnd		     = PREVIEW_SENSOR_HEIGHT_OV5693 - 1;
		    snewImageChar.uwXEvenInc		     = IMGCHAR_XEVENINC;
		    snewImageChar.uwXOddInc          = IMGCHAR_XOddInc;
		    snewImageChar.uwYEvenInc         = IMGCHAR_YEvenInc;
		    snewImageChar.uwYOddInc	         = IMGCHAR_YOddInc;
		    snewImageChar.bBinning           = IMGCHAR_BINNING;
		}
		else{
		    sYushanNewContextConfig.uwActivePixels 			 = PREVIEW_SENSOR_WIDTH;
		    sYushanNewContextConfig.uwLineBlank					 = LINE_BLANK;
		    sYushanNewContextConfig.uwActiveFrameLength  = PREVIEW_SENSOR_HEIGHT;
		    sYushanNewContextConfig.uwPixelFormat 			 = PIXEL_FORMAT;
		    Yushan_Context_Config_Update(&sYushanNewContextConfig);
	
		    snewImageChar.bImageOrientation  = IMAGE_ORIENTATION;
		    snewImageChar.uwXAddrStart		   = 0;
		    snewImageChar.uwYAddrStart		   = 0;
		    snewImageChar.uwXAddrEnd		     = PREVIEW_SENSOR_WIDTH  - 1;
		    snewImageChar.uwYAddrEnd		     = PREVIEW_SENSOR_HEIGHT - 1;
		    snewImageChar.uwXEvenInc		     = IMGCHAR_XEVENINC;
		    snewImageChar.uwXOddInc          = IMGCHAR_XOddInc;
		    snewImageChar.uwYEvenInc         = IMGCHAR_YEvenInc;
		    snewImageChar.uwYOddInc	         = IMGCHAR_YOddInc;
		    snewImageChar.bBinning           = IMGCHAR_BINNING;
		}	
	}else{
	sYushanNewContextConfig.uwActivePixels 			 = FRONT_PREVIEW_SENSOR_WIDTH;
	sYushanNewContextConfig.uwLineBlank					 = FRONT_LINE_BLANK;
	sYushanNewContextConfig.uwActiveFrameLength  = FRONT_PREVIEW_SENSOR_HEIGHT;
	sYushanNewContextConfig.uwPixelFormat 			 = FRONT_PIXEL_FORMAT;
	Yushan_Context_Config_Update(&sYushanNewContextConfig);

	snewImageChar.bImageOrientation  = FRONT_IMAGE_ORIENTATION;
	snewImageChar.uwXAddrStart		   = 0;
	snewImageChar.uwYAddrStart		   = 0;
	snewImageChar.uwXAddrEnd		     = FRONT_PREVIEW_SENSOR_WIDTH  - 1;
	snewImageChar.uwYAddrEnd		     = FRONT_PREVIEW_SENSOR_HEIGHT - 1;

	snewImageChar.uwXEvenInc		     = FRONT_IMGCHAR_XEVENINC;
	snewImageChar.uwXOddInc          = FRONT_IMGCHAR_XOddInc;
	snewImageChar.uwYEvenInc         = FRONT_IMGCHAR_YEvenInc;
	snewImageChar.uwYOddInc	         = FRONT_IMGCHAR_YOddInc;
	snewImageChar.bBinning           = FRONT_IMGCHAR_BINNING;

	}
	printk("[CAM]change to normal xEnd %d yEnd %d\n",snewImageChar.uwXAddrEnd,snewImageChar.uwYAddrEnd);
	Yushan_Update_SensorParameters(&sGainsExpTime);
	Yushan_Update_ImageChar(&snewImageChar); 
	Yushan_Update_DxoDpp_TuningParameters(&sDxoDppTuning);
	Yushan_Update_DxoDop_TuningParameters(&sDxoDopTuning);
	Yushan_Update_DxoPdp_TuningParameters(&sDxoPdpTuning);
	bUpdate_Normal_Status = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);
	
	if (bUpdate_Normal_Status) {
		CDBG("\n< kuei, Yushan_Change_Resolition_To_Normal, Update success\n");
	} else {
		CDBG("\n< kuei, Yushan_Change_Resolition_To_Normal, Update fail\n");
	}
	
	CDBG("< kuei, Yushan_Change_Resolition_To_Normal\n");
}

void Yushan_Enable_TX(void)
{
	uint32_t udwSpiData = 0;
	udwSpiData = 0x33;
	SPI_Write(YUSHAN_MIPI_TX_ENABLE, 1, (unsigned char *)&udwSpiData);
}

void Yushan_Disable_TX(void)
{
	uint32_t udwSpiData = 0;
	udwSpiData = 0x31;
	SPI_Write(YUSHAN_MIPI_TX_ENABLE, 1, (unsigned char *)&udwSpiData);
}

void Yushan_Init_RawChip()
{
	CDBG("> kuei, Yushan_Init_RawChip");
	#if USE_NEW_YUSHAN_LAUNCH_WAY
		if(!bIsYushan_Init) {
			while (!bYushan_init_function_done) {
				CDBG("kuei, bYushan_init_function_done = %d\n", bYushan_init_function_done);
				msleep(1);
			}
			Yushan_Enable_Tx_HsClock(false);
			Yushan_Enable_Tx_HsClock(true);			
		}
		bIsYushan_Init = true;
	#else
	if(!bIsYushan_Init)
		Yushan_sensor_open_init();
	bIsYushan_Init = true;
	#endif
	CDBG("< kuei, Yushan_Init_RawChip");
}

void Yushan_Power_OFF(void)
{
	unsigned int irq;
	unsigned int nCount = 0;
	CDBGE("> Yushan_Power_OFF\n");
	CDBG(KERN_ERR "> Kuei, Yushan_Power_OFF \n");

	while (!bYushan_init_function_done && nCount < 100) {
		nCount++;
		msleep(10);
	}
#ifndef CONFIG_SENSOR_USE_OV5693
	DisablePwr();
	DisableRst();
#else
	DisableRst();
	mdelay(1);
	DisableExtClk();	
	DisablePwr();
#endif
	gPllLocked = 0;
	bIsYushan_Init = false;	
	bYushan_init_function_done = false;
		
	irq = (unsigned int)gpio_to_irq(RAWCHIP_GPIO_IRQ);
	free_irq(irq, NULL);
	irq = (unsigned int)gpio_to_irq(RAWCHIP_GPIO_IRQ2);
	free_irq(irq, NULL);
	
	if (android_yushan != NULL)
		sysfs_remove_file(android_yushan, &dev_attr_rawchip_mode.attr);
	
	ConfigPinsToSuspend();	
	CDBGE("< Yushan_Power_OFF\n");
	CDBG(KERN_ERR "< Kuei, Yushan_Power_OFF \n");
}

void Yushan_Power_ON(void)
{
	
	
	
	CDBGE("> Yushan_Power_ON\n");
	if (bIsYushan_Init) {
		Yushan_Power_OFF();
		mdelay(1);
	}
	
	ConfigPinsToResume();
	rawchip_enable_spi2();
	
	error_cnt = 0;
        bCanDoSnapshot = true;
	bIsYushan_Init = false;
	bYushan_init_function_done = false;

	CDBG(KERN_ERR "> Kuei, Yushan_Power_ON \n");
	
  mdelay(1);
  EnablePwr();
  mdelay(1);
  EnableExtClk();
  mdelay(1);
  EnableRst();
  mdelay(1);

	yushan_spi_write(0x0008, 0x7f);

	SPI_Read(0x5c04, 4, (uint8_t*)(&check_yushan_id));
	CDBG(KERN_ERR "> kuei, Yushan_common_init, Yushan ID = 0x%x\n", check_yushan_id);

	if (check_yushan_id == 0x02030200) {
		CDBG(KERN_ERR "> kuei, Yushan_common_init, Get correct raw chip ID\n");
		#if USE_NEW_YUSHAN_LAUNCH_WAY
		yushan_open_init_thread();
		#endif
	} else {
		CDBG(KERN_ERR "> kuei, Yushan_common_init, Fail to get raw chip ID\n");
	}

	CDBGE("< Yushan_Power_ON\n");
	CDBG(KERN_ERR "< kuei, Yushan_Power_ON\n");
	
	if(1 == board_mfg_mode()  && camera_times++ < 5){
		printk("delay for fixing MFG first camera fail\n");
		msleep(500);
	}
	
}

void DisablePwr(void) {
	
	mdelay(2);
	gpio_set_value(Power_PIN_1_2V, 0);
	mdelay(6);
	 
	
	gpio_request(Power_PIN_1_8V, NULL);
	gpio_direction_output(Power_PIN_1_8V, 0);
	gpio_free(Power_PIN_1_8V);
}

void EnablePwr(void) {
	
	
	gpio_request(Power_PIN_1_8V, NULL);
	gpio_direction_output(Power_PIN_1_8V, 1);
	gpio_free(Power_PIN_1_8V);
	mdelay(1);
	
	
	gpio_set_value(Power_PIN_1_2V, 1);
}

void EnableExtClk() {
	
	nmk_config_pins(RawChip_Clock_pins_high, ARRAY_SIZE(RawChip_Clock_pins_high));
}

void DisableExtClk() {
	
	nmk_config_pins(RawChip_Clock_pins_low, ARRAY_SIZE(RawChip_Clock_pins_low));
}

void EnableRst() {
	
	gpio_set_value(Yushan_Reset_PIN, 1);
}

void DisableRst() {
	
	gpio_set_value(Yushan_Reset_PIN, 0);
}

struct platform_device *yushan_pdev;
static struct task_struct *init_rawchip_tsk;

#if USE_NEW_YUSHAN_LAUNCH_WAY
static int __init yushan_open_init_thread(void)
{
    
		if (!bIsYushan_Init) {
    	init_rawchip_tsk = kthread_create(Yushan_sensor_open_init_worker, NULL, "rawchip_init_worker");
    	wake_up_process(init_rawchip_tsk);
  	}
    return 0;
}	

static int Yushan_sensor_open_init_worker(void *arg)
{
    if(!bIsYushan_Init)
			Yushan_sensor_open_init();
	
	printk("[CAM]rawchip init done\n");
		bYushan_init_function_done = true;
    return 0;
}
#endif

int Yushan_sensor_open_init(void)
{
	
#if COLOR_BAR	
	int32_t rc = 0;  
	ASIC_Test();
#else	

	#if BYPASS_DXO
	bool_t	bBypassDxoUpload = 1;
	#else
	bool_t	bBypassDxoUpload = 0;
	#endif
	
	Yushan_Version_Info_t sYushanVersionInfo;
	uint8_t			bPixelFormat = RAW10;
  Yushan_SystemStatus_t			sSystemStatus;
	
	uint8_t bStatus;
	uint32_t uWordCount   = 0;

	int32_t rc = 0;  
	
	
	uint32_t		udwIntrMask[] = {0x7DE38E3B,0xFC3C3C7C,0x001B7FFB};

	
	printk("[CAM] Yushan_sensor_open_init start\n");
	if (MIPI_DATA_TYPE_RAW10 == RAW10_DATA_TYPE){
		if(isMainCamera == PRIMARY_CAMERA){
			if(!bCamPrimarySensorType){
			    uWordCount = PREVIEW_SENSOR_WIDTH_OV5693 * 10 / 8;
			}
			else{
			    uWordCount = PREVIEW_SENSOR_WIDTH * 10 / 8;
			}
		}else{
			uWordCount = FRONT_PREVIEW_SENSOR_WIDTH * 10 / 8;
		}
	}

#endif
  	
#if COLOR_BAR
#else

	CDBG("kuei, YUSHAN_VERSION = %d\n", YUSHAN_VERSION);
	#if USE_NEW_YUSHAN_LAUNCH_WAY
	CDBG("kuei, USE_NEW_YUSHAN_LAUNCH_WAY\n");
	#else
	CDBG("kuei, USE_ORIGINAL_YUSHAN_LAUNCH_WAY\n");
	#endif

	
	if(isMainCamera == PRIMARY_CAMERA){
	sInitStruct.bNumberOfLanes		=	DATA_LANE;
	sInitStruct.fpExternalClock		=	EXT_CLOCK;
	sInitStruct.uwPixelFormat		  =	PIXEL_FORMAT;
	}else{
	sInitStruct.bNumberOfLanes		=	FRONT_DATA_LANE;
	sInitStruct.fpExternalClock		=	FRONT_EXT_CLOCK;
	sInitStruct.uwPixelFormat		  =	FRONT_PIXEL_FORMAT;
	}
	
	if ((sInitStruct.uwPixelFormat&0x0F) == 0x0A) {
	  	bPixelFormat = RAW10;
	} else if((sInitStruct.uwPixelFormat&0x0F)==0x08) {
		if(((sInitStruct.uwPixelFormat>>8)&0x0F)==0x08)
				bPixelFormat= RAW8;
		else 
			bPixelFormat = RAW10_8;
	}
#endif
  
  rc = yushan_create_irq();
  if(rc < 0){
  	CDBG("kuei, yushan_create_irq() fail\n");
  } else{
  	CDBG("kuei, yushan_create_irq() success\n");
  }
  	
	rc = yushan_create_irq2();
  if(rc < 0)
  	CDBG("kuei, yushan_create_irq2() fail");

  rawchip_intr0 = RAWCHIP_GPIO_IRQ;
  rawchip_intr1 = RAWCHIP_GPIO_IRQ2;
#if COLOR_BAR	  
#else
	if(isMainCamera == PRIMARY_CAMERA){
	    if(!bCamPrimarySensorType){
	        printk("[CAM]use OV5693 calibration data\n");
	        sDxoStruct.pDxoPdpRamImage[0]= (uint8_t *)yushan_regs_OV5693.pdpcode;
	        sDxoStruct.pDxoDppRamImage[0]= (uint8_t *)yushan_regs_OV5693.dppcode;
	        sDxoStruct.pDxoDopRamImage[0]= (uint8_t *)yushan_regs_OV5693.dopcode;
	        sDxoStruct.pDxoPdpRamImage[1]= (uint8_t *)yushan_regs_OV5693.pdpclib;
	        sDxoStruct.pDxoDppRamImage[1]= (uint8_t *)yushan_regs_OV5693.dppclib;
	        sDxoStruct.pDxoDopRamImage[1]= (uint8_t *)yushan_regs_OV5693.dopclib;

	        sDxoStruct.uwDxoPdpRamImageSize[0]= yushan_regs_OV5693.pdpcode_size;
	        sDxoStruct.uwDxoDppRamImageSize[0]= yushan_regs_OV5693.dppcode_size;
	        sDxoStruct.uwDxoDopRamImageSize[0]= yushan_regs_OV5693.dopcode_size;
	        sDxoStruct.uwDxoPdpRamImageSize[1]= yushan_regs_OV5693.pdpclib_size;
	        sDxoStruct.uwDxoDppRamImageSize[1]= yushan_regs_OV5693.dppclib_size;
	        sDxoStruct.uwDxoDopRamImageSize[1]= yushan_regs_OV5693.dopclib_size;

	        sDxoStruct.uwBaseAddrPdpMicroCode[0] = yushan_regs_OV5693.pdpcode_first_addr;
	        sDxoStruct.uwBaseAddrDppMicroCode[0] = yushan_regs_OV5693.dppcode_first_addr;
	        sDxoStruct.uwBaseAddrDopMicroCode[0] = yushan_regs_OV5693.dopcode_first_addr;
	        sDxoStruct.uwBaseAddrPdpMicroCode[1] = yushan_regs_OV5693.pdpclib_first_addr;
	        sDxoStruct.uwBaseAddrDppMicroCode[1] = yushan_regs_OV5693.dppclib_first_addr;
	        sDxoStruct.uwBaseAddrDopMicroCode[1] = yushan_regs_OV5693.dopclib_first_addr;
	
	        sDxoStruct.uwDxoPdpBootAddr = yushan_regs_OV5693.pdpBootAddr;
	        sDxoStruct.uwDxoDppBootAddr = yushan_regs_OV5693.dppBootAddr;
	        sDxoStruct.uwDxoDopBootAddr = yushan_regs_OV5693.dopBootAddr;

	        sDxoStruct.uwDxoPdpStartAddr = yushan_regs_OV5693.pdpStartAddr;
	        sDxoStruct.uwDxoDppStartAddr = yushan_regs_OV5693.dppStartAddr;
	        sDxoStruct.uwDxoDopStartAddr = yushan_regs_OV5693.dopStartAddr;
	    }
	    else{
	        printk("[CAM]use OV8838 calibration data\n");
	        sDxoStruct.pDxoPdpRamImage[0]= (uint8_t *)yushan_regs.pdpcode;
	        sDxoStruct.pDxoDppRamImage[0]= (uint8_t *)yushan_regs.dppcode;
	        sDxoStruct.pDxoDopRamImage[0]= (uint8_t *)yushan_regs.dopcode;
	        sDxoStruct.pDxoPdpRamImage[1]= (uint8_t *)yushan_regs.pdpclib;
	        sDxoStruct.pDxoDppRamImage[1]= (uint8_t *)yushan_regs.dppclib;
	        sDxoStruct.pDxoDopRamImage[1]= (uint8_t *)yushan_regs.dopclib;

	        sDxoStruct.uwDxoPdpRamImageSize[0]= yushan_regs.pdpcode_size;
	        sDxoStruct.uwDxoDppRamImageSize[0]= yushan_regs.dppcode_size;
	        sDxoStruct.uwDxoDopRamImageSize[0]= yushan_regs.dopcode_size;
	        sDxoStruct.uwDxoPdpRamImageSize[1]= yushan_regs.pdpclib_size;
	        sDxoStruct.uwDxoDppRamImageSize[1]= yushan_regs.dppclib_size;
	        sDxoStruct.uwDxoDopRamImageSize[1]= yushan_regs.dopclib_size;

	        sDxoStruct.uwBaseAddrPdpMicroCode[0] = yushan_regs.pdpcode_first_addr;
	        sDxoStruct.uwBaseAddrDppMicroCode[0] = yushan_regs.dppcode_first_addr;
	        sDxoStruct.uwBaseAddrDopMicroCode[0] = yushan_regs.dopcode_first_addr;
	        sDxoStruct.uwBaseAddrPdpMicroCode[1] = yushan_regs.pdpclib_first_addr;
	        sDxoStruct.uwBaseAddrDppMicroCode[1] = yushan_regs.dppclib_first_addr;
	        sDxoStruct.uwBaseAddrDopMicroCode[1] = yushan_regs.dopclib_first_addr;
	
	        sDxoStruct.uwDxoPdpBootAddr = yushan_regs.pdpBootAddr;
	        sDxoStruct.uwDxoDppBootAddr = yushan_regs.dppBootAddr;
	        sDxoStruct.uwDxoDopBootAddr = yushan_regs.dopBootAddr;

	        sDxoStruct.uwDxoPdpStartAddr = yushan_regs.pdpStartAddr;
	        sDxoStruct.uwDxoDppStartAddr = yushan_regs.dppStartAddr;
	        sDxoStruct.uwDxoDopStartAddr = yushan_regs.dopStartAddr;
	    }
	}else{

	printk("[CAM]use ar0260 calibration data\n");
	sDxoStruct.pDxoPdpRamImage[0]= (uint8_t *)yushan_regs_ar0260.pdpcode;
	sDxoStruct.pDxoDppRamImage[0]= (uint8_t *)yushan_regs_ar0260.dppcode;
	sDxoStruct.pDxoDopRamImage[0]= (uint8_t *)yushan_regs_ar0260.dopcode;
	sDxoStruct.pDxoPdpRamImage[1]= (uint8_t *)yushan_regs_ar0260.pdpclib;
	sDxoStruct.pDxoDppRamImage[1]= (uint8_t *)yushan_regs_ar0260.dppclib;
	sDxoStruct.pDxoDopRamImage[1]= (uint8_t *)yushan_regs_ar0260.dopclib;

	sDxoStruct.uwDxoPdpRamImageSize[0]= yushan_regs_ar0260.pdpcode_size;
	sDxoStruct.uwDxoDppRamImageSize[0]= yushan_regs_ar0260.dppcode_size;
	sDxoStruct.uwDxoDopRamImageSize[0]= yushan_regs_ar0260.dopcode_size;
	sDxoStruct.uwDxoPdpRamImageSize[1]= yushan_regs_ar0260.pdpclib_size;
	sDxoStruct.uwDxoDppRamImageSize[1]= yushan_regs_ar0260.dppclib_size;
	sDxoStruct.uwDxoDopRamImageSize[1]= yushan_regs_ar0260.dopclib_size;

	sDxoStruct.uwBaseAddrPdpMicroCode[0] = yushan_regs_ar0260.pdpcode_first_addr;
	sDxoStruct.uwBaseAddrDppMicroCode[0] = yushan_regs_ar0260.dppcode_first_addr;
	sDxoStruct.uwBaseAddrDopMicroCode[0] = yushan_regs_ar0260.dopcode_first_addr;
	sDxoStruct.uwBaseAddrPdpMicroCode[1] = yushan_regs_ar0260.pdpclib_first_addr;
	sDxoStruct.uwBaseAddrDppMicroCode[1] = yushan_regs_ar0260.dppclib_first_addr;
	sDxoStruct.uwBaseAddrDopMicroCode[1] = yushan_regs_ar0260.dopclib_first_addr;

	sDxoStruct.uwDxoPdpBootAddr = yushan_regs_ar0260.pdpBootAddr;
	sDxoStruct.uwDxoDppBootAddr = yushan_regs_ar0260.dppBootAddr;
	sDxoStruct.uwDxoDopBootAddr = yushan_regs_ar0260.dopBootAddr;

	sDxoStruct.uwDxoPdpStartAddr = yushan_regs_ar0260.pdpStartAddr;
	sDxoStruct.uwDxoDppStartAddr = yushan_regs_ar0260.dppStartAddr;
	sDxoStruct.uwDxoDopStartAddr = yushan_regs_ar0260.dopStartAddr;
	}

	if(isMainCamera == PRIMARY_CAMERA){
		if(!bCamPrimarySensorType){
		    sImageChar.bImageOrientation = IMAGE_ORIENTATION_OV5693;
		    sImageChar.uwXAddrStart		   = 0;
		    sImageChar.uwYAddrStart		   = 0;
		    sImageChar.uwXAddrEnd		     = PREVIEW_SENSOR_WIDTH_OV5693 - 1;
		    sImageChar.uwYAddrEnd		     = PREVIEW_SENSOR_HEIGHT_OV5693 - 1;
		    sImageChar.uwXEvenInc		     = IMGCHAR_XEVENINC;
		    sImageChar.uwXOddInc         = IMGCHAR_XOddInc;
		    sImageChar.uwYEvenInc        = IMGCHAR_YEvenInc;
		    sImageChar.uwYOddInc	       = IMGCHAR_YOddInc;
		    sImageChar.bBinning          = IMGCHAR_BINNING;
		}
		else{
		    sImageChar.bImageOrientation = IMAGE_ORIENTATION;
		    sImageChar.uwXAddrStart		   = 0;
		    sImageChar.uwYAddrStart		   = 0;
		    sImageChar.uwXAddrEnd		     = PREVIEW_SENSOR_WIDTH - 1;
		    sImageChar.uwYAddrEnd		     = PREVIEW_SENSOR_HEIGHT - 1;
		    sImageChar.uwXEvenInc		     = IMGCHAR_XEVENINC;
		    sImageChar.uwXOddInc         = IMGCHAR_XOddInc;
		    sImageChar.uwYEvenInc        = IMGCHAR_YEvenInc;
		    sImageChar.uwYOddInc	       = IMGCHAR_YOddInc;
		    sImageChar.bBinning          = IMGCHAR_BINNING;
		}
	}else{

	sImageChar.bImageOrientation = FRONT_IMAGE_ORIENTATION;
	sImageChar.uwXAddrStart		   = 0;
	sImageChar.uwYAddrStart		   = 0;
	sImageChar.uwXAddrEnd		     = FRONT_PREVIEW_SENSOR_WIDTH  - 1;
	sImageChar.uwYAddrEnd		     = FRONT_PREVIEW_SENSOR_HEIGHT - 1;
	sImageChar.uwXEvenInc		     = FRONT_IMGCHAR_XEVENINC;
	sImageChar.uwXOddInc         = FRONT_IMGCHAR_XOddInc;
	sImageChar.uwYEvenInc        = FRONT_IMGCHAR_YEvenInc;
	sImageChar.uwYOddInc	       = FRONT_IMGCHAR_YOddInc;
	sImageChar.bBinning          = FRONT_IMGCHAR_BINNING;
	}
	printk("[CAM]set camera xEnd %d yEnd %d\n",sImageChar.uwXAddrEnd,sImageChar.uwYAddrEnd);


	memset(sInitStruct.sFrameFormat , 0 , sizeof (Yushan_Frame_Format_t)*15);

	
	if(isMainCamera == PRIMARY_CAMERA){
	    if(!bCamPrimarySensorType){       
	        sInitStruct.bNumberOfLanes				      = DATA_LANE;
	        sInitStruct.uwPixelFormat               = PIXEL_FORMAT;
	        sInitStruct.uwBitRate                   = MIPI_DATA_RATE_OV5693;
	        sInitStruct.fpExternalClock             = EXT_CLOCK;
	        sInitStruct.fpSpiClock                  = SPI_CLOCK;
	        sInitStruct.uwActivePixels				      = PREVIEW_SENSOR_WIDTH_OV5693;
	        sInitStruct.uwLineBlankVf		            = LINE_BLANK_OV5693;
	        sInitStruct.uwLineBlankStill		        = LINE_BLANK_OV5693;
	        sInitStruct.uwLines			                = PREVIEW_SENSOR_HEIGHT_OV5693;
	        sInitStruct.uwFrameBlank		            = FRAME_BLANK_OV5693;
	        sInitStruct.bUseExternalLDO 			      = 1; 
	        sInitStruct.bDxoSettingCmdPerFrame 		  = 1; 
	    }
	    else{
               sInitStruct.bNumberOfLanes				      = DATA_LANE;
	        sInitStruct.uwPixelFormat               = PIXEL_FORMAT;
	        sInitStruct.uwBitRate                   = MIPI_DATA_RATE;
	        sInitStruct.fpExternalClock             = EXT_CLOCK;
	        sInitStruct.fpSpiClock                  = SPI_CLOCK;
	        sInitStruct.uwActivePixels				      = PREVIEW_SENSOR_WIDTH;
	        sInitStruct.uwLineBlankVf		            = LINE_BLANK;
	        sInitStruct.uwLineBlankStill		        = LINE_BLANK;
	        sInitStruct.uwLines			                = PREVIEW_SENSOR_HEIGHT;
	        sInitStruct.uwFrameBlank		            = FRAME_BLANK;
	        sInitStruct.bUseExternalLDO 			      = 1; 
	        sInitStruct.bDxoSettingCmdPerFrame 		  = 1; 
	    }
	}else{

	sInitStruct.bNumberOfLanes				      = FRONT_DATA_LANE;
	sInitStruct.uwPixelFormat               = FRONT_PIXEL_FORMAT;
	sInitStruct.uwBitRate                   = FRONT_MIPI_DATA_RATE;
	sInitStruct.fpExternalClock             = FRONT_EXT_CLOCK;
	sInitStruct.fpSpiClock                  = FRONT_SPI_CLOCK;
	sInitStruct.uwActivePixels				      = FRONT_PREVIEW_SENSOR_WIDTH;
	sInitStruct.uwLineBlankVf		            = FRONT_LINE_BLANK;
	sInitStruct.uwLineBlankStill		        = FRONT_LINE_BLANK;
	sInitStruct.uwLines			                = FRONT_PREVIEW_SENSOR_HEIGHT;
	sInitStruct.uwFrameBlank		            = FRONT_FRAME_BLANK;
	sInitStruct.bUseExternalLDO 			      = 1; 
	sInitStruct.bDxoSettingCmdPerFrame 		  = 1; 
	}

	sInitStruct.sFrameFormat[0].uwWordcount 		   = uWordCount;
	sInitStruct.sFrameFormat[0].bDatatype	  		   = RAW10_DATA_TYPE;
	sInitStruct.sFrameFormat[0].bActiveDatatype 	 = 1;
	sInitStruct.sFrameFormat[0].bSelectStillVfMode = YUSHAN_FRAME_FORMAT_STILL_MODE;

	sInitStruct.sFrameFormat[1].uwWordcount 		   = uWordCount;
	sInitStruct.sFrameFormat[1].bDatatype	  		   = DATA_EMBEDDED_LINE;
	sInitStruct.sFrameFormat[1].bActiveDatatype 	 = 0;
	sInitStruct.sFrameFormat[1].bSelectStillVfMode = YUSHAN_FRAME_FORMAT_NORMAL_MODE;
	
	if(!bCamPrimarySensorType){
	    sInitStruct.sFrameFormat[2].uwWordcount        = SENSOR_WIDTH_4X_OV5693 * 10 / 8;
	}
	else{
	    sInitStruct.sFrameFormat[2].uwWordcount        = SENSOR_WIDTH_4X * 10 / 8;
	}
	sInitStruct.sFrameFormat[2].bActiveDatatype    = 1;
	sInitStruct.sFrameFormat[2].bDatatype	  		   = RAW10_DATA_TYPE;
	sInitStruct.sFrameFormat[2].bSelectStillVfMode = YUSHAN_FRAME_FORMAT_VF_MODE;
	
	if(!bCamPrimarySensorType){
	    sInitStruct.sFrameFormat[3].uwWordcount        = SENSOR_WIDTH_4X_OV5693 * 10 / 8;
	}
	else{
	    sInitStruct.sFrameFormat[3].uwWordcount        = SENSOR_WIDTH_4X * 10 / 8;
	}
	
	sInitStruct.sFrameFormat[3].bActiveDatatype    = 0;
	sInitStruct.sFrameFormat[3].bDatatype	  		   = DATA_EMBEDDED_LINE;
	sInitStruct.sFrameFormat[3].bSelectStillVfMode = YUSHAN_FRAME_FORMAT_NORMAL_MODE;

#if 1
	sInitStruct.sFrameFormat[4].uwWordcount 		   = PREVIEW_SENSOR_WIDTH_1X * 10 / 8;
	sInitStruct.sFrameFormat[4].bDatatype	  		   = RAW10_DATA_TYPE;
	sInitStruct.sFrameFormat[4].bActiveDatatype 	 = 1;
	sInitStruct.sFrameFormat[4].bSelectStillVfMode = YUSHAN_FRAME_FORMAT_NORMAL_MODE;

	sInitStruct.sFrameFormat[5].uwWordcount 		   = PREVIEW_SENSOR_WIDTH_1X * 10 / 8;
	sInitStruct.sFrameFormat[5].bDatatype	  		   = DATA_EMBEDDED_LINE;
	sInitStruct.sFrameFormat[5].bActiveDatatype 	 = 0;
	sInitStruct.sFrameFormat[5].bSelectStillVfMode = YUSHAN_FRAME_FORMAT_NORMAL_MODE;
#endif
	
	sInitStruct.bValidWCEntries = 6;

  

	if(isMainCamera == PRIMARY_CAMERA){
            if(!bCamPrimarySensorType){
                sGainsExpTime.uwAnalogGainCodeGR	= ANALOGGAINCODEGR_OV5693;
                sGainsExpTime.uwAnalogGainCodeR		= ANALOGGAINCODER_OV5693;
                sGainsExpTime.uwAnalogGainCodeB		= ANALOGGAINCODEB_OV5693;
                sGainsExpTime.uwPreDigGainGR		= PREDIGGAINGR_OV5693;
                sGainsExpTime.uwPreDigGainR			= PREDIGGAINR_OV5693;
                sGainsExpTime.uwPreDigGainB			= PREDIGGAINB_OV5693;
                sGainsExpTime.uwExposureTime		= EXPOSURETIME_OV5693;
                sGainsExpTime.bRedGreenRatio		= REDGREENRATIO_OV5693;
                sGainsExpTime.bBlueGreenRatio		= BLUEGREENRATIO_OV5693;

                sDxoDppTuning.bTemporalSmoothing	= DPPTEMPORALSMOOTHING_OV5693;
                sDxoDppTuning.uwFlashPreflashRating = FLASHPREFLASHRATING_OV5693;
                sDxoDppTuning.bFocalInfo			= FOCALINFO_OV5693;
	
                sDxoPdpTuning.bDeadPixelCorrectionLowGain	= DEADPIXELCORRECTIONLOWGAIN_OV5693;
                sDxoPdpTuning.bDeadPixelCorrectionMedGain	= DEADPIXELCORRECTIONMEDGAIN_OV5693;
                sDxoPdpTuning.bDeadPixelCorrectionHiGain	= DEADPIXELCORRECTIONHIGAIN_OV5693;

                sDxoDopTuning.bEstimationMode			= ESTIMATIONMODE_OV5693;
                sDxoDopTuning.bSharpness				= SHARPNESS_OV5693;
                sDxoDopTuning.bDenoisingLowGain			= DENOISINGLOWGAIN_OV5693;
                sDxoDopTuning.bDenoisingMedGain			= DENOISINGMEDGAIN_OV5693;
                sDxoDopTuning.bDenoisingHiGain			= DENOISINGHIGAIN_OV5693;
                sDxoDopTuning.bNoiseVsDetailsLowGain	= NOISEVSDETAILSLOWGAIN_OV5693;
                sDxoDopTuning.bNoiseVsDetailsMedGain	= NOISEVSDETAILSMEDGAIN_OV5693;
                sDxoDopTuning.bNoiseVsDetailsHiGain		= NOISEVSDETAILSHIGAIN_OV5693;
                sDxoDopTuning.bTemporalSmoothing		= DOPTEMPORALSMOOTHING_OV5693;
            }
            else{
                sGainsExpTime.uwAnalogGainCodeGR	= ANALOGGAINCODEGR;
                sGainsExpTime.uwAnalogGainCodeR		= ANALOGGAINCODER;
                sGainsExpTime.uwAnalogGainCodeB		= ANALOGGAINCODEB;
                sGainsExpTime.uwPreDigGainGR		= PREDIGGAINGR;
                sGainsExpTime.uwPreDigGainR			= PREDIGGAINR;
                sGainsExpTime.uwPreDigGainB			= PREDIGGAINB;
                sGainsExpTime.uwExposureTime		= EXPOSURETIME;
                sGainsExpTime.bRedGreenRatio		= REDGREENRATIO;
                sGainsExpTime.bBlueGreenRatio		= BLUEGREENRATIO;

                sDxoDppTuning.bTemporalSmoothing	= DPPTEMPORALSMOOTHING;
                sDxoDppTuning.uwFlashPreflashRating = FLASHPREFLASHRATING;
                sDxoDppTuning.bFocalInfo			= FOCALINFO;
	
                sDxoPdpTuning.bDeadPixelCorrectionLowGain	= DEADPIXELCORRECTIONLOWGAIN;
                sDxoPdpTuning.bDeadPixelCorrectionMedGain	= DEADPIXELCORRECTIONMEDGAIN;
                sDxoPdpTuning.bDeadPixelCorrectionHiGain	= DEADPIXELCORRECTIONHIGAIN;

                sDxoDopTuning.bEstimationMode			= ESTIMATIONMODE;
                sDxoDopTuning.bSharpness				= SHARPNESS;
                sDxoDopTuning.bDenoisingLowGain			= DENOISINGLOWGAIN;
                sDxoDopTuning.bDenoisingMedGain			= DENOISINGMEDGAIN;
                sDxoDopTuning.bDenoisingHiGain			= DENOISINGHIGAIN;
                sDxoDopTuning.bNoiseVsDetailsLowGain	= NOISEVSDETAILSLOWGAIN;
                sDxoDopTuning.bNoiseVsDetailsMedGain	= NOISEVSDETAILSMEDGAIN;
                sDxoDopTuning.bNoiseVsDetailsHiGain		= NOISEVSDETAILSHIGAIN;
                sDxoDopTuning.bTemporalSmoothing		= DOPTEMPORALSMOOTHING;
            }

	}else{
		
	sGainsExpTime.uwAnalogGainCodeGR	= FRONT_ANALOGGAINCODEGR;
	sGainsExpTime.uwAnalogGainCodeR		= FRONT_ANALOGGAINCODER;
	sGainsExpTime.uwAnalogGainCodeB		= FRONT_ANALOGGAINCODEB;
	sGainsExpTime.uwPreDigGainGR		= FRONT_PREDIGGAINGR;
	sGainsExpTime.uwPreDigGainR			= FRONT_PREDIGGAINR;
	sGainsExpTime.uwPreDigGainB			= FRONT_PREDIGGAINB;
	sGainsExpTime.uwExposureTime		= FRONT_EXPOSURETIME;
	sGainsExpTime.bRedGreenRatio		= FRONT_REDGREENRATIO;
	sGainsExpTime.bBlueGreenRatio		= FRONT_BLUEGREENRATIO;

	sDxoDppTuning.bTemporalSmoothing	= FRONT_DPPTEMPORALSMOOTHING;
	sDxoDppTuning.uwFlashPreflashRating = FRONT_FLASHPREFLASHRATING;
	sDxoDppTuning.bFocalInfo			= FRONT_FOCALINFO;
	
	sDxoPdpTuning.bDeadPixelCorrectionLowGain	= FRONT_DEADPIXELCORRECTIONLOWGAIN;
	sDxoPdpTuning.bDeadPixelCorrectionMedGain	= FRONT_DEADPIXELCORRECTIONMEDGAIN;
	sDxoPdpTuning.bDeadPixelCorrectionHiGain	= FRONT_DEADPIXELCORRECTIONHIGAIN;

	sDxoDopTuning.bEstimationMode			= FRONT_ESTIMATIONMODE;
	sDxoDopTuning.bSharpness				= FRONT_SHARPNESS;
	sDxoDopTuning.bDenoisingLowGain			= FRONT_DENOISINGLOWGAIN;
	sDxoDopTuning.bDenoisingMedGain			= FRONT_DENOISINGMEDGAIN;
	sDxoDopTuning.bDenoisingHiGain			= FRONT_DENOISINGHIGAIN;
	sDxoDopTuning.bNoiseVsDetailsLowGain	= FRONT_NOISEVSDETAILSLOWGAIN;
	sDxoDopTuning.bNoiseVsDetailsMedGain	= FRONT_NOISEVSDETAILSMEDGAIN;
	sDxoDopTuning.bNoiseVsDetailsHiGain		= FRONT_NOISEVSDETAILSHIGAIN;
	sDxoDopTuning.bTemporalSmoothing		= FRONT_DOPTEMPORALSMOOTHING;

	}

	gPllLocked = 0;
	CDBG("kuei, Yushan_Init_Clocks\n");
	bStatus=Yushan_Init_Clocks(&sInitStruct, &sSystemStatus, udwIntrMask) ;
	if (bStatus != 1)
	{
		CDBG("kuei, Yushan_common_init, ->->->->->-> Clock Init FAILED <-<-<-<-<-<-\n");
		CDBG("->->->->->-> Clock Init FAILED <-<-<-<-<-<-");
		CDBG("Yushan_common_init Yushan_Init_Clocks=%d\n", bStatus);
    CDBG("Min Value Required %d\n", sSystemStatus.udwDxoConstraintsMinValue);	
		CDBG("Error Code : %d \n",sSystemStatus.bDxoConstraints);
		return FAILURE;
	}
	else
	{
		CDBG("kuei, Yushan_common_init, Clock Init Done\n");
		CDBG("Clock Init Done \n");
	}

	
	gPllLocked = 1;

	CDBG("kuei, Yushan_common_init >>>> Yushan_Init\n");
	CDBG("kuei, sInitStruct.sFrameFormat[1].uwWordcount = %d\n", sInitStruct.sFrameFormat[1].uwWordcount);
	bStatus = Yushan_Init(&sInitStruct);
	CDBG("kuei, Yushan_common_init Yushan_Init = %d\n", bStatus);
#if BYPASS_DXO
		CDBG("kuei, Bypass mode\n");
		Yushan_DXO_DTFilter_Bypass();    
#else
		CDBG("kuei, NOT bypass mode\n");
#endif	

	
	if (bPixelFormat == RAW10_8) {
		Yushan_DCPX_CPX_Enable(); 
	}

	if (bStatus == 0)
	{
		CDBG("kuei, Yushan_common_init, ->->->->->-> Yushan Init FAILED <-<-<-<-<-<-\n");
		return 0;
	}
	else
	{
		CDBG("kuei, Yushan_common_init, Yushan Init success\n");
	}


#if BYPASS_DXO
		CDBG("kuei, Yushan_common_init, Bypass DxO releated init functions \n");		
#else
	#if DxO	
		CDBG("kuei, Yushan_common_init Yushan_Init_Dxo\n");
	
		bStatus= Yushan_Init_Dxo(&sDxoStruct, bBypassDxoUpload);
		CDBG("kuei, Yushan_common_init Yushan_Init_Dxo = %d\n", bStatus);
		if ( bStatus == 1 ) {
			CDBG("kuei, DXO Upload and Init Done\n");
		} else {
			CDBG("kuei, DXO Upload and Init FAILED\n");
			
		}
	
		
		CDBG("[CAM] Yushan_common_init Yushan_Get_Version_Information\n");
	
		bStatus=Yushan_Get_Version_Information(&sYushanVersionInfo );
		#if 1
			CDBG("Yushan_common_init Yushan_Get_Version_Information=%d\n", bStatus);
		
			CDBG("kuei, API Version : %d.%d \n", sYushanVersionInfo.bApiMajorVersion, sYushanVersionInfo.bApiMinorVersion);
			CDBG("kuei, DxO Pdp Version : %x \n", sYushanVersionInfo.udwPdpVersion);
			CDBG("kuei, DxO Dpp Version : %x \n", sYushanVersionInfo.udwDppVersion);
			CDBG("kuei, DxO Dop Version : %x \n", sYushanVersionInfo.udwDopVersion);
			CDBG("kuei, DxO Pdp Calibration Version : %x \n", sYushanVersionInfo.udwPdpCalibrationVersion);
			CDBG("kuei, DxO Dpp Calibration Version : %x \n", sYushanVersionInfo.udwDppCalibrationVersion);
			CDBG("kuei, DxO Dop Calibration Version : %x \n", sYushanVersionInfo.udwDopCalibrationVersion);
		#endif
	#endif
#endif	

	
	#if ENABLE_TEST_PATTERN
		Yushan_PatternGenerator(&sInitStruct, 1, 1);
	#endif
	Yushan_Update_ImageChar(&sImageChar);


#if BYPASS_DXO
#else
	Yushan_Update_SensorParameters(&sGainsExpTime);
	Yushan_Update_DxoDpp_TuningParameters(&sDxoDppTuning);
	Yushan_Update_DxoDop_TuningParameters(&sDxoDopTuning);
	Yushan_Update_DxoPdp_TuningParameters(&sDxoPdpTuning);
	
	bStatus = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);
	
	if (bStatus == 1) {
		CDBG("kuei, Yushan_Update_Commit Done\n");
	}
	else {
		CDBG("kuei, Yushan_Update_Commit FAILED\n");
	}
#endif

#if 0
	bPdpMode = 1; bDppMode = 3; bDopMode = 1;
	bStatus = Yushan_Update_Commit(bPdpMode,bDppMode,bDopMode);
	CDBG("Yushan_common_init ROI, Yushan_Update_Commit = %d\n", bStatus);

	if ( bStatus == 1 ) 
		CDBG("kuei, ROI, DXO Commit Done\n");
	else {
		CDBG("kuei, ROI, DXO Commit FAILED\n");
		
	}
#endif
	printk("[CAM]----**** Start the sensor ****---- \n");
	CDBG("kuei, Yushan_common_init, Start the sensor\n");
#if 0
	
	bSpiData = 0;
	SPI_Write(YUSHAN_SMIA_FM_EOF_INT_EN, 1,  &bSpiData);	
#endif	

		CDBG("kuei, Yushan_sensor_open_init end\n");

	  return bStatus;
#endif

	  return 1;
}

bool_t Yushan_Dxo_Dop_Af_Run(Yushan_AF_ROI_t	*sYushanAfRoi, uint32_t *pAfStatsGreen, uint8_t	bRoiActiveNumber)
{
	uint8_t		bStatus = SUCCESS;
	uint8_t		bPdpMode=0, bDppMode=0, bDopMode=0;

	
	bPdpMode = 1; bDppMode=3; bDopMode = 1;
	
	if (bRoiActiveNumber)
	{
		
		bStatus = Yushan_AF_ROI_Update(&sYushanAfRoi[0], bRoiActiveNumber);

		bStatus = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);

		
		bStatus &= Yushan_WaitForInterruptEvent(EVENT_DXODOP7_NEWFRAMEPROC_ACK, TIME_20MS);
	}

	DumpDOP_Registers();

	return SUCCESS;
}

Yushan_ImageChar_t	sImageChar_context;
bool_t	Yushan_ContextUpdate_Wrapper(Yushan_New_Context_Config_t	*sYushanNewContextConfig)
{
	
	bool_t	bStatus = SUCCESS, bReconfigRequired = 1;
	

CDBG("> kuei, Yushan_ContextUpdate_Wrapper\n");	

	if (bReconfigRequired)
	{	
		CDBG("Reconfiguration starts\n");
		CDBG("kuei, Yushan_ContextUpdate_Wrapper\n");
		bStatus = Yushan_Context_Config_Update(sYushanNewContextConfig);
		sYushanAEContextConfig = (Yushan_New_Context_Config_t*)&sYushanNewContextConfig;
	}
	else
		return SUCCESS;

	
	if(!bCamPrimarySensorType)
	    sImageChar_context.bImageOrientation = IMAGE_ORIENTATION_OV5693;
	else
	    sImageChar_context.bImageOrientation = IMAGE_ORIENTATION;
	sImageChar_context.uwXAddrStart      = 0;
	sImageChar_context.uwYAddrStart      = 0;
	sImageChar_context.uwXEvenInc        = 1;
	sImageChar_context.uwXOddInc         = 1;
	sImageChar_context.uwYEvenInc        = 1;
	sImageChar_context.uwYOddInc         = 1;
	sImageChar_context.bBinning          = 0x11;

	sImageChar_context.uwXAddrEnd = sYushanNewContextConfig->uwActivePixels - 1;
	sImageChar_context.uwYAddrEnd = sYushanNewContextConfig->uwActiveFrameLength -1;

	Yushan_Update_ImageChar(&sImageChar_context);
	bStatus = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);	

	if (bStatus) 
	{
		CDBG("->->->->->-> DXO Commit, Post Context Reconfigration, Done <-<-<-<-<-<-");
	}
	else
	{
		CDBG("->->->->->-> DXO Commit, Post Context Reconfigration, FAILED <-<-<-<-<-<-");
	}
	CDBG("< kuei, Yushan_ContextUpdate_Wrapper\n");

	return bStatus;
}

void Yushan_Write_Exp_Time_Gain(uint16_t yushan_line, uint16_t yushan_gain)
{
	Yushan_GainsExpTime_t sGainsExpTime;


	

	sGainsExpTime.uwAnalogGainCodeGR= yushan_gain;
	sGainsExpTime.uwAnalogGainCodeR=yushan_gain;
	sGainsExpTime.uwAnalogGainCodeB=yushan_gain;

	sGainsExpTime.uwPreDigGainGR= 0x100;
	sGainsExpTime.uwPreDigGainR= 0x100;
	sGainsExpTime.uwPreDigGainB= 0x100;
	
	sGainsExpTime.uwExposureTime= yushan_line * (1304 + 1900) /182400000;
	sGainsExpTime.bRedGreenRatio=0x40;
	sGainsExpTime.bBlueGreenRatio=0x40;

	Yushan_Update_SensorParameters(&sGainsExpTime);	
}

#define MSM_RAWCHIP_NAME "rawchip"
struct platform_device msm_rawchip_device = {
	.name	= "rawchip",
	.dev	= {
		
	},	
};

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

static int msm_rawchip_open(struct inode *inode, struct file *filp)
{
	int rc;

	struct msm_rawchip_device *pgmn_dev = container_of(inode->i_cdev,
		struct msm_rawchip_device, cdev);
	filp->private_data = pgmn_dev;


	

	rc = 0;

	
	

	return rc;
}


#define RX_FRAME_TH 5
uint32_t count = 0;
uint32_t frame_drop_cnt_for_4x = 0;
static bool bBypassIOTCL = false;

static long msm_rawchip_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int rc = 0;
	int misMainCamera=-1;
	struct rawchip_ctrl *raw_dev = filp->private_data;
	rawchip_update_af_params_t update_af_params;
	void __user *argp = (void __user *)arg;
	

	
	if(rawchiplog_enable)
            printk("[CAM]rawchip_ioctl %x +\n",cmd);
	
	
	mutex_lock(&my_wait_lock);
	switch (cmd) {
		case IOCTL_POWER_ON_RAWCHIP:
#if 1 
			if(argp == NULL){
				printk("[CAM]warning: sensor NULL and use main camera for default");
				misMainCamera=0;
			}else if (copy_from_user(&misMainCamera, argp, sizeof(int))) {
					printk(KERN_ERR " %s, ERR_COPY_FROM_USER\n", __func__);
					return -EFAULT;
			}
			if(misMainCamera==0){
				printk("[CAM]-----USE Main Camera-------\n");
				isMainCamera = PRIMARY_CAMERA;
			}else if(misMainCamera==1){
				printk("[CAM]-----USE Front Camera-------\n");
				isMainCamera = SECONDARY_CAMERA;
			}else{
				printk("[CAM]ERROR!! sensor parameter error\n");
			}
#endif
			Yushan_Power_ON();
			break;

		case IOCTL_POWER_OFF_RAWCHIP:
			Yushan_Power_OFF();
			break;

		case IOCTL_INIT_RAWCHIP:
			Yushan_Init_RawChip();
	
			if(isMainCamera == PRIMARY_CAMERA){
				update_af_params.af_params.sYushanAfRoi[0].bXStart = AFROIXSTART;
				update_af_params.af_params.sYushanAfRoi[0].bXEnd = AFROIXEND;
				update_af_params.af_params.sYushanAfRoi[0].bYStart = AFROIYSTART;
				update_af_params.af_params.sYushanAfRoi[0].bYEnd = AFROIYEND;
				update_af_params.af_params.active_number = 1;
			}else{
				update_af_params.af_params.sYushanAfRoi[0].bXStart = FRONT_AFROIXSTART;
				update_af_params.af_params.sYushanAfRoi[0].bXEnd = FRONT_AFROIXEND;
				update_af_params.af_params.sYushanAfRoi[0].bYStart = FRONT_AFROIYSTART;
				update_af_params.af_params.sYushanAfRoi[0].bYEnd = FRONT_AFROIYEND;
				update_af_params.af_params.active_number = 1;
				}
				Yushan_Update_AF_Params(&update_af_params);

			break;

		case IOCTL_ENABLE_YUSHAN_TX:
			
			printk("[CAM] IOCTL_ENABLE_YUSHAN_TX:\n");
			Yushan_Enable_Tx_HsClock(true);
			
			break;
		case IOCTL_DISABLE_YUSHAN_TX:
			
			printk("[CAM] IOCTL_DISABLE_YUSHAN_TX:\n");
			Yushan_Enable_Tx_HsClock(false);
			
			break;

		case IOCTL_DUMP_YUSHAN_REGISTERS:
			
			Yushan_Dump_Info();
			
			break;
		case IOCTL_CHANGE_RESOLUTION_TO_4X:
			
			printk("[CAM]IOCTL_CHANGE_RESOLUTION_TO_4X  : %d\n",bInNormalMode);
			if (!bInNormalMode) {
				rawchip_update_af_params_t update_af_params;
				update_af_params.af_params.sYushanAfRoi[0].bXStart = AFROIXSTART_4X;
				update_af_params.af_params.sYushanAfRoi[0].bXEnd = AFROIXEND_4X;
				update_af_params.af_params.sYushanAfRoi[0].bYStart = AFROIYSTART_4X;
				update_af_params.af_params.sYushanAfRoi[0].bYEnd = AFROIYEND_4X;
				update_af_params.af_params.active_number = 1;
				Yushan_Update_AF_Params(&update_af_params);
				
				CDBG("\n> kuei, IOCTL_CHANGE_RESOLUTION_TO_4X:\n");
				Yushan_Change_Resolition_To_4X();			
				CDBG("< kuei, IOCTL_CHANGE_RESOLUTION_TO_4X:\n");
				bInNormalMode = true;
				frame_drop_cnt_for_4x = 0;
			}
			
			break;
			
		case IOCTL_CHANGE_RESOLUTION_TO_NORMAL:
			printk("[CAM]IOCTL_CHANGE_RESOLUTION_TO_NORMAL : %d\n",bInNormalMode);
			if (bInNormalMode) {
#if 1 
				
				CDBG("> kuei, IOCTL_CHANGE_RESOLUTION_TO_NORMAL:\n");
					rawchip_update_af_params_t update_af_params;

					if(isMainCamera == PRIMARY_CAMERA){
						update_af_params.af_params.sYushanAfRoi[0].bXStart = AFROIXSTART;
						update_af_params.af_params.sYushanAfRoi[0].bXEnd = AFROIXEND;
						update_af_params.af_params.sYushanAfRoi[0].bYStart = AFROIYSTART;
						update_af_params.af_params.sYushanAfRoi[0].bYEnd = AFROIYEND;
						update_af_params.af_params.active_number = 1;
					}else{
						update_af_params.af_params.sYushanAfRoi[0].bXStart = FRONT_AFROIXSTART;
						update_af_params.af_params.sYushanAfRoi[0].bXEnd = FRONT_AFROIXEND;
						update_af_params.af_params.sYushanAfRoi[0].bYStart = FRONT_AFROIYSTART;
						update_af_params.af_params.sYushanAfRoi[0].bYEnd = FRONT_AFROIYEND;
						update_af_params.af_params.active_number = 1;
					}

				Yushan_Update_AF_Params(&update_af_params);
				Yushan_Change_Resolition_To_Normal();
				CDBG("< kuei, IOCTL_CHANGE_RESOLUTION_TO_NORMAL:\n");
				
				bInNormalMode = false;
#endif
			}
			break;

		case RAWCHIP_IOCTL_GET_INT:
			if(!bIsYushan_Init) break;
			
			CDBG(", kuei, RAWCHIP_IOCTL_GET_INT\n");
			rawchip_get_interrupt(raw_dev, argp);
			
			break;
		case RAWCHIP_IOCTL_GET_AF_STATUS:
			if(!bIsYushan_Init) break;
			
			CDBG("RAWCHIP_IOCTL_GET_AF_STATUS\n");
			rawchip_get_af_status(raw_dev, argp);
			
			break;
		case RAWCHIP_IOCTL_UPDATE_AEC_AWB:
			if(!bIsYushan_Init) break;
			
			CDBG("RAWCHIP_IOCTL_UPDATE_AEC\n");
			rawchip_update_aec_awb_params(raw_dev, argp);
			
			break;
		case RAWCHIP_IOCTL_UPDATE_AF:
			if(!bIsYushan_Init) break;
			
			CDBG("RAWCHIP_IOCTL_UPDATE_AF\n");
			rawchip_update_af_params(raw_dev, argp);
			
			break;
		case RAWCHIP_IOCTL_UPDATE_3A:
			
			if (bBypassIOTCL) {
				frame_drop_cnt_for_4x++;
			}
			if(!bIsYushan_Init || bBypassIOTCL) {
				if (frame_drop_cnt_for_4x < 60) {
					break;
				}
			}
			
			CDBG("RAWCHIP_IOCTL_UPDATE_3A\n");
			rawchip_update_3a_params(raw_dev, argp);
			
			break;

		case IOCTL_CHANGE_RAWCHIP_LOG_LEVEL:
			CDBG("IOCTL_CHANGE_RAWCHIP_LOG_LEVEL\n");
			rawchip_update_debug_level(raw_dev, argp);
			break;

		case IOCTL_CHANGE_RESOLUTION_TO_1X:
			printk("[CAM]IOCTL_CHANGE_RESOLUTION_TO_1X ++\n");
		       rawchip_update_af_params_t update_af_params;
			
                         if(isMainCamera == PRIMARY_CAMERA){
						update_af_params.af_params.sYushanAfRoi[0].bXStart = AFROIXSTART;
						update_af_params.af_params.sYushanAfRoi[0].bXEnd = AFROIXEND;
						update_af_params.af_params.sYushanAfRoi[0].bYStart = AFROIYSTART;
						update_af_params.af_params.sYushanAfRoi[0].bYEnd = AFROIYEND;
						update_af_params.af_params.active_number = 1;
                         }else{
						update_af_params.af_params.sYushanAfRoi[0].bXStart = FRONT_AFROIXSTART;
						update_af_params.af_params.sYushanAfRoi[0].bXEnd = FRONT_AFROIXEND;
						update_af_params.af_params.sYushanAfRoi[0].bYStart = FRONT_AFROIYSTART;
						update_af_params.af_params.sYushanAfRoi[0].bYEnd = FRONT_AFROIYEND;
						update_af_params.af_params.active_number = 1;
                         }
                         Yushan_Update_AF_Params(&update_af_params);
                         Yushan_Change_Resolition_To_1X();
                        
                         bInNormalMode = true;
			
			printk("[CAM]IOCTL_CHANGE_RESOLUTION_TO_1X --\n");
			break;
			
		default:
			
			break;
	};
	mutex_unlock(&my_wait_lock);
	
	if(rawchiplog_enable)
            printk("[CAM]rawchip_ioctl-\n");
	
	return rc;
}

static  const struct  file_operations msm_rawchip_fops = {
	.owner	  = THIS_MODULE,		
	.open	   = msm_rawchip_open,
	
	.unlocked_ioctl = msm_rawchip_ioctl,
	.poll  = rawchip_fops_poll,
};

static struct class *msm_rawchip_class = NULL;
static dev_t msm_rawchip_devno;
static struct msm_rawchip_device *msm_rawchip_device_p;

static unsigned int rawchip_fops_poll(struct file *filp,
	struct poll_table_struct *pll_table)
{
	int rc = 0;
	unsigned long flags;
		
	

	poll_wait(filp, &yushan_int.yushan_wait, pll_table);

	spin_lock_irqsave(&yushan_int.yushan_spin_lock, flags);
	if (atomic_read(&interrupt) || atomic_read(&interrupt2)) {
		atomic_set(&interrupt, 0);
		atomic_set(&interrupt2, 0);
		rc = POLLIN | POLLRDNORM;
	}
	spin_unlock_irqrestore(&yushan_int.yushan_spin_lock, flags);
	

	return rc;
}

struct msm_rawchip_device *__msm_rawchip_init(struct platform_device *pdev)
{
	struct msm_rawchip_device *pgmn_dev;

	pgmn_dev = kzalloc(sizeof(struct msm_rawchip_device), GFP_ATOMIC);
	if (!pgmn_dev) {
		CDBG("%s:%d]no mem\n", __func__, __LINE__);
		return NULL;
	}
	

	mutex_init(&pgmn_dev->lock);

	pgmn_dev->pdev = pdev;
#if 0
	msm_rawchip_q_init("evt_q", &pgmn_dev->evt_q);
	msm_rawchip_q_init("output_rtn_q", &pgmn_dev->output_rtn_q);
	msm_rawchip_q_init("output_buf_q", &pgmn_dev->output_buf_q);
	msm_rawchip_q_init("input_rtn_q", &pgmn_dev->input_rtn_q);
	msm_rawchip_q_init("input_buf_q", &pgmn_dev->input_buf_q);
#endif

	return pgmn_dev;
}

static int msm_rawchip_init(struct platform_device *pdev)
{
	int rc = -1;
	struct device *dev;

	CDBG("> kuei, msm_rawchip_init\n");
	CDBG("%s:%d]\n", __func__, __LINE__);

	msm_rawchip_device_p = __msm_rawchip_init(pdev);
	if (msm_rawchip_device_p == NULL) {
		CDBG("> kuei, msm_rawchip_init, initialization failed\n");
		CDBG("%s: initialization failed\n", __func__);
		goto fail;
	}
	else
	{
		CDBG("> kuei, msm_rawchip_init, initialization success\n");
	}

	rc = alloc_chrdev_region(&msm_rawchip_devno, 0, 1, MSM_RAWCHIP_NAME);
	if (rc < 0) {
		CDBG("> kuei, msm_rawchip_init, failed to allocate chrdev\n");
		CDBG("%s: failed to allocate chrdev\n", __func__);
		goto fail_1;
	}
	else
	{
		CDBG("> kuei, msm_rawchip_init, allocate chrdev success\n");
	}

	if (!msm_rawchip_class) {
		msm_rawchip_class = class_create(THIS_MODULE, MSM_RAWCHIP_NAME);
		if (IS_ERR(msm_rawchip_class)) {
			CDBG("> kuei, msm_rawchip_init, create device class failed\n");
			rc = PTR_ERR(msm_rawchip_class);
			CDBG("%s: create device class failed\n",
				__func__);
			goto fail_2;
		}
		else
		{
			CDBG("> kuei, msm_rawchip_init, create device class success\n");
		}
	}

	dev = device_create(msm_rawchip_class, NULL,
		MKDEV(MAJOR(msm_rawchip_devno), MINOR(msm_rawchip_devno)), NULL,
		"%s%d", MSM_RAWCHIP_NAME, 0);

	if (IS_ERR(dev)) {
		CDBG("> kuei, msm_rawchip_init, error creating device\n");
		CDBG("%s: error creating device\n", __func__);
		rc = -ENODEV;
		goto fail_3;
	}
	else
	{
		CDBG("> kuei, msm_rawchip_init, creating device success\n");
	}

	cdev_init(&msm_rawchip_device_p->cdev, &msm_rawchip_fops);
	msm_rawchip_device_p->cdev.owner = THIS_MODULE;
	msm_rawchip_device_p->cdev.ops   =
		(const struct file_operations *) &msm_rawchip_fops;
	rc = cdev_add(&msm_rawchip_device_p->cdev, msm_rawchip_devno, 1);
	if (rc < 0) {
		CDBG("> kuei, msm_rawchip_init, error adding cdev\n");
		CDBG("%s: error adding cdev\n", __func__);
		rc = -ENODEV;
		goto fail_4;
	}
	else
	{
		CDBG("> kuei, msm_rawchip_init, adding cdev success\n");
	}

	CDBG("< kuei, %s %s: success\n", __func__, MSM_RAWCHIP_NAME);

	return rc;

fail_4:
	device_destroy(msm_rawchip_class, msm_rawchip_devno);

fail_3:
	class_destroy(msm_rawchip_class);

fail_2:
	unregister_chrdev_region(msm_rawchip_devno, 1);

fail_1:
	

fail:
	return rc;
}

static void msm_rawchip_exit(void)
{
CDBG("> kuei, msm_rawchip_exit\n");
	cdev_del(&msm_rawchip_device_p->cdev);
	device_destroy(msm_rawchip_class, msm_rawchip_devno);
	class_destroy(msm_rawchip_class);
	unregister_chrdev_region(msm_rawchip_devno, 1);
}

static int __msm_rawchip_probe(struct platform_device *pdev)
{
	int rc;
	int retval = 0;

	
       struct dentry *camera_dir;
	struct dentry *file;

       camera_dir = debugfs_create_dir("camera", NULL);
	if (IS_ERR_OR_NULL(camera_dir))
		return;
	

CDBG("> kuei, __msm_rawchip_probe\n");

	rawchipCtrl = kzalloc(sizeof(struct rawchip_ctrl), GFP_ATOMIC);
	if (!rawchipCtrl) {
		pr_err("%s: could not allocate mem for rawchip_dev\n", __func__);
		return -ENOMEM;
	}
	
	
	yushan_pdev = pdev;
	rc = msm_rawchip_init(pdev);
	
	mutex_init(&rawchipCtrl->raw_ioctl_get_lock);
	mutex_init(&rawchipCtrl->raw_ioctl_update_lock);
	mutex_init(&my_wait_lock);
	#if USE_NEW_YUSHAN_LAUNCH_WAY
	#endif
	retval = device_create_file(&pdev->dev, &dev_attr_rawchip_mode);
	if(retval){
	     CDBG("< dev_create_file error rawchip_mode\n");
	}

       CDBG("< kuei, __msm_rawchip_probe\n");

	
       file = debugfs_create_bool("rawchiplog_ioctl", S_IWUGO | S_IRUGO,
				   camera_dir,
				   &rawchiplog_enable);
	if (IS_ERR_OR_NULL(file))
		goto error;
	

	return rc;
error:
	if (!IS_ERR_OR_NULL(camera_dir))
		debugfs_remove_recursive(camera_dir);
}

static int __msm_rawchip_remove(struct platform_device *pdev)
{
	CDBG("> kuei, __msm_rawchip_remove\n");
	if(yushan_spi_write_addr != NULL) {
		
		kfree(yushan_spi_write_addr);
	}
	mutex_destroy(&rawchipCtrl->raw_ioctl_get_lock);
	mutex_destroy(&rawchipCtrl->raw_ioctl_update_lock);
	mutex_destroy(&my_wait_lock);
	#if USE_NEW_YUSHAN_LAUNCH_WAY
	
	#endif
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

CDBG("\n> kuei, msm_rawchip_driver_init\n");
	
	rc = platform_driver_register(&msm_rawchip_driver);
CDBG("< kuei, msm_rawchip_driver_init\n");
	
	return rc;
}

static void __exit msm_rawchip_driver_exit(void)
{
	CDBG("> kuei, msm_rawchip_driver_exit\n");
	platform_driver_unregister(&msm_rawchip_driver);
	CDBG("< kuei, msm_rawchip_driver_exit\n");
}

MODULE_DESCRIPTION("msm rawchip driver");
MODULE_VERSION("msm rawchip 0.1");

module_init(msm_rawchip_driver_init);
module_exit(msm_rawchip_driver_exit);

static int
yushan_spi_sync_write_then_read(uint8_t *txbuf,
                                size_t n_tx,
	                              uint8_t *rxbuf,
	                              size_t n_rx) {
	struct spi_transfer	rx_t = {
		.tx_buf = txbuf,
		.rx_buf		= rxbuf,
		.len		= n_rx, 
		};
	struct spi_message	m;

	spi_message_init(&m);
	spi_message_add_tail(&rx_t, &m);

	return spi_sync(yushan_spi_ctrl->spi, &m); 
}

int yushan_spi_read(uint16_t reg, uint8_t *rval) {
	int rc = 0;
	uint8_t rx[6];

	rx[0] = 0x60;
	rx[1] = (reg & 0xff00) >> 8;
	rx[2] = reg & 0x00ff;
	rx[3] = 0x61;
	rx[4] = 0;

	rc = yushan_spi_sync_write_then_read(&rx[0],
	                                     3,
		                                   &rx[3],
		                                   2);

	if (rc >= 0)
		
		*rval = rx[4];
	else 
		*rval = 0;

	return rc;
}

int SPI_Read( uint16_t uwIndex , uint16_t uwCount , uint8_t * pData) {
  uint16_t reg;
  uint8_t i, val, rc;
  val=0;

  for (i=0; i<uwCount; i++)
  {
  	  reg = uwIndex+i;
	  rc = rawchip_spi_read_2B1B(reg,&val);
	  if (rc==0)
	  {
	  	  *(pData+i)=val;
		
		  if(logSPI)
			  CDBG("kuei,%s 0x%x[%d]=0x%x SPI_Read OK",__func__, uwIndex, i, *(pData+i));		  
	  }
	  else
	  {
			CDBG(KERN_ERR "< kuei, kuei,%s 0x%x[%d]=0x%x SPI_Read Fail",__func__, uwIndex, i, *(pData+i));
	  	  CDBG("kuei,%s 0x%x[%d]=0x%x SPI_Read Fail",__func__, uwIndex, i, *(pData+i));
	  	  break;
	  }
  }

  if(rc==0)
    return SUCCESS;
  else

  	return FAILURE;
}

static void yushan_spi_complete(void *arg) {
	complete(arg);
}

static int yushan_spi_transaction(struct spi_message *msg) {
	DECLARE_COMPLETION_ONSTACK(yushan_done);
	int status;

	msg->complete = yushan_spi_complete;
	msg->context = &yushan_done;

	spin_lock_irq(&yushan_spi_ctrl->spinlock);
	if (yushan_spi_ctrl->spi == NULL)
	{
		status = -ESHUTDOWN;
	}
	else
	{
		status = spi_async(yushan_spi_ctrl->spi, msg);
	}
	spin_unlock_irq(&yushan_spi_ctrl->spinlock);

	if (status == 0) {
		
		wait_for_completion_timeout(&yushan_done, msecs_to_jiffies(1000));
		status = msg->status;
		if (status == 0)
			status = msg->actual_length;
	}
	return status;
}

static int yushan_spi_sync_write_once(uint8_t *tbuf, uint8_t *wbuf)
{
	struct spi_message	m;

	struct spi_transfer tx_addr = {
		.tx_buf	= tbuf,
		.len = 4,
	};
	spi_message_init(&m);
	spi_message_add_tail(&tx_addr, &m);   
	return yushan_spi_transaction(&m);
}

int yushan_spi_write(uint16_t reg, uint8_t val)
{
	uint8_t tx[4];
	tx[0] = 0x60;
	tx[1] = (reg & 0xff00) >> 8;
	tx[2] = reg & 0x00ff;
	tx[3] = val;

	mutex_lock(&spi_rw_lock);
	yushan_spi_sync_write_once(&tx[0], NULL);
	mutex_unlock(&spi_rw_lock);

	return 0;
}

int SPI_Write( uint16_t uwIndex , uint16_t uwCount , uint8_t * pData) {
  uint16_t reg,i;
  uint8_t val, rc;
  val = 0;
  
	if (gPllLocked && uwCount > 32)
	{
		Yushan_spi_write_table(uwIndex, uwCount, pData);
		return SUCCESS;
	}
	else
	{
	  for (i = 0; i < uwCount; i++) {
			reg = uwIndex+i;
			rc = yushan_spi_write(reg,*(pData+i));
			if (rc == 0) {
				if(logSPI)
					CDBG("[DxO]%s 0x%x[%d]=0x%x SPI_Write OK\n",__func__, uwIndex, i, *(pData+i)); 
			} else {
					CDBG("kuei,%s 0x%x[%d]=0x%x SPI_Write Fail",__func__, uwIndex, i, *(pData+i));
				break;
			}
		}
		
	  if (rc == 0)
	    return SUCCESS;
	  else
	  	return FAILURE;
	}
}

static int32_t Yushan_spi_write_table(
	uint16_t uwIndex , uint16_t uwCount , uint8_t *pData)
{
	int i, status;
	struct spi_message	m;
	struct spi_transfer	tx_addr;
	uint16_t transferedIndex = 0;

	if (!yushan_spi_write_addr) {
		CDBG("Error allocating memory retrying num:%d\n", uwCount);
		return FAILURE;
	}

	mutex_lock(&spi_rw_lock);
	while (transferedIndex < uwCount) {
		spi_message_init(&m);
		memset(&tx_addr, 0, sizeof(struct spi_transfer));

		yushan_spi_write_addr[0] = 0x60;
		yushan_spi_write_addr[1] = ((uwIndex+transferedIndex) & 0xff00) >> 8;
		yushan_spi_write_addr[2] = (uwIndex+transferedIndex) & 0x00ff;

		for (i = 0; (i < yushan_MAX_ALLOCATE && transferedIndex < uwCount); i++, transferedIndex++)
		{
			
			yushan_spi_write_addr[i + 3] = *(pData+i);
		}

		tx_addr.tx_buf = yushan_spi_write_addr;
		tx_addr.len = i+3;
		
		
		spi_message_add_tail(&tx_addr, &m);
		status = yushan_spi_transaction(&m);
		if (status != 0) {
			
			mutex_unlock(&spi_rw_lock);
			return FAILURE;
		}
		else
		{
			CDBG("Yushan_spi_write_table success \n");
		}
	}
	mutex_unlock(&spi_rw_lock);
	return SUCCESS;
}

int rawchip_spi_write(unsigned char addr, unsigned char data)
{
	unsigned char buffer[2];
	int rc;
	
	CDBG("> kuei,  rawchip_spi_write addr = 0x%x, data = 0x%x\n", addr, data);

	if (!rawchip_dev)
		return 0;

	mutex_lock(&spi_rw_lock);
	rawchip_dev->bits_per_word = 16;
	buffer[0] = addr;
	buffer[1] = data;
	rc = spi_write(rawchip_dev, buffer, 2);
	
	mutex_unlock(&spi_rw_lock);
	return 1;
}

int rawchip_spi_write_2B1B(uint16_t addr, unsigned char data)
{
	unsigned char buffer[4];
	int rc;

	if (!rawchip_dev)
		return 0;
	mutex_lock(&spi_rw_lock);

	CDBG("> kuei,  rawchip_spi_write_2B1B addr = 0x%x, data = 0x%x\n", addr, data);

	rawchip_dev->bits_per_word = 8;
	buffer[0] = 0x60;
	buffer[1] = (addr & 0xff00) >> 8;
	buffer[2] = addr & 0x00ff;
	buffer[3] = data;
	rc = spi_write(rawchip_dev, buffer, 4);
	mutex_unlock(&spi_rw_lock);
	return 1;
}

int rawchip_spi_read_2B1B(uint16_t addr, unsigned char* data)
{
	unsigned char buffer[4], tx_buf[20],rx_buf[20];
	int rc;

	if (!rawchip_dev)
		return 0;

	mutex_lock(&spi_rw_lock);
	rawchip_dev->bits_per_word = 8;
	buffer[0] = 0x60;
	buffer[1] = (addr & 0xff00) >> 8;
	buffer[2] = addr & 0x00ff;

	rc = spi_write(rawchip_dev, buffer, 3);

	tx_buf[0] = 0x61;
	tx_buf[1] = 0x00;

	rx_buf[0] = 0x00;
	rx_buf[1] = 0x00;

	rc = spi_write_and_read(rawchip_dev, tx_buf, rx_buf, 2);
	*data=rx_buf[1];
	mutex_unlock(&spi_rw_lock);
	
	return 0;
}

int rawchip_spi_read_2B2B(uint16_t addr, uint16_t* data)
{
	unsigned char buffer[4], tx_buf[2],rx_buf[3];
	int rc;

	if (!rawchip_dev)
		return 0;

	mutex_lock(&spi_rw_lock);
	rawchip_dev->bits_per_word = 8;
	buffer[0] = 0x60;
	buffer[1] = (addr & 0xff00) >> 8;
	buffer[2] = addr & 0x00ff;
	
	rc = spi_write(rawchip_dev, buffer, 3);

	tx_buf[0] = 0x61;
	tx_buf[1] = 0x00;

	rx_buf[0] = 0x00;
	rx_buf[1] = 0x00;
	rx_buf[2] = 0x00;

	rc = spi_write_and_read(rawchip_dev, tx_buf, rx_buf, 3);
	*data=rx_buf[1];
	if(rc!=0)
		CDBG("kuei,rawchip_spi_read_2B2B---, rc=%d\n", rc);
	mutex_unlock(&spi_rw_lock);
	return 1;
}

void Yushan_Function_Tester(void)
{
	uint32_t check_yushan_id;

	CDBG("> kuei, Yushan_Function_Tester\n");

	SPI_Read(0x5c04, 4, (uint8_t*)(&check_yushan_id));
	CDBG(KERN_ERR "> kuei, Yushan_Test_ChipStatus, Yushan ID = 0x%x\n", check_yushan_id);
	if (check_yushan_id == 0x02030200)
	{
		CDBG(KERN_ERR "> kuei, Yushan_Test_ChipStatus, Get correct raw chip ID\n");
	}	
	else
	{
		CDBG(KERN_ERR "> kuei, Yushan_Test_ChipStatus, Fail to get raw chip ID\n");
	}

	
	
	
	Yushan_sensor_open_init();

	CDBG("< kuei, Yushan_Function_Tester\n");
}

void Yushan_Interrupt_Tester(void)
{
	CDBG("> kuei, Yushan_Interrupt_Tester\n");

	CDBG("> kuei, Read previous ISR state\n");
	Yushan_ISR();
	CDBG("< kuei, Read previous ISR state\n");

	CDBG("> kuei, Yushan_Interrupt_Tester, verify interrupt 1\n");
	
	msleep(1000);
	CDBG("> kuei, Yushan_Interrupt_Tester, Enable CSI2RX interrupt\n");
	yushan_spi_write(0x0c14, 0x0f); 
	msleep(1000);
	
	CDBG("> kuei, Yushan_Interrupt_Tester, Force to signal CSI2RX\n");
	yushan_spi_write(0x0c0c, 0x0f); 

	Yushan_ISR();

	msleep(1000);
	yushan_spi_write(0x0c08, 0x0f);	
	CDBG("> kuei, Yushan_Interrupt_Tester, Clear interrupt\n");
	CDBG("> kuei, Yushan_Interrupt_Tester, verify interrupt 1 done\n");
	
	yushan_spi_write(0x1030, 0x01); 
	msleep(1000);
	yushan_spi_write(0x0c14, 0x0f); 
	msleep(1000);
	yushan_spi_write(0x0c0c, 0x0f); 
	msleep(1000);
	yushan_spi_write(0x0c08, 0x0f); 
	
	CDBG("< kuei, Yushan_Interrupt_Tester\n");
}

int Yushan_sensor_open_init_testing(void)
{
	
	
	
	
	
	
	
	
	
	
	
	int RawFormat = RAW10;
	int bStatus;
	Yushan_Init_Struct_t	 m_sInitStruct;
	Yushan_SystemStatus_t	 sSystemStatus;
	uint32_t		udwIntrMask[] = {0x00130C30, 0x00000000, 0x00030000};
	
	m_sInitStruct.bNumberOfLanes = 2; 
	m_sInitStruct.uwBitRate = 844; 
	m_sInitStruct.fpExternalClock = 0x133333; 
	m_sInitStruct.fpSpiClock = 0x140000; 
	m_sInitStruct.bUseExternalLDO = 1; 
	m_sInitStruct.bDxoSettingCmdPerFrame = 1; 
	m_sInitStruct.uwLineBlankVf = 0; 
	m_sInitStruct.uwActivePixels = 2608; 
	m_sInitStruct.uwLineBlankStill = 2738; 
	m_sInitStruct.uwLines = 1960; 
	m_sInitStruct.uwFrameBlank = 2082; 

	CDBG("> kuei, Yushan_sensor_open_init_testing\n");
	
	memset(m_sInitStruct.sFrameFormat , 0 , sizeof (Yushan_Frame_Format_t)*1); 
	if (RawFormat == RAW10) { 
		
		m_sInitStruct.uwPixelFormat = PIXEL_FORMAT; 
		m_sInitStruct.sFrameFormat[0].bDatatype = RAW10_DATA_TYPE; 
		m_sInitStruct.sFrameFormat[0].uwWordcount = (uint16_t) (m_sInitStruct.uwActivePixels*10/8);
	 
	} else if (RawFormat == RAW8) { 
		
		m_sInitStruct.uwPixelFormat = 0x0808; 
		m_sInitStruct.sFrameFormat[0].bDatatype = 0x2a; 
		m_sInitStruct.sFrameFormat[0].uwWordcount = m_sInitStruct.uwActivePixels; 
	} else if (RawFormat == RAW10_8) { 
		
		m_sInitStruct.uwPixelFormat = 0x0A08; 
		m_sInitStruct.sFrameFormat[0].bDatatype = 0x30; 
		m_sInitStruct.sFrameFormat[0].uwWordcount = m_sInitStruct.uwActivePixels; 
	} 
	m_sInitStruct.sFrameFormat[0].bActiveDatatype=1; 
	m_sInitStruct.sFrameFormat[0].bSelectStillVfMode=YUSHAN_FRAME_FORMAT_STILL_MODE; 
	m_sInitStruct.bValidWCEntries = 1;
	
	memset(&sSystemStatus, 0, sizeof(sSystemStatus)); 
	
	
	
	
	
	
	CDBG("> kuei, Yushan_Init_Clocks\n");
	bStatus=Yushan_Init_Clocks(&m_sInitStruct, &sSystemStatus, udwIntrMask) ; 
	CDBG("< kuei, Yushan_Init_Clocks\n");
	if ( bStatus == 0 ) { 
		
		CDBG("kuei, Clock Init Failed\n"); 
		return 0; 
	} 
	
	
	CDBG("> kuei, Yushan_Init\n");
	bStatus=Yushan_Init(&m_sInitStruct) ; 
	CDBG("< kuei, Yushan_Init\n");
	if ( bStatus == 0 ) { 
		CDBG("kuei, Yushan Init FAILED\n");
		
		return 0; 
	}
	
	
	if(RawFormat==RAW10_8) 
		Yushan_DCPX_CPX_Enable(); 
	
	
	
	
	
	
	
	Yushan_DXO_Lecci_Bypass(); 
	
	
	
	
  CDBG("< kuei, Yushan_sensor_open_init_testing\n");
	return 1;
}

void Yushan_Init_Test(void)
{
	CDBG("[ChenC]%s\n",__func__);
#if 0
	Yushan_Assert_Reset(0x001F0F10, RESET_MODULE);
	bSpiData =1;
	Yushan_DXO_Sync_Reset_Dereset(bSpiData);
	Yushan_Assert_Reset(0x001F0F10, DERESET_MODULE);
	bSpiData = 0;
	Yushan_DXO_Sync_Reset_Dereset(bSpiData);	
	Yushan_Init_Dxo(&sDxoStruct, 1);
	msleep(10);
#endif

CDBG("> kuei, msm_rawchip_ioctl, >> Yushan_sensor_open_init\n");
	Yushan_sensor_open_init();
CDBG("> kuei, msm_rawchip_ioctl, << Yushan_sensor_open_init\n");

CDBG("> kuei, msm_rawchip_ioctl, >> Yushan_ContextUpdate_Wrapper\n");
	Yushan_ContextUpdate_Wrapper(&sYushan4E1PreviewContextConfig);
CDBG("> kuei, msm_rawchip_ioctl, << Yushan_ContextUpdate_Wrapper\n");
}

static int rawchip_get_interrupt(struct rawchip_ctrl *raw_dev, void __user *arg)
{
	int rc = 0;
	struct rawchip_stats_event_ctrl se;
	int timeout;
	uint8_t interrupt_type;

	CDBG("%s\n", __func__);

	if (copy_from_user(&se, arg,
			sizeof(struct rawchip_stats_event_ctrl))) {
		CDBG(" %s, ERR_COPY_FROM_USER\n", __func__);
		rc = -EFAULT;
		goto end;
	}

	timeout = (int)se.timeout_ms;

	CDBG(" %s: timeout %d\n", __func__, timeout);

	interrupt_type = Yushan_parse_interrupt();
	se.type = 10;
	se.length = sizeof(interrupt_type);
	if (copy_to_user((void *)(se.data),
			&interrupt_type,
			se.length)) {
			CDBG(" %s, ERR_COPY_TO_USER 1\n", __func__);
		rc = -EFAULT;
		goto end;
	}

	if (copy_to_user((void *)arg, &se, sizeof(se))) {
		CDBG(" %s, ERR_COPY_TO_USER 2\n", __func__);
		rc = -EFAULT;
		goto end;
	}
end:
	return rc;
}

static int rawchip_get_af_status(struct rawchip_ctrl *raw_dev, void __user *arg)
{
	int rc = 0;
	struct rawchip_stats_event_ctrl se;
	int timeout;
	uint32_t pAfStatsGreen[20];

	CDBG("%s\n", __func__);

	if (copy_from_user(&se, arg,
			sizeof(struct rawchip_stats_event_ctrl))) {
		CDBG(" %s, ERR_COPY_FROM_USER\n", __func__);
		rc = -EFAULT;
		goto end;
	}

	timeout = (int)se.timeout_ms;

	CDBG(" %s: timeout %d\n", __func__, timeout);

	rc = Yushan_get_AFSU(pAfStatsGreen);
	if (rc < 0) {
		CDBG(" %s, Yushan_get_AFSU failed\n", __func__);
		rc = -EFAULT;
		goto end;
	}
	se.type = 5;
	se.length = sizeof(pAfStatsGreen);

	if (copy_to_user((void *)(se.data),
			pAfStatsGreen,
			se.length)) {
			CDBG(" %s, ERR_COPY_TO_USER 1\n", __func__);
		rc = -EFAULT;
		goto end;
	}

	if (copy_to_user((void *)arg, &se, sizeof(se))) {
		CDBG(" %s, ERR_COPY_TO_USER 2\n", __func__);
		rc = -EFAULT;
		goto end;
	}

end:
	return rc;
}

static int rawchip_update_aec_awb_params(struct rawchip_ctrl *raw_dev, void __user *arg)
{
	struct rawchip_stats_event_ctrl se;
	rawchip_update_aec_awb_params_t *update_aec_awb_params;

	CDBG("%s\n", __func__);
	if (copy_from_user(&se, arg,
			sizeof(struct rawchip_stats_event_ctrl))) {
		CDBG(" %s, ERR_COPY_FROM_USER\n", __func__);
		return -EFAULT;
	}

	update_aec_awb_params = kmalloc(se.length, GFP_ATOMIC);
	if (!update_aec_awb_params) {
		CDBG(" %s %d: kmalloc failed\n", __func__,
			__LINE__);
		return -ENOMEM;
	}
	if (copy_from_user(update_aec_awb_params,
		(void __user *)(se.data),
		se.length)) {
		CDBG(" %s %d: copy_from_user failed\n", __func__,
			__LINE__);
		kfree(update_aec_awb_params);
		return -EFAULT;
	}

	if(isMainCamera == PRIMARY_CAMERA){
		update_aec_awb_params->aec_params.gain = update_aec_awb_params->aec_params.gain / 2;
			if (update_aec_awb_params->aec_params.gain >= 256)
				update_aec_awb_params->aec_params.gain = 255;
	}else {
		if (update_aec_awb_params->aec_params.gain >= 512)
			update_aec_awb_params->aec_params.gain = 511;
	}
		
	CDBG("%s gain=%d line=%d\n", __func__,
		update_aec_awb_params->aec_params.gain, update_aec_awb_params->aec_params.line);
	CDBG("%s rg_ratio=%d bg_ratio=%d\n", __func__,
		update_aec_awb_params->awb_params.rg_ratio, update_aec_awb_params->awb_params.bg_ratio);

	Yushan_Update_AEC_AWB_Params(update_aec_awb_params);

	kfree(update_aec_awb_params);
	return 0;
}

static int rawchip_update_af_params(struct rawchip_ctrl *raw_dev, void __user *arg)
{
	struct rawchip_stats_event_ctrl se;
	rawchip_update_af_params_t *update_af_params;

	CDBG("%s\n", __func__);
	if (copy_from_user(&se, arg,
			sizeof(struct rawchip_stats_event_ctrl))) {
		CDBG(" %s, ERR_COPY_FROM_USER\n", __func__);
		return -EFAULT;
	}

	update_af_params = kmalloc(se.length, GFP_ATOMIC);
	if (!update_af_params) {
		CDBG(" %s %d: kmalloc failed\n", __func__,
			__LINE__);
		return -ENOMEM;
	}
	if (copy_from_user(update_af_params,
		(void __user *)(se.data),
		se.length)) {
		CDBG(" %s %d: copy_from_user failed\n", __func__,
			__LINE__);
		kfree(update_af_params);
		return -EFAULT;
	}

	if (update_af_params->af_params.active_number > 0) {
	nROI_Number = update_af_params->af_params.active_number;
	
	CDBG("active_number=%d\n", update_af_params->af_params.active_number);
	CDBG("sYushanAfRoi[0] %d %d %d %d\n",
		update_af_params->af_params.sYushanAfRoi[0].bXStart,
		update_af_params->af_params.sYushanAfRoi[0].bXEnd,
		update_af_params->af_params.sYushanAfRoi[0].bYStart,
		update_af_params->af_params.sYushanAfRoi[0].bYEnd);

	Yushan_Update_AF_Params(update_af_params);
	}

	kfree(update_af_params);
	return 0;
}

static int rawchip_update_debug_level(struct rawchip_ctrl *raw_dev, void __user *arg)
{
	struct rawchip_stats_event_ctrl se;

	CDBG("%s\n", __func__);
	if (copy_from_user(&se, 
		                 arg,
			               sizeof(struct rawchip_stats_event_ctrl))) {
		CDBG(" %s, ERR_COPY_FROM_USER\n", __func__);
		return -EFAULT;
	}
	
	bShowHTCMsg = false;	
	
	
	
	
	
	
	
	CDBG("se.logLevel = %d", se.logLevel);
	
	if (se.logLevel & 0x100) {
		bShowHTCMsg = true;
	}
	if (se.logLevel & 0x2) {
		bBypassIOTCL = false;
	}
	if (se.logLevel & 0x1) {
		bBypassIOTCL = true;
	}
	return 0;
}

static int rawchip_update_3a_params(struct rawchip_ctrl *raw_dev, void __user *arg)
{
	struct rawchip_stats_event_ctrl se;
	rawchip_newframe_ack_enable_t  *enable_newframe_ack;

	CDBG("%s\n", __func__);
	if (copy_from_user(&se, arg,
			sizeof(struct rawchip_stats_event_ctrl))) {
		CDBG(" %s, ERR_COPY_FROM_USER\n", __func__);
		return -EFAULT;
	}

	enable_newframe_ack = kmalloc(se.length, GFP_ATOMIC);
	if (!enable_newframe_ack) {
		CDBG(" %s %d: kmalloc failed\n", __func__,
			__LINE__);
		return -ENOMEM;
	}
	if (copy_from_user(enable_newframe_ack,
		(void __user *)(se.data),
		se.length)) {
		CDBG(" %s %d: copy_from_user failed\n", __func__,
			__LINE__);
		kfree(enable_newframe_ack);
		return -EFAULT;
	}

	CDBG("enable_newframe_ack=%d\n", *enable_newframe_ack);
	Yushan_Update_3A_Params(*enable_newframe_ack);
	CDBG("rawchip_update_3a_params done\n");

	kfree(enable_newframe_ack);
	return 0;
}

uint8_t Yushan_parse_interrupt(void)
{

	uint8_t		bCurrentInterruptID = 0;
	uint8_t		bAssertOrDeassert = 0, bInterruptWord = 0;
	uint32_t	*udwListOfInterrupts;
	uint8_t	bSpiData;
	uint32_t udwSpiBaseIndex;
	uint8_t interrupt_type = 0;


	udwListOfInterrupts	= kmalloc(96, GFP_KERNEL);

	
	
	Yushan_Intr_Status_Read((uint8_t *)udwListOfInterrupts, INTERRUPT_PAD_0);

	
	Yushan_Intr_Status_Clear((uint8_t *)udwListOfInterrupts);

	
	while (bCurrentInterruptID < (TOTAL_INTERRUPT_COUNT + 1)) {
		bAssertOrDeassert = ((udwListOfInterrupts[bInterruptWord])>>(bCurrentInterruptID%32))&0x01;

		if (bAssertOrDeassert && interrupt_err_count < 10) {
			CDBG(" %s:bCurrentInterruptID:%d\n", __func__, bCurrentInterruptID+1);
			switch (bCurrentInterruptID+1) {
			case EVENT_PDP_EOF_EXECCMD :
				CDBG(" %s:[AF_INT]EVENT_PDP_EOF_EXECCMD\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_PDP_EOF_EXECCMD;
				break;

			case EVENT_DPP_EOF_EXECCMD :
				CDBG(" %s:[AF_INT]EVENT_DPP_EOF_EXECCMD\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_DPP_EOF_EXECCMD;
				break;

			case EVENT_DOP7_EOF_EXECCMD :
				CDBG(" %s:[AF_INT]EVENT_DOP7_EOF_EXECCMD\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_DOP_EOF_EXECCMD;
				break;

			case EVENT_DXODOP7_NEWFRAMEPROC_ACK :
				CDBG(" %s:[AF_INT]EVENT_DXODOP7_NEWFRAMEPROC_ACK\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_NEW_FRAME;
				break;

			case EVENT_CSI2RX_ECC_ERR :
				CDBGE(" %s:[ERR]EVENT_CSI2RX_ECC_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_CSI2RX_CHKSUM_ERR :
				CDBGE(" %s:[ERR]EVENT_CSI2RX_CHKSUM_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_CSI2RX_SYNCPULSE_MISSED :
				CDBGE(" %s:[ERR]EVENT_CSI2RX_SYNCPULSE_MISSED\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_DXOPDP_NEWFRAME_ERR :
				SPI_Read(DXO_PDP_BASE_ADDR + DxOPDP_error_code_7_0, 1, &bSpiData);
				CDBGE(" %s:[ERR]EVENT_DXOPDP_NEWFRAME_ERR, error code =%d\n", __func__, bSpiData);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_DXODPP_NEWFRAME_ERR :
				udwSpiBaseIndex = 0x010000;
				SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS, 4, (uint8_t *)(&udwSpiBaseIndex));

				SPI_Read(DXO_DPP_BASE_ADDR + DxODPP_error_code_7_0-0x8000, 1, &bSpiData);
				CDBGE(" %s:[ERR]EVENT_DXODPP_NEWFRAME_ERR, error code =%d\n", __func__, bSpiData);

				udwSpiBaseIndex = 0x08000;
				SPI_Write(YUSHAN_HOST_IF_SPI_BASE_ADDRESS, 4, (uint8_t *)(&udwSpiBaseIndex));
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_DXODOP7_NEWFRAME_ERR :
				SPI_Read(DXO_DOP_BASE_ADDR + DxODOP_error_code_7_0, 1, &bSpiData);
				CDBGE(" %s:[ERR]EVENT_DXODOP7_NEWFRAME_ERR, error code =%d\n", __func__, bSpiData);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_CSI2TX_SP_ERR :
				CDBGE(" %s:[ERR]EVENT_CSI2TX_SP_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR_FATAL;
				break;

			case EVENT_CSI2TX_LP_ERR :
				CDBGE(" %s:[ERR]EVENT_CSI2TX_LP_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_CSI2TX_DATAINDEX_ERR :
				CDBGE(" %s:[ERR]EVENT_CSI2TX_DATAINDEX_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_SOFT_DL1 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_HARD_DL1 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_EOT_DL1 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_ESC_DL1 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_CTRL_DL1 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_SOFT_DL2 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_HARD_DL2 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_EOT_DL2 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_ESC_DL2 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_CTRL_DL2 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_SOFT_DL3 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_HARD_DL3 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_EOT_DL3 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_ESC_DL3 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_CTRL_DL3:
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_SOFT_DL4 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_SOFT_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_SOT_HARD_DL4 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_SOT_HARD_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_EOT_DL4:
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_EOT_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_ESC_DL4:
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_ESC_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_PHY_ERR_CTRL_DL4 :
				CDBGE(" %s:[ERR]EVENT_RX_PHY_ERR_CTRL_DL4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TXPHY_CTRL_ERR_D1 :
				CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D1\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TXPHY_CTRL_ERR_D2 :
				CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D2\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TXPHY_CTRL_ERR_D3 :
				CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D3\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TXPHY_CTRL_ERR_D4 :
				CDBGE(" %s:[ERR]EVENT_TXPHY_CTRL_ERR_D4\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_UNMATCHED_IMAGE_SIZE_ERROR :
				CDBGE(" %s:[ERR]EVENT_UNMATCHED_IMAGE_SIZE_ERROR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case PRE_DXO_WRAPPER_PROTOCOL_ERR :
				CDBGE(" %s:[ERR]PRE_DXO_WRAPPER_PROTOCOL_ERR\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case PRE_DXO_WRAPPER_FIFO_OVERFLOW :
				CDBGE(" %s:[ERR]PRE_DXO_WRAPPER_FIFO_OVERFLOW\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_BAD_FRAME_DETECTION :
				CDBGE(" %s:[ERR]EVENT_BAD_FRAME_DETECTION\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TX_DATA_FIFO_OVERFLOW :
				CDBGE(" %s:[ERR]EVENT_TX_DATA_FIFO_OVERFLOW\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TX_INDEX_FIFO_OVERFLOW :
				CDBGE(" %s:[ERR]EVENT_TX_INDEX_FIFO_OVERFLOW\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_CHAR_COLOR_BAR_0_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_0_ERR\n", __func__);
				
				break;

			case EVENT_RX_CHAR_COLOR_BAR_1_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_1_ERR\n", __func__);
				
				break;

			case EVENT_RX_CHAR_COLOR_BAR_2_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_2_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_CHAR_COLOR_BAR_3_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_3_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_CHAR_COLOR_BAR_4_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_4_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_CHAR_COLOR_BAR_5_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_5_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_CHAR_COLOR_BAR_6_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_6_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_RX_CHAR_COLOR_BAR_7_ERR :
				CDBGE(" %s:[ERR]EVENT_RX_CHAR_COLOR_BAR_7_ERR\n", __func__);
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_POST_DXO_WRAPPER_PROTOCOL_ERR :
				CDBGE(" %s:[ERR]EVENT_POST_DXO_WRAPPER_PROTOCOL_ERR\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_POST_DXO_WRAPPER_FIFO_OVERFLOW :
				CDBGE(" %s:[ERR]EVENT_POST_DXO_WRAPPER_FIFO_OVERFLOW\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TX_DATA_UNDERFLOW :
				CDBGE(" %s:[ERR]EVENT_TX_DATA_UNDERFLOW\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			case EVENT_TX_INDEX_UNDERFLOW :
				CDBGE(" %s:[ERR]EVENT_TX_INDEX_UNDERFLOW\n", __func__);
				
				interrupt_type |= RAWCHIP_INT_TYPE_ERROR;
				break;

			}
		}
		bCurrentInterruptID++;

		if (bCurrentInterruptID%32 == 0)
			bInterruptWord++;
	}

	kfree(udwListOfInterrupts);

	if (gpio_get_value(rawchip_intr0) == 1) {
		atomic_set(&interrupt, 1);
		wake_up(&yushan_int.yushan_wait);
	}
	if (gpio_get_value(rawchip_intr1) == 1) {
		atomic_set(&interrupt2, 1);
		wake_up(&yushan_int.yushan_wait);
	}

	if (interrupt_type & RAWCHIP_INT_TYPE_ERROR) {
		error_cnt++;
		if (bCanDoSnapshot) {
		    bCanDoSnapshot = false;
		    Yushan_Status_Snapshot();
	        }
	}

	if ((interrupt_type & RAWCHIP_INT_TYPE_ERROR) && interrupt_err_count <= 10) {
		interrupt_err_count++;
	}

	return interrupt_type;
}

int Yushan_get_AFSU(uint32_t *pAfStatsGreen)
{

	uint8_t		bStatus = SUCCESS;
	uint16_t frameIdx = 0;

	CDBG(" nROI_Number = %d\n", nROI_Number);
	bStatus = Yushan_Read_AF_Statistics(pAfStatsGreen, nROI_Number, &frameIdx); 
	
	if (bStatus == FAILURE) {
		CDBG(" Get AFSU statistic data fail\n");
		return -1;
	}
	CDBG(" GET_AFSU:frameIdx: %d G:%d, R:%d, B:%d, confi:%d\n",
		frameIdx, pAfStatsGreen[0], pAfStatsGreen[1], pAfStatsGreen[2], pAfStatsGreen[3]);
	return 0;
}
int cnt = 0;

int Yushan_Update_AEC_AWB_Params(rawchip_update_aec_awb_params_t *update_aec_awb_params)
{
	uint8_t		bStatus = SUCCESS;
	Yushan_GainsExpTime_t sGainsExpTime;

	CDBG("kuei, Yushan_Update_AEC_AWB_Params 0\n");

	
	
	
	
	
	sGainsExpTime.uwAnalogGainCodeGR = update_aec_awb_params->aec_params.gain;
	sGainsExpTime.uwAnalogGainCodeR = update_aec_awb_params->aec_params.gain;
	sGainsExpTime.uwAnalogGainCodeB = update_aec_awb_params->aec_params.gain;

	if(isMainCamera == PRIMARY_CAMERA){
	    if(!bCamPrimarySensorType){
	        sGainsExpTime.uwPreDigGainGR		= PREDIGGAINGR_OV5693;
	        sGainsExpTime.uwPreDigGainR			= PREDIGGAINR_OV5693;
	        sGainsExpTime.uwPreDigGainB			= PREDIGGAINB_OV5693;
	    }
	    else{
	        sGainsExpTime.uwPreDigGainGR		= PREDIGGAINGR;
	        sGainsExpTime.uwPreDigGainR			= PREDIGGAINR;
	        sGainsExpTime.uwPreDigGainB			= PREDIGGAINB;
	    }

	}else{
	sGainsExpTime.uwPreDigGainGR		= FRONT_PREDIGGAINGR;
	sGainsExpTime.uwPreDigGainR			= FRONT_PREDIGGAINR;
	sGainsExpTime.uwPreDigGainB			= FRONT_PREDIGGAINB;
		
	}

	sGainsExpTime.uwExposureTime = (uint16_t)((19*update_aec_awb_params->aec_params.line/1000));
	sGainsExpTime.bRedGreenRatio = update_aec_awb_params->awb_params.rg_ratio;
	sGainsExpTime.bBlueGreenRatio = update_aec_awb_params->awb_params.bg_ratio;
		
	CDBG("kuei, Yushan_Update_AEC_AWB_Params update_aec_awb_params->aec_params.line = %d\n", update_aec_awb_params->aec_params.line);
	CDBG("kuei, Yushan_Update_AEC_AWB_Params 1\n");
#if 0
	if (sGainsExpTime.bRedGreenRatio == 0)
		sGainsExpTime.bRedGreenRatio = 0x40;
	if (sGainsExpTime.bBlueGreenRatio == 0)
		sGainsExpTime.bBlueGreenRatio = 0x40;
#endif

	CDBG(" uwExposureTime: %d\n", sGainsExpTime.uwExposureTime);
	bStatus = Yushan_Update_SensorParameters(&sGainsExpTime);

	return (bStatus == SUCCESS) ? 0 : -1;
}

int Yushan_Update_AF_Params(rawchip_update_af_params_t *update_af_params)
{
	uint8_t bStatus = SUCCESS;
	
	if (update_af_params->af_params.active_number > 0) {
		CDBG("Yushan_Update_AF_Paramsm active_number=%d\n", update_af_params->af_params.active_number);
	bStatus = Yushan_AF_ROI_Update(&update_af_params->af_params.sYushanAfRoi[0],
		update_af_params->af_params.active_number);
	nROI_Number = update_af_params->af_params.active_number;
	}
	return (bStatus == SUCCESS) ? 0 : -1;
}

int Yushan_Update_3A_Params(rawchip_newframe_ack_enable_t enable_newframe_ack)
{
	
	uint8_t bStatus = SUCCESS;

	uint32_t		enableIntrMask[]  = {0x7DF38E3B,0xFC3C3C7C,0x001B7FFB};
	uint32_t		disableIntrMask[] = {0x7DE38E3B,0xFC3C3C7C,0x001B7FFB};

	if (enable_newframe_ack == RAWCHIP_NEWFRAME_ACK_ENABLE)
		Yushan_Intr_Enable((uint8_t *)enableIntrMask);
	else if (enable_newframe_ack == RAWCHIP_NEWFRAME_ACK_DISABLE)
		Yushan_Intr_Enable((uint8_t *)disableIntrMask);

	bStatus = Yushan_Update_Commit(PDPMode,DPPMode,DOPMode);
	if (bStatus == SUCCESS){
		CDBG("kuei, Yushan_Update_3A_Params, success\n");
	}
	else{
		CDBG("kuei, Yushan_Update_3A_Params, fail\n");
	}
	return (bStatus == SUCCESS) ? 0 : -1;
	return 0;
}
