/*
 * Copyright (C) ST-Ericsson SA 2010
 *
 * Hardware memory driver, hwmem
 *
 * Author: Marcus Lorentzon <marcus.xm.lorentzon@stericsson.com>
 * for ST-Ericsson.
 *
 * License terms: GNU General Public License (GPL), version 2.
 */

#ifndef _HWMEM_H_
#define _HWMEM_H_

#include <linux/types.h>

#if !defined(__KERNEL__) && !defined(_KERNEL)
#include <sys/types.h>
#else
#include <linux/mm_types.h>
#endif

#define HWMEM_DEFAULT_DEVICE_NAME "hwmem"

enum hwmem_alloc_flags {
	HWMEM_ALLOC_HINT_WRITE_COMBINE         = (1 << 0),
	HWMEM_ALLOC_HINT_NO_WRITE_COMBINE      = (1 << 1),
	HWMEM_ALLOC_HINT_CACHED                = (1 << 2),
	HWMEM_ALLOC_HINT_UNCACHED              = (1 << 3),
	HWMEM_ALLOC_HINT_CACHE_WB              = (1 << 4),
	HWMEM_ALLOC_HINT_CACHE_WT              = (1 << 5),
	HWMEM_ALLOC_HINT_CACHE_NAOW            = (1 << 6),
	HWMEM_ALLOC_HINT_CACHE_AOW             = (1 << 7),
	HWMEM_ALLOC_HINT_INNER_AND_OUTER_CACHE = (1 << 8),
	HWMEM_ALLOC_HINT_INNER_CACHE_ONLY      = (1 << 9),
	HWMEM_ALLOC_RESERVED_CHI               = (1 << 31),
};

enum hwmem_access {
	HWMEM_ACCESS_READ  = (1 << 0),
	/**
	 * @brief Buffer will be written to.
	 */
	HWMEM_ACCESS_WRITE = (1 << 1),
	HWMEM_ACCESS_IMPORT = (1 << 2),
};

enum hwmem_mem_type {
	HWMEM_MEM_SCATTERED_SYS,
	HWMEM_MEM_CONTIGUOUS_SYS,
	HWMEM_MEM_PROTECTED_SYS,
};


struct hwmem_region_us {
	__u32 offset;
	__u32 count;
	__u32 start;
	__u32 end;
	__u32 size;
};

struct hwmem_alloc_request {
	__u32 size;
	__u32 flags; 
	__u32 default_access; 
	__u32 mem_type; 
	
	int pid;
	
};

struct hwmem_set_domain_request {
	__s32 id;
	__u32 access; 
	struct hwmem_region_us region;
};

struct hwmem_pin_request {
	__s32 id;
	__u32 phys_addr;
};

struct hwmem_set_access_request {
	__s32 id;
	__u32 access; 
	pid_t pid;
};

struct hwmem_get_info_request {
	__s32 id;
	__u32 size;
	__u32 mem_type; 
	__u32 access; 
};


struct hwmem_get_info_request1 {
	__s32 id;
	__u32 size;
	__u32 mem_type; 
	__u32 access; 

	__u32 paddr;

	__u32 kaddr;
};

#define HWMEM_ALLOC_IOC _IOW('W', 1, struct hwmem_alloc_request)

#define HWMEM_ALLOC_FD_IOC _IOW('W', 2, struct hwmem_alloc_request)

#define HWMEM_RELEASE_IOC _IO('W', 3)


#define HWMEM_SET_CPU_DOMAIN_IOC _IOW('W', 4, struct hwmem_set_domain_request)

#define HWMEM_SET_SYNC_DOMAIN_IOC _IOW('W', 5, struct hwmem_set_domain_request)

#define HWMEM_PIN_IOC _IOWR('W', 6, struct hwmem_pin_request)

#define HWMEM_UNPIN_IOC _IO('W', 7)

#define HWMEM_SET_ACCESS_IOC _IOW('W', 8, struct hwmem_set_access_request)

#define HWMEM_GET_INFO_IOC _IOWR('W', 9, struct hwmem_get_info_request)

#define HWMEM_EXPORT_IOC _IO('W', 10)

#define HWMEM_IMPORT_IOC _IO('W', 11)

