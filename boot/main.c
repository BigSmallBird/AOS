/*
 * boot/main.c — gnu-efi 版最小 UEFI 应用
 *
 * 与上一版的区别：
 *   - 不再手写 UEFI 结构体，改用 gnu-efi 的 <efi.h>
 *   - 用 InitializeLib + Print 输出到固件控制台（虚拟机屏幕）
 *   - 串口保留：内核阶段没有 UEFI，仍需自己的串口驱动
 *
 * 验收：屏幕出现 "[boot] screen alive"，串口出现 "[boot] alive"
 */

#include <efi.h>
#include <efilib.h>

/* ---------------- 端口 I/O ---------------- */

static inline void outb(UINT16 port, UINT8 value)
{
    __asm__ volatile ("outb %0, %1"
                      :
                      : "a"(value), "Nd"(port)
                      : "memory");
}

static inline UINT8 inb(UINT16 port)
{
    UINT8 result;
    __asm__ volatile ("inb %1, %0"
                      : "=a"(result)
                      : "Nd"(port)
                      : "memory");
    return result;
}

/* ---------------- 16550 串口 ---------------- */

#define COM1 0x3F8

static void serial_init(void)
{
    outb(COM1 + 1, 0x00);   /* 关闭全部串口中断 */
    outb(COM1 + 3, 0x80);   /* DLAB = 1，下面两个写除数寄存器 */
    outb(COM1 + 0, 0x01);   /* 除数低字节 = 1  →  115200 baud */
    outb(COM1 + 1, 0x00);   /* 除数高字节 = 0 */
    outb(COM1 + 3, 0x03);   /* DLAB = 0，8 位数据、无校验、1 位停止 */
    outb(COM1 + 2, 0xC7);   /* 使能并清空 FIFO */
    outb(COM1 + 4, 0x03);   /* DTR + RTS */
}

static void serial_putc(char c)
{
    /* LSR bit5 = 发送保持寄存器空 */
    while ((inb(COM1 + 5) & 0x20) == 0) {
    }
    outb(COM1, (UINT8)c);
}

static void serial_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            serial_putc('\r');
        }
        serial_putc(*s++);
    }
}

/* ---------------- UEFI 入口 ---------------- */

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *systab)
{
    /* gnu-efi 必须先初始化，之后 Print / BS / ST 才可用 */
    InitializeLib(image, systab);

    Print(L"[boot] screen alive\n");
    Print(L"[BigSmallBird] HELLO UEFI");

    serial_init();
    serial_puts("[boot] alive\n");

    /* 绝对不能返回：返回等于把控制权交还固件 */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
