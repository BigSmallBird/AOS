#ifndef ASM_IRQ_H
#define ASM_IRQ_H

#include "registers.h"

typedef void (*irq_handler_t)(struct registers *regs);

/* 注册后自动打开对应的 PIC 中断线 */
void irq_register(int irq, irq_handler_t handler);

/* 由公共入口调用：按 vector 分发到注册的处理函数 */
void irq_dispatch(struct registers *regs);

#endif
