#ifndef ASM_IO_H
#define ASM_IO_H

#include <stdint.h>

/*
 * "memory" clobber 不能省：
 * 它告诉编译器这条指令可能读写任意内存，禁止把普通内存访问搬过它。
 * 串口现在不依赖内存，但后面 AHCI 的 doorbell 必须靠它保证顺序。
 */
static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1"
                      :
                      : "a"(value), "Nd"(port)
                      : "memory");
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t result;
    __asm__ volatile ("inb %1, %0"
                      : "=a"(result)
                      : "Nd"(port)
                      : "memory");
    return result;
}

/* 给老设备留一点反应时间：往 0x80 写一次空操作 */
static inline void io_wait(void)
{
    outb(0x80, 0);
}

#endif
