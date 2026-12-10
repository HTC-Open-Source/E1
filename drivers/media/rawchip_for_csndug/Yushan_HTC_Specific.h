#ifndef _YUSHAN_Dump_Data_H_
#define _YUSHAN_Dump_Data_H_

#include "Yushan_Platform_Specific.h"
#include "yushan_registermap.h"
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <asm/uaccess.h>
#include <linux/module.h> 
#include <linux/kernel.h>
#include <linux/io.h>

#ifdef __cplusplus
extern "C"{
#endif   

void Yushan_Dump_BB_IPP_Register(void);
void SPI_Tester(void);
void DumpPDP_Registers(void);
void DumpDPP_Registers(void);
void DumpDOP_Registers(void);
void DumpSIARegs(void);
void Yushan_dump_all_register(void);
void ASIC_Test(void);

#define DUMP_FRAME_CNT 10
#define IPP_START_ADDR 0xA0254800
#define IPP_END_ADDR   0xA02549D8

#ifdef __cplusplus
}
#endif   

#endif 
