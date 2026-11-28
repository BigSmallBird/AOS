/*
 * arch/x86_64/exceptions.c — CPU 异常处理
 *
 * 当前所有异常都视为致命：打印现场后停机。
 * 后面做用户态时，page fault 等会改成"杀死进程"而不是停机。
 */
#include "registers.h"
#include "console.h"

static const char *const names[32] = {
    "divide error",
    "debug",
    "NMI",
    "breakpoint",
    "overflow",
    "bound range exceeded",
    "invalid opcode",
    "device not available",
    "double fault",
    "coprocessor segment overrun",
    "invalid TSS",
    "segment not present",
    "stack-segment fault",
    "general protection fault",
    "page fault",
    "reserved",
    "x87 floating-point",
    "alignment check",
    "machine check",
    "SIMD floating-point",
    "virtualization",
    "control protection",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved",
    "reserved"
};

void exception_dispatch(struct registers *regs)
{
    console_puts("\n[os] ===== EXCEPTION =====\n");
    console_puts("[os] vector = ");
    console_hex(regs->vector);

    if (regs->vector < 32) {
        console_puts("  ");
        console_puts((char *)names[regs->vector]);
    }

    console_puts("\n[os] error  = ");
    console_hex(regs->error);
    console_puts("\n[os] rip    = ");
    console_hex(regs->rip);
    console_puts("\n[os] cs     = ");
    console_hex(regs->cs);
    console_puts("\n[os] rflags = ");
    console_hex(regs->rflags);
    console_puts("\n[os] halted\n");

    for (;;) {
        __asm__ volatile ("pause");
    }
}
