/*
 * mm/vmm.c — 虚拟内存 / 页表
 *
 * 4 级分页：
 *   PML4 → PDPT → PD → PT
 *
 * 用 2MB 大页（PD 项的 PS 位置 1）恒等映射：
 *   - 低 4GiB 总是映射（PML4[0] → 1 个 PDPT，PDPT[0..3] → 4 个 PD）
 *   - 如果 GOP 帧缓冲位于 4GiB 以上，再把覆盖它的 1GiB 区间一并建好
 *     （有的固件把 PCI 64 位 BAR 放在 4GiB 之上，只映射 4GiB 会在切换
 *      CR3 后第一次写屏幕时触发页错误）
 *
 * 每个 PD 有 512 项，每项覆盖 2MB；每个 PDPT 项覆盖 1GiB。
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

#define PAGE_2M      0x200000ULL
#define PAGE_1G      0x40000000ULL
#define LOW_MAP_END  0x100000000ULL     /* 低 4GiB 恒等映射 */
#define PDPT_LIMIT   0x8000000000ULL    /* PML4[0] 能覆盖的最大范围：512GiB */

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
        uint64_t fb_size = (uint64_t)bi->fb_pitch * (uint64_t)bi->fb_height;
        fb_start = bi->fb_addr & ~(PAGE_2M - 1);
        fb_end   = (bi->fb_addr + fb_size + PAGE_2M - 1) & ~(PAGE_2M - 1);
        if (fb_end <= fb_start) {
            fb_end = fb_start + PAGE_2M;
        }
    }

    /* 映射范围：至少低 4GiB；帧缓冲更高时向上取整到 1GiB 边界 */
    uint64_t map_end = LOW_MAP_END;
    if (fb_end > map_end) {
        if (fb_end > PDPT_LIMIT) {
            /* 超出 PML4[0] 的范围：保持固件页表，不切换到不完整的新表 */
            return;
        }
        map_end = (fb_end + PAGE_1G - 1) & ~(PAGE_1G - 1);
        if (map_end > PDPT_LIMIT) {
            map_end = PDPT_LIMIT;
        }
    }
    uint64_t pdpt_count = map_end / PAGE_1G;   /* 4 .. 512 */

    uint64_t pml4 = pmm_alloc_page();
    uint64_t pdpt = pmm_alloc_page();
    if (pml4 == 0 || pdpt == 0) {
        return;
    }

    zero_page(pml4);
    zero_page(pdpt);

    table_ptr(pml4)[0] = pdpt | PTE_PRESENT | PTE_WRITABLE;

    for (uint64_t i = 0; i < pdpt_count; i++) {
        uint64_t pd = pmm_alloc_page();
        if (pd == 0) {
            /* 分配失败：保持固件页表不动，屏幕仍能继续输出 */
            return;
        }
        zero_page(pd);

        table_ptr(pdpt)[i] = pd | PTE_PRESENT | PTE_WRITABLE;

        for (uint64_t j = 0; j < 512; j++) {
            uint64_t phys = i * PAGE_1G + j * PAGE_2M;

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
