/*
 * arch/x86_64/irq.c — 硬件中断分发
 *
 * 汇编桩把所有中断都送到 interrupt_dispatch：
 *   vector < 32  → CPU 异常（致命）
 *   32..47       → 硬件 IRQ，调用注册的处理函数，然后发 EOI
 */
#include "asm/interrupts.h"
#include "asm/irq.h"
#include "asm/pic.h"

static irq_handler_t handlers[16];

void irq_register(int irq, irq_handler_t handler)
{
    if (irq < 0 || irq > 15 || handler == 0) {
        return;
    }

    handlers[irq] = handler;
    pic_unmask(irq);
}

void irq_dispatch(struct registers *regs)
{
    int irq = (int)(regs->vector - 32);

    if (irq >= 0 && irq < 16 && handlers[irq] != 0) {
        handlers[irq](regs);
    }
}

void interrupt_dispatch(struct registers *regs)
{
    if (regs->vector < 32) {
        exception_dispatch(regs);
        return;
    }

    if (regs->vector < 48) {
        irq_dispatch(regs);
        pic_send_eoi((int)(regs->vector - 32));
    }
}
