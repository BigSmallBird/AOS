/*
 * arch/x86_64/pic.c — 8259A 可编程中断控制器
 *
 * UEFI 退出后，PIC 的映射是未知的。必须重新初始化：
 *   主片 IRQ0..7  → IDT 向量 0x20..0x27
 *   从片 IRQ8..15 → IDT 向量 0x28..0x2F
 */
#include "asm/pic.h"
#include "asm/io.h"

#define PIC1      0x20
#define PIC1_DATA 0x21
#define PIC2      0xA0
#define PIC2_DATA 0xA1

void pic_remap(void)
{
    outb(PIC1, 0x11); io_wait();   /* ICW1：开始初始化，需要 ICW4 */
    outb(PIC2, 0x11); io_wait();

    outb(PIC1_DATA, 0x20); io_wait();  /* ICW2：主片偏移 0x20 */
    outb(PIC2_DATA, 0x28); io_wait();  /* ICW2：从片偏移 0x28 */

    outb(PIC1_DATA, 0x04); io_wait();  /* ICW3：从片接在主片 IRQ2 */
    outb(PIC2_DATA, 0x02); io_wait();  /* ICW3：从片的级联标识 */

    outb(PIC1_DATA, 0x01); io_wait();  /* ICW4：8086 模式 */
    outb(PIC2_DATA, 0x01); io_wait();

    /* 先屏蔽所有中断，由驱动按需打开 */
    outb(PIC1_DATA, 0xFF);
    outb(PIC2_DATA, 0xFF);
}

void pic_mask(int irq)
{
    if (irq < 0 || irq > 15) {
        return;
    }

    uint16_t port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
    uint8_t bit = (uint8_t)(1u << (irq & 7));

    outb(port, (uint8_t)(inb(port) | bit));
}

void pic_unmask(int irq)
{
    if (irq < 0 || irq > 15) {
        return;
    }

    uint16_t port = (irq < 8) ? PIC1_DATA : PIC2_DATA;
    uint8_t bit = (uint8_t)(1u << (irq & 7));

    outb(port, (uint8_t)(inb(port) & ~bit));

    if (irq >= 8) {
        /* 从片的中断要经过主片的 IRQ2，级联线必须打开 */
        outb(PIC1_DATA, (uint8_t)(inb(PIC1_DATA) & ~0x04));
    }
}

void pic_send_eoi(int irq)
{
    if (irq >= 8) {
        outb(PIC2, 0x20);
    }
    outb(PIC1, 0x20);
}