#define HWMEM_IMPORT_FD_IOC _IO('W', 12)

#define HWMEM_GET_SIZE_IOC _IO('W', 13)

#define HWMEM_ALLOC_FD_PID_IOC _IOW('W', 14, struct hwmem_alloc_request)

#define HWMEM_GET_INFO_IOC1 _IOWR('W', 15, struct hwmem_get_info_request1)

#ifdef __KERNEL__


enum hwmem_domain {
	HWMEM_DOMAIN_SYNC = 0,
	HWMEM_DOMAIN_CPU,
};

struct hwmem_alloc;

struct hwmem_region {
	size_t offset;
	size_t count;
	size_t start;
	size_t end;
	size_t size;
};

struct hwmem_mem_chunk {
	phys_addr_t paddr;
	size_t size;
};

struct hwmem_alloc *hwmem_alloc(size_t size, enum hwmem_alloc_flags flags,
		enum hwmem_access def_access, enum hwmem_mem_type mem_type);

struct hwmem_alloc *hwmem_alloc_with_pid(size_t size, enum hwmem_alloc_flags flags,
		enum hwmem_access def_access, enum hwmem_mem_type mem_type, int pid);

void hwmem_release(struct hwmem_alloc *alloc);

int hwmem_set_domain(struct hwmem_alloc *alloc, enum hwmem_access access,
		enum hwmem_domain domain, struct hwmem_region *region);

/**
 * @brief Pins the buffer.
 *
 * Notice that the number of mem chunks a buffer consists of can change at any
 * time if the buffer is not pinned. Because of this one can not assume that
 * pin will succeed if <mem_chunks> has the length specified by a previous call
 * to pin as the buffer layout may have changed between the calls. There are
 * two ways of handling this situation, keep redoing the pin procedure till it
 * succeeds or allocate enough mem chunks for the worst case ("buffer size" /
 * "page size" mem chunks). Contiguous buffers always require only one mem
 * chunk.
 *
 * @param alloc Buffer to be pinned.
 * @param mem_chunks Pointer to array of mem chunks.
 * @param mem_chunks_length Pointer to variable that contains the length of
 * <mem_chunks> array. On success the number of written mem chunks will be
 * stored in this variable. If the call fails with -ENOSPC the required length
 * of <mem_chunks> will be stored in this variable.
 *
 * @return Zero on success, or a negative error code.
 */
int hwmem_pin(struct hwmem_alloc *alloc, struct hwmem_mem_chunk *mem_chunks,
						size_t *mem_chunks_length);

void hwmem_unpin(struct hwmem_alloc *alloc);

int hwmem_mmap(struct hwmem_alloc *alloc, struct vm_area_struct *vma);

void *hwmem_kmap(struct hwmem_alloc *alloc);

void hwmem_kunmap(struct hwmem_alloc *alloc);

int hwmem_set_access(struct hwmem_alloc *alloc, enum hwmem_access access,
								pid_t pid);

void hwmem_get_info(struct hwmem_alloc *alloc, size_t *size,
		enum hwmem_mem_type *mem_type, enum hwmem_access *access);

void hwmem_get_info1(struct hwmem_alloc *alloc, u32 *size,
	enum hwmem_mem_type *mem_type, enum hwmem_access *access, u32 *paddr, u32 *kaddr);

s32 hwmem_get_name(struct hwmem_alloc *alloc);

struct hwmem_alloc *hwmem_resolve_by_name(s32 name);

int hwmem_get_size(void);


struct hwmem_allocator_api {
	void *(*alloc)(void *instance, size_t size);
	void (*free)(void *instance, void *alloc);
	phys_addr_t (*get_alloc_paddr)(void *alloc);
	void *(*get_alloc_kaddr)(void *instance, void *alloc);
	size_t (*get_alloc_size)(void *alloc);
	struct page **(*get_alloc_sglist)(void *alloc);
};

struct hwmem_mem_type_struct {
	enum hwmem_mem_type id;
	struct hwmem_allocator_api allocator_api;
	void *allocator_instance;
};

extern struct hwmem_mem_type_struct *hwmem_mem_types;
extern unsigned int hwmem_num_mem_types;

#endif

#endif 
