/*
 * mm/pmm.c — 物理页分配器
 *
 * 位图：一位对应一个 4KB 物理页，1 = 已占用，0 = 空闲。
 *
 * 初始化时：
 *   1. 全部标记为占用
 *   2. 只把 UEFI 内存映射里 EfiConventionalMemory（type 7）的区域标为空闲
 *   3. 保留低 1MB（BIOS/IVT 等）
 *
 * 为什么只释放 type 7：
 *   loader 自己的缓冲区、内核映像、boot_info、内存映射本身都是
 *   EfiLoaderData（type 2），保持占用状态，天然避免了覆盖。
 *   固件运行时服务（type 5/6）和 MMIO（type 11）更不能碰。
 *
 * 注意：目前释放不检查"这一页是不是真的分配过"，
 *       调用方只能释放 pmm_alloc_* 返回的地址。
 */
#include "pmm.h"

#define MAX_PHYS    0x100000000ULL              /* 最多管理 4 GiB */
#define MAX_PAGES   (MAX_PHYS / PMM_PAGE_SIZE)  /* 1,048,576 */
#define BITMAP_SIZE (MAX_PAGES / 8)             /* 131072 字节 */

static uint8_t bitmap[BITMAP_SIZE];
static uint64_t total_pages;
static uint64_t free_pages;

struct uefi_mmap_desc {
    uint32_t type;
    uint32_t pad;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;
    uint64_t attributes;
};

static void bit_set(uint64_t index)
{
    bitmap[index >> 3] |= (uint8_t)(1u << (index & 7));
}

static void bit_clear(uint64_t index)
{
    bitmap[index >> 3] &= (uint8_t)~(1u << (index & 7));
}

static int bit_test(uint64_t index)
{
    return (bitmap[index >> 3] >> (index & 7)) & 1;
}

void pmm_init(const struct boot_info *bi)
{
    for (uint64_t i = 0; i < BITMAP_SIZE; i++) {
        bitmap[i] = 0xFF;
    }
    total_pages = 0;
    free_pages = 0;

    if (bi == 0 || bi->magic != BOOT_INFO_MAGIC) {
        return;
    }
    if (bi->mmap_addr == 0 || bi->mmap_desc_size < sizeof(struct uefi_mmap_desc)) {
        return;
    }

    uint8_t *base = (uint8_t *)(uintptr_t)bi->mmap_addr;
    uint64_t count = bi->mmap_size / bi->mmap_desc_size;

    /* 第一遍：算出实际安装的内存大小 */
    uint64_t max_end = 0;
    for (uint64_t i = 0; i < count; i++) {
        struct uefi_mmap_desc *d =
            (struct uefi_mmap_desc *)(base + i * bi->mmap_desc_size);
        uint64_t end = d->physical_start + d->number_of_pages * PMM_PAGE_SIZE;
        if (end > max_end) {
            max_end = end;
        }
    }
    if (max_end > MAX_PHYS) {
        max_end = MAX_PHYS;
    }
    total_pages = max_end / PMM_PAGE_SIZE;

    /* 第二遍：把 ConventionalMemory 标为空闲 */
    for (uint64_t i = 0; i < count; i++) {
        struct uefi_mmap_desc *d =
            (struct uefi_mmap_desc *)(base + i * bi->mmap_desc_size);

        if (d->type != 7) {          /* EfiConventionalMemory */
            continue;
        }

        uint64_t start = d->physical_start;
        uint64_t pages = d->number_of_pages;

        /* 保留低 1MB */
        if (start < 0x100000) {
            uint64_t skip = (0x100000 - start) / PMM_PAGE_SIZE;
            if (skip >= pages) {
                continue;
            }
            start += skip * PMM_PAGE_SIZE;
            pages -= skip;
        }

        for (uint64_t p = 0; p < pages; p++) {
            uint64_t addr = start + p * PMM_PAGE_SIZE;
            if (addr >= MAX_PHYS) {
                break;
            }

            uint64_t index = addr / PMM_PAGE_SIZE;
            if (bit_test(index)) {
                bit_clear(index);
                free_pages++;
            }
        }
    }
}

uint64_t pmm_total_pages(void)
{
    return total_pages;
}

uint64_t pmm_free_count(void)
{
    return free_pages;
}

uint64_t pmm_alloc_page(void)
{
    for (uint64_t i = 0; i < total_pages; i++) {
        if (!bit_test(i)) {
            bit_set(i);
            free_pages--;
            return i * PMM_PAGE_SIZE;
        }
    }
    return 0;
}

uint64_t pmm_alloc_pages(uint64_t count)
{
    if (count == 0 || count > total_pages) {
        return 0;
    }

    uint64_t run = 0;
    for (uint64_t i = 0; i < total_pages; i++) {
        if (!bit_test(i)) {
            run++;
            if (run == count) {
                uint64_t start = i + 1 - count;
                for (uint64_t j = 0; j < count; j++) {
                    bit_set(start + j);
                }
                free_pages -= count;
                return start * PMM_PAGE_SIZE;
            }
        } else {
            run = 0;
        }
    }

    return 0;
}

void pmm_free_page(uint64_t address)
{
    if ((address % PMM_PAGE_SIZE) != 0) {
        return;
    }

    uint64_t index = address / PMM_PAGE_SIZE;
    if (index >= total_pages) {
        return;
    }

    if (bit_test(index)) {
        bit_clear(index);
        free_pages++;
    }
}

void pmm_free_pages(uint64_t address, uint64_t count)
{
    for (uint64_t i = 0; i < count; i++) {
        pmm_free_page(address + i * PMM_PAGE_SIZE);
    }
}
