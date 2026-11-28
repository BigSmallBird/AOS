/*
 * arch/x86_64/gdt.c — 全局描述符表
 *
 * 长模式下 CS/DS 等段寄存器仍然存在，但基址被忽略，
 * 这里主要提供内核代码段和数据段的选择子：
 *   0x00 空描述符
 *   0x08 内核代码段
 *   0x10 内核数据段
 *
 * TSS 等进入用户态时再加。
 */
#include <stdint.h>
#include "asm/gdt.h"

struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed));

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct gdt_entry gdt[3];
static struct gdt_ptr gp;

static void gdt_set(int index, uint32_t base, uint32_t limit,
                    uint8_t access, uint8_t granularity)
{
    gdt[index].base_low    = (uint16_t)(base & 0xFFFF);
    gdt[index].base_mid    = (uint8_t)((base >> 16) & 0xFF);
    gdt[index].base_high   = (uint8_t)((base >> 24) & 0xFF);
    gdt[index].limit_low   = (uint16_t)(limit & 0xFFFF);
    gdt[index].granularity = (uint8_t)(((limit >> 16) & 0x0F) | (granularity & 0xF0));
    gdt[index].access      = access;
}

void gdt_init(void)
{
    gdt_set(0, 0, 0,      0x00, 0x00);  /* 空描述符 */
    gdt_set(1, 0, 0xFFFFF, 0x9A, 0xAF); /* 内核代码：P=1, DPL=0, 代码, 可读, L=1 */
    gdt_set(2, 0, 0xFFFFF, 0x92, 0xCF); /* 内核数据：P=1, DPL=0, 可写 */

    gp.limit = (uint16_t)(sizeof(gdt) - 1);
    gp.base  = (uint64_t)(uintptr_t)gdt;

    __asm__ volatile ("lgdt %0" :: "m"(gp));

    /* 重新加载 CS：push CS + 返回地址，然后远返回 */
    __asm__ volatile (
        "pushq $0x08\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        ::: "rax", "memory"
    );

    /* 重新加载数据段 */
    __asm__ volatile (
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        "movw %%ax, %%ss\n\t"
        ::: "rax", "memory"
    );
}
