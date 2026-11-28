/*
 * mm/vmm.c — 虚拟内存 / 页表
 *
 * 4 级分页：
 *   PML4 → PDPT → PD → PT
 *
 * 这里用 2MB 大页（PD 项的 PS 位置 1）恒等映射 0..4GiB：
 *   PML4[0]  → 1 个 PDPT
 *   PDPT[0..3] → 4 个 PD（每个覆盖 1GiB）
 *   每个 PD 有 512 项，每项覆盖 2MB
 *
 * 恒等映射意味着虚拟地址 = 物理地址，内核和 PMM 返回的地址
 * 可以直接当作指针使用。
 *
 * 帧缓冲是 MMIO，必须映射成 UC（PCD|PWT），否则缓存行为可能
 * 导致画面不刷新或异常。
 */
#include "vmm.h"
#include "pmm.h"

#define PTE_PRESENT  0x001ULL
#define PTE_WRITABLE 0x002ULL
#define PTE_PCD      0x010ULL   /* page-level cache disable */
#define PTE_PWT      0x008ULL   /* page-level write-through */
#define PTE_PS       0x080ULL   /* 2MB page */

static uint64_t *table_ptr(uint64_t phys)
{
    return (uint64_t *)(uintptr_t)phys;
}

static void zero_page(uint64_t phys)
{
    uint64_t *p = table_ptr(phys);
    for (int i = 0; i < 512; i++) {
        p[i] = 0;
    }
}

void vmm_init(const struct boot_info *bi)
{
    /* 帧缓冲区间（按 2MB 对齐），用于设置 UC */
    uint64_t fb_start = 0;
    uint64_t fb_end = 0;
    if (bi != 0 && bi->fb_addr != 0 && bi->fb_pitch != 0 && bi->fb_height != 0) {
        fb_start = bi->fb_addr & ~0x1FFFFFULL;
        fb_end = (bi->fb_addr +
                  (uint64_t)bi->fb_pitch * bi->fb_height) & ~0x1FFFFFULL;
        fb_end += 0x200000;
    }

    uint64_t pml4 = pmm_alloc_page();
    uint64_t pdpt = pmm_alloc_page();
    if (pml4 == 0 || pdpt == 0) {
        return;
    }

    zero_page(pml4);
    zero_page(pdpt);

    table_ptr(pml4)[0] = pdpt | PTE_PRESENT | PTE_WRITABLE;

    /* 4 个 PD，覆盖 4GiB */
    for (int i = 0; i < 4; i++) {
        uint64_t pd = pmm_alloc_page();
        if (pd == 0) {
            return;
        }
        zero_page(pd);

        table_ptr(pdpt)[i] = pd | PTE_PRESENT | PTE_WRITABLE;

        for (int j = 0; j < 512; j++) {
            uint64_t phys = (uint64_t)i * 0x40000000ULL +
                            (uint64_t)j * 0x200000ULL;

            uint64_t flags = PTE_PRESENT | PTE_WRITABLE | PTE_PS;
            if (fb_start != 0 && phys >= fb_start && phys < fb_end) {
                flags |= PTE_PCD | PTE_PWT;
            }

            table_ptr(pd)[j] = phys | flags;
        }
    }

    /* 切换页表；写 CR3 会顺带清空 TLB */
    __asm__ volatile ("mov %0, %%cr3" :: "r"(pml4) : "memory");
}
