/*
 * Copyright (C) ST-Ericsson SA 2010
 * Author: Jean-Philippe FASSINO <jean-philippe.fassino@stericsson.com> for ST-Ericsson.
 * License terms: GNU General Public License (GPL) version 2.
 */
#ifndef __INC_CM_OSAL_H
#define __INC_CM_OSAL_H

#include <cm/inc/cm_type.h>
#include <cm/engine/communication/inc/communication_type.h>
#include <cm/engine/component/inc/instance.h>

typedef t_uint8 t_nmf_trace_channel;

typedef t_uint32 t_nmf_osal_sync_handle;

typedef t_uint32 t_nmf_osal_sem_handle;

typedef t_uint8 t_nmf_osal_sync_error;
#define SYNC_ERROR_TIMEOUT      ((t_nmf_osal_sync_error)-1)
#define SYNC_OK                 ((t_nmf_osal_sync_error)0)
#define SEM_TIMEOUT_NORMAL      3000
#define SEM_TIMEOUT_DEBUG       300000

struct osal_debug_operations {
	void (*component_create)(t_component_instance *component);
	void (*component_destroy)(t_component_instance *component);
	void (*domain_create)(t_cm_domain_id id);
	void (*domain_destroy)(t_cm_domain_id id);
};

extern struct osal_debug_operations osal_debug_ops;


PUBLIC void OSAL_PostDfc(
        t_nmf_mpc2host_handle   upLayerTHIS,
        t_uint32                    methodIndex,
        t_event_params_handle       anyPtr,
        t_uint32                    ptrSize);


PUBLIC t_nmf_osal_sync_handle OSAL_CreateLock(void);

PUBLIC void OSAL_Lock(
        t_nmf_osal_sync_handle handle);

PUBLIC void OSAL_Unlock(
        t_nmf_osal_sync_handle handle);

PUBLIC void OSAL_DestroyLock(
        t_nmf_osal_sync_handle handle);

PUBLIC t_nmf_osal_sem_handle OSAL_CreateSemaphore(
        t_uint32 value);

PUBLIC void OSAL_SemaphorePost(
        t_nmf_osal_sem_handle handle,
        t_uint8 aCtx);

PUBLIC t_nmf_osal_sync_error OSAL_SemaphoreWaitTimed(
        t_nmf_osal_sem_handle handle,
        t_uint32 timeOutInMs);

PUBLIC void OSAL_DestroySemaphore(
        t_nmf_osal_sem_handle handle);

PUBLIC void* OSAL_Alloc(
        t_cm_size size);

PUBLIC void* OSAL_Alloc_Zero(
        t_cm_size size);

PUBLIC void  OSAL_Free(
        void *pHandle);

PUBLIC void OSAL_CleanDCache(
        t_uint32                startAddr,          
        t_uint32                Size                
        );

PUBLIC void OSAL_mb(void);

PUBLIC t_cm_error OSAL_Copy(
        void *dst,
	const void *src,
	t_cm_size size);

PUBLIC void OSAL_Log(
        const char *format,
        int param1,
        int param2,
        int param3,
        int param4,
        int param5,
        int param6);

PUBLIC void OSAL_Panic(void);

PUBLIC void OSAL_Write64(
        t_nmf_trace_channel channel,
        t_uint8 isTimestamped,
        t_uint64 value);

typedef enum
{
    CM_OSAL_POWER_SxA_CLOCK,     
    CM_OSAL_POWER_SxA_AUTOIDLE,  
    CM_OSAL_POWER_SxA_HARDWARE,  
    CM_OSAL_POWER_HSEM,          
    CM_OSAL_POWER_SDRAM,         
    CM_OSAL_POWER_ESRAM          
} t_nmf_power_resource;

PUBLIC void OSAL_DisablePwrRessource(
        t_nmf_power_resource    resource,           
        t_uint32                firstParam,         
        t_uint32                secondParam         
        );

PUBLIC t_cm_error OSAL_EnablePwrRessource(
        t_nmf_power_resource    resource,           
        t_uint32                firstParam,         
        t_uint32                secondParam         
        );


PUBLIC t_uint64 OSAL_GetPrcmuTimer(void);

PUBLIC void OSAL_DisableServiceMessages(void);

PUBLIC void OSAL_EnableServiceMessages(void);

PUBLIC void OSAL_GeneratePanic(t_nmf_core_id coreId, t_uint32 reason);

PUBLIC t_cm_error OSAL_EnableSxA_HTIMEN(void);

extern  t_nmf_osal_sync_handle lockHandleApi;
extern  t_nmf_osal_sync_handle lockHandleCom;
extern  t_nmf_osal_sem_handle semHandle;

#define OSAL_LOCK_API() OSAL_Lock(lockHandleApi)

#define OSAL_UNLOCK_API() OSAL_Unlock((lockHandleApi))

#define OSAL_LOCK_COM() OSAL_Lock(lockHandleCom)

#define OSAL_UNLOCK_COM() OSAL_Unlock((lockHandleCom))

#define OSAL_SEMAPHORE_WAIT_TIMEOUT(semHandle) OSAL_SemaphoreWaitTimed(semHandle, (cm_PWR_GetMode() == NORMAL_PWR_MODE)?SEM_TIMEOUT_NORMAL:SEM_TIMEOUT_DEBUG)

t_cm_error cm_OSAL_Init(void);
void cm_OSAL_Destroy(void);

#endif 
