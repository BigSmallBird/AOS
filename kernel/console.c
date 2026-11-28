#include "console.h"
#include "serial.h"
#include "fbcon.h"

void console_init(const struct boot_info *bi)
{
    serial_init();
    fbcon_init(bi);
}

void console_putc(char c)
{
    /* 串口需要 CR 才能正确换行，屏幕后端自己处理 '\n' */
    if (c == '\n') {
        serial_putc('\r');
    }
    serial_putc(c);
    fbcon_putc(c);
}

void console_puts(const char *s)
{
    while (*s) {
        console_putc(*s++);
    }
}

void console_hex(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";

    console_puts("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        console_putc(digits[(value >> shift) & 0xF]);
    }
}
