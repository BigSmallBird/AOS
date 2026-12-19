#include "serial.h"
#include "asm/io.h"

#define COM1 0x3F8

/*
 * 串口只是调试输出通道，不是启动的前提。
 * VMware 虚拟机默认可能没有串口：如果 LSR 一直等不到发送保持位，
 * 必须放弃而不是死循环——load 阶段会卡住屏幕，定时器中断里会卡住 EOI。
 */
static int serial_alive = 1;

void serial_init(void)
{
    serial_alive = 1;
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);   /* DLAB = 1 */
    outb(COM1 + 0, 0x01);   /* 115200 baud */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);   /* 8N1 */
    outb(COM1 + 2, 0xC7);   /* FIFO */
    outb(COM1 + 4, 0x03);   /* DTR + RTS */
}

void serial_putc(char c)
{
    if (!serial_alive) {
        return;
    }
    for (volatile uint32_t spin = 0; spin < 200000u; spin++) {
        if ((inb(COM1 + 5) & 0x20) != 0) {
            outb(COM1, (uint8_t)c);
            return;
        }
    }
    serial_alive = 0;
}

void serial_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            serial_putc('\r');
        }
        serial_putc(*s++);
    }
}

void serial_hex(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";

    serial_puts("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        serial_putc(digits[(value >> shift) & 0xF]);
    }
}
