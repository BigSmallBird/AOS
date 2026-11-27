/*
 * boot/main.c — Phase 0 / 最小 UEFI 应用
 *
 * 这一课不调用任何 UEFI 服务，只操作 COM1 串口。
 * 目的：把「固件加载 PE」和「入口 ABI」这两件事单独验证出来。
 *
 * 验收：串口输出 "[boot] alive"
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned long long u64;

#define EFIAPI __attribute__((ms_abi))

/* ---------------- 端口 I/O ---------------- */

static inline void outb(u16 port, u8 value)
{
    __asm__ volatile ("outb %0, %1" :: "a"(value), "Nd"(port));
}

static inline u8 inb(u16 port)
{
    u8 result;
    __asm__ volatile ("inb %1, %0" : "=a"(result) : "Nd"(port));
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
    outb(COM1, (u8)c);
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

typedef void *EFI_HANDLE;
typedef void *EFI_SYSTEM_TABLE;
typedef u64   EFI_STATUS;

/*
 * 这个指针会强迫链接器生成一条基址重定位（IMAGE_REL_AMD64_ADDR64），
 * 从而保证 PE 带 .reloc 段。
 *
 * 如果整个镜像没有任何重定位，固件只能在「首选基址」加载；一旦换个地址，
 * 它没有任何修正依据。先把这个隐患在最小程序里解决掉。
 */
static const char alive_msg[] = "[boot] alive\n";
static const char *volatile keep_reloc = alive_msg;

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st)
{
    (void)image;
    (void)st;

    serial_init();
    serial_puts(keep_reloc);

    /* 绝对不能返回：返回等于把控制权交还固件 */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
