/*
 * kernel/main.c — 内核主体（Phase 0 最小版）
 *
 * 这一版只做三件事：
 *   1. 确认能接管 CPU（串口输出）
 *   2. 校验 loader 传进来的 boot_info
 *   3. 打印内存映射和加载地址，然后停机
 *
 * 验收：串口出现 "[os] hello from kernel"
 */
#include <stdint.h>
#include "boot_info.h"
#include "console.h"
#include "pmm.h"
#include "vmm.h"
#include "asm/gdt.h"
#include "asm/idt.h"
#include "asm/pic.h"
#include "asm/timer.h"

void kmain(struct boot_info *bi)
{
    console_init(bi);
    console_puts("\n[os] hello from kernel\n");

    gdt_init();
    console_puts("[os] GDT loaded\n");

    idt_init();
    console_puts("[os] IDT loaded\n");

    pic_remap();
    console_puts("[os] PIC remapped\n");

    timer_init(100);
    console_puts("[os] timer started, 100 Hz\n");

    if (bi == 0) {
        console_puts("[os] ERROR: boot_info is null\n");
    } else if (bi->magic != BOOT_INFO_MAGIC) {
        console_puts("[os] ERROR: boot_info magic mismatch\n");
    } else {
        console_puts("[BigSmallBird] Hello AOS");
        console_puts("[os] boot_info ok\n");
        console_puts("[os] mmap addr = ");
        console_hex(bi->mmap_addr);
        console_puts("\n[os] mmap size = ");
        console_hex(bi->mmap_size);
        console_puts("\n[os] image base = ");
        console_hex(bi->image_base);
        console_puts("\n[os] image size = ");
        console_hex(bi->image_size);
        console_puts("\n");

        pmm_init(bi);
        console_puts("[os] PMM total pages = ");
        console_hex(pmm_total_pages());
        console_puts("\n[os] PMM free pages = ");
        console_hex(pmm_free_count());

        uint64_t test_page = pmm_alloc_page();
        console_puts("\n[os] PMM alloc = ");
        console_hex(test_page);
        pmm_free_page(test_page);
        console_puts("\n[os] PMM free after = ");
        console_hex(pmm_free_count());
        console_puts("\n");

        vmm_init(bi);
        console_puts("[os] VMM enabled\n");

        uint64_t post_vmm = pmm_alloc_page();
        console_puts("[os] post-VMM alloc = ");
        console_hex(post_vmm);
        pmm_free_page(post_vmm);
        console_puts("\n");
    }

    console_puts("[os] enabling interrupts\n");
    __asm__ volatile ("sti");

    /*
     * 中断已经开启，PIT 每 10ms 触发一次 IRQ0。
     * hlt 会被定时器中断唤醒，不会再触发 VMware 的"禁用 CPU"。
     */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
