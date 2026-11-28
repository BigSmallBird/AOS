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
#include "asm/gdt.h"
#include "asm/idt.h"

void kmain(struct boot_info *bi)
{
    console_init(bi);
    console_puts("\n[os] hello from kernel\n");

    gdt_init();
    console_puts("[os] GDT loaded\n");

    idt_init();
    console_puts("[os] IDT loaded\n");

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
    }

    console_puts("[os] testing exception 0\n");
    __asm__ volatile ("int $0");

    console_puts("[os] halted\n");

    /*
     * 这里不能用 hlt：
     * entry.S 已经 cli，中断是关闭的，hlt 之后没有中断能唤醒 CPU。
     * QEMU 会静静挂住，VMware 则会判定"客户机操作系统已禁用 CPU"并中止。
     * 等 Phase 1 建立 IDT、开启中断后，再改成 sti + hlt。
     */
    for (;;) {
        __asm__ volatile ("pause");
    }
}
