/*
 * arch/x86_64/timer.c — 8254 PIT 定时器
 *
 * PIT 输入频率 1.193182 MHz，除以分频值得到中断频率。
 * 100 Hz → divisor = 11931，每 10ms 一次 IRQ0。
 */
#include "asm/timer.h"
#include "asm/io.h"
#include "asm/irq.h"
#include "asm/registers.h"
#include "console.h"

#define PIT_FREQ 1193182u
#define TIMER_HZ 100u

static volatile uint64_t ticks;

static void timer_handler(struct registers *regs)
{
    (void)regs;

    ticks++;

    /* 每秒打印一次，证明中断在持续发生 */
    if ((ticks % TIMER_HZ) == 0) {
        console_puts("[os] ticks = ");
        console_hex(ticks);
        console_puts("\n");
    }
}

void timer_init(uint32_t hz)
{
    if (hz == 0) {
        hz = TIMER_HZ;
    }

    uint32_t divisor = PIT_FREQ / hz;
    if (divisor == 0) {
        divisor = 1;
    }
    if (divisor > 0xFFFF) {
        divisor = 0xFFFF;
    }

    /* 通道 0，先低后高，模式 3（方波），二进制 */
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));

    irq_register(0, timer_handler);
}

uint64_t timer_ticks(void)
{
    return ticks;
}
