#ifndef ASM_PIC_H
#define ASM_PIC_H

/* 重映射 8259：主片 IRQ0..7 → 0x20..0x27，从片 → 0x28..0x2F */
void pic_remap(void);

void pic_mask(int irq);
void pic_unmask(int irq);

/* 中断处理结束后通知 PIC；IRQ >= 8 时先通知从片 */
void pic_send_eoi(int irq);

#endif
