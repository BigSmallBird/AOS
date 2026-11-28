#ifndef KERNEL_CONSOLE_H
#define KERNEL_CONSOLE_H

#include <stdint.h>
#include "boot_info.h"

/*
 * 内核控制台前端。
 *
 * 同时写两个后端：
 *   - 串口（drivers/serial.c）
 *   - 屏幕（drivers/fbcon.c，尚未实现时自动降级为串口）
 */
void console_init(const struct boot_info *bi);
void console_putc(char c);
void console_puts(const char *s);
void console_hex(uint64_t value);

#endif
