/*
 * arch/x86_64/idt.c — 中断描述符表
 *
 * 先只安装 CPU 异常 0..31 的入口；硬件 IRQ 在 PIC 那一节再加。
 * 门类型 0x8E = 存在、DPL0、64 位中断门（进入时自动清 IF）。
 */
#include <stdint.h>
#include "asm/idt.h"
#include "asm/registers.h"

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_entry idt[256];

#define EXTERN_ISR(n) extern void isr##n(void)

EXTERN_ISR(0);  EXTERN_ISR(1);  EXTERN_ISR(2);  EXTERN_ISR(3);
EXTERN_ISR(4);  EXTERN_ISR(5);  EXTERN_ISR(6);  EXTERN_ISR(7);
EXTERN_ISR(8);  EXTERN_ISR(9);  EXTERN_ISR(10); EXTERN_ISR(11);
EXTERN_ISR(12); EXTERN_ISR(13); EXTERN_ISR(14); EXTERN_ISR(15);
EXTERN_ISR(16); EXTERN_ISR(17); EXTERN_ISR(18); EXTERN_ISR(19);
EXTERN_ISR(20); EXTERN_ISR(21); EXTERN_ISR(22); EXTERN_ISR(23);
EXTERN_ISR(24); EXTERN_ISR(25); EXTERN_ISR(26); EXTERN_ISR(27);
EXTERN_ISR(28); EXTERN_ISR(29); EXTERN_ISR(30); EXTERN_ISR(31);
EXTERN_ISR(32); EXTERN_ISR(33); EXTERN_ISR(34); EXTERN_ISR(35);
EXTERN_ISR(36); EXTERN_ISR(37); EXTERN_ISR(38); EXTERN_ISR(39);
EXTERN_ISR(40); EXTERN_ISR(41); EXTERN_ISR(42); EXTERN_ISR(43);
EXTERN_ISR(44); EXTERN_ISR(45); EXTERN_ISR(46); EXTERN_ISR(47);

static void (*const exception_stubs[48])(void) = {
    isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7,
    isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15,
    isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
    isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31,
    isr32, isr33, isr34, isr35, isr36, isr37, isr38, isr39,
    isr40, isr41, isr42, isr43, isr44, isr45, isr46, isr47
};

static void idt_set_gate(uint8_t vector, uint64_t handler)
{
    idt[vector].offset_low  = (uint16_t)(handler & 0xFFFF);
    idt[vector].selector    = 0x08;          /* 内核代码段 */
    idt[vector].ist         = 0;
    idt[vector].type_attr   = 0x8E;          /* P=1, DPL=0, 64 位中断门 */
    idt[vector].offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    idt[vector].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    idt[vector].zero        = 0;
}

void idt_init(void)
{
    for (int i = 0; i < 256; i++) {
        idt[i] = (struct idt_entry){0};
    }

    for (int i = 0; i < 48; i++) {
        idt_set_gate((uint8_t)i, (uint64_t)(uintptr_t)exception_stubs[i]);
    }

    struct idt_ptr p;
    p.limit = (uint16_t)(sizeof(idt) - 1);
    p.base  = (uint64_t)(uintptr_t)idt;

    __asm__ volatile ("lidt %0" :: "m"(p));
}
