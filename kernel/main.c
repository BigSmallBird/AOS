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
#include "serial.h"

void kmain(struct boot_info *bi)
{
    serial_init();
    serial_puts("\n[os] hello from kernel\n");

    if (bi == 0) {
        serial_puts("[os] ERROR: boot_info is null\n");
    } else if (bi->magic != BOOT_INFO_MAGIC) {
        serial_puts("[os] ERROR: boot_info magic mismatch\n");
    } else {
        serial_puts("[os] boot_info ok\n");
        serial_puts("[os] mmap addr = ");
        serial_hex(bi->mmap_addr);
        serial_puts("\n[os] mmap size = ");
        serial_hex(bi->mmap_size);
        serial_puts("\n[os] image base = ");
        serial_hex(bi->image_base);
        serial_puts("\n[os] image size = ");
        serial_hex(bi->image_size);
        serial_puts("\n");
    }

    serial_puts("[os] halted\n");

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
