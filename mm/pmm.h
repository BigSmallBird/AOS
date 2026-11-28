#ifndef MM_PMM_H
#define MM_PMM_H

#include <stdint.h>
#include "boot_info.h"

#define PMM_PAGE_SIZE 4096ULL

/* 根据 loader 传进来的 UEFI 内存映射建立位图 */
void pmm_init(const struct boot_info *bi);

uint64_t pmm_total_pages(void);
uint64_t pmm_free_pages(void);

/* 返回物理地址；失败返回 0 */
uint64_t pmm_alloc_page(void);
uint64_t pmm_alloc_pages(uint64_t count);

/* 只能释放 pmm_alloc_* 返回的地址 */
void pmm_free_page(uint64_t address);
void pmm_free_pages(uint64_t address, uint64_t count);

#endif
