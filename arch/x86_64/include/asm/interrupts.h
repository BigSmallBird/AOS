#ifndef ASM_INTERRUPTS_H
#define ASM_INTERRUPTS_H

#include "registers.h"

/* 汇编公共入口唯一调用的 C 函数 */
void interrupt_dispatch(struct registers *regs);

/* vector < 32 的 CPU 异常 */
void exception_dispatch(struct registers *regs);

#endif
