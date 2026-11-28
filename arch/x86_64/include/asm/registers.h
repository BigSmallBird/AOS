#ifndef ASM_REGISTERS_H
#define ASM_REGISTERS_H

#include <stdint.h>

/*
 * 中断入口压栈后的布局（低地址 → 高地址）：
 *
 *   r15 r14 r13 r12 r11 r10 r9 r8
 *   rbp rdi rsi rdx rcx rbx rax
 *   vector
 *   error
 *   rip cs rflags rsp ss     ← CPU 自动压入
 *
 * 字段顺序必须与 isr.S 的 push 顺序严格对应。
 */
struct registers {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector;
    uint64_t error;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

#endif
