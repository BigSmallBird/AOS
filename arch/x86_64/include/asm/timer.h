#ifndef ASM_TIMER_H
#define ASM_TIMER_H

#include <stdint.h>

/* 配置 PIT 通道 0，注册 IRQ0；hz 为每秒中断次数 */
void timer_init(uint32_t hz);

/* 自 timer_init 以来经过的 tick 数 */
uint64_t timer_ticks(void);

#endif
