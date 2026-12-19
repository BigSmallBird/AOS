/*
 * boot/main.c — Phase 0 loader
 *
 * 职责：
 *   1. 打开启动卷，读取 \kernel.elf
 *   2. 解析 ELF（当前支持 ET_EXEC），加载各段
 *   3. 构造 boot_info（内存映射、内核基址）
 *   4. ExitBootServices
 *   5. 跳转到内核入口，RDI = boot_info
 *
 * 所有 UEFI 定义来自 gnu-efi，不再手写结构体。
 */
#include <efi.h>
#include <efilib.h>
#include <elf.h>
#include "boot_info.h"

/*
 * 某些 gnu-efi 版本没有 efigop.h，这里补一份最小 GOP 定义。
 * 字段顺序必须与 UEFI 规范一致，否则读出来的帧缓冲参数是错的。
 */
typedef enum {
    GopPixelRedGreenBlueReserved = 0,
    GopPixelBlueGreenRedReserved = 1,
    GopPixelBitMask              = 2,
    GopPixelBltOnly              = 3,
    GopPixelFormatMax            = 4
} gop_pixel_format_t;

typedef struct {
    UINT32 RedMask;
    UINT32 GreenMask;
    UINT32 BlueMask;
    UINT32 ReservedMask;
} gop_pixel_bitmask_t;

typedef struct {
    UINT32 Version;
    UINT32 HorizontalResolution;
    UINT32 VerticalResolution;
    gop_pixel_format_t PixelFormat;
    gop_pixel_bitmask_t PixelInformation;
    UINT32 PixelsPerScanLine;
} gop_mode_info_t;

typedef struct {
    UINT32 MaxMode;
    UINT32 Mode;
    gop_mode_info_t *Info;
    UINTN SizeOfInfo;
    EFI_PHYSICAL_ADDRESS FrameBufferBase;
    UINTN FrameBufferSize;
} gop_mode_t;

typedef struct {
    void *QueryMode;
    void *SetMode;
    void *Blt;
    gop_mode_t *Mode;
} gop_protocol_t;

/*
 * 手写的 GOP 结构与固件返回的二进制布局必须完全一致。
 * 在编译期把大小和关键偏移钉死，避免字段顺序写错时
 * 读出一组错误的帧缓冲参数。
 */
_Static_assert(sizeof(gop_mode_info_t) == 36, "GOP mode info size");
_Static_assert(__builtin_offsetof(gop_mode_info_t, PixelsPerScanLine) == 32,
               "GOP PixelsPerScanLine offset");
_Static_assert(sizeof(gop_mode_t) == 40, "GOP mode size");
_Static_assert(__builtin_offsetof(gop_mode_t, Info) == 8, "GOP mode Info offset");
_Static_assert(__builtin_offsetof(gop_mode_t, FrameBufferBase) == 24,
               "GOP FrameBufferBase offset");
_Static_assert(sizeof(gop_protocol_t) == 32, "GOP protocol size");
_Static_assert(__builtin_offsetof(gop_protocol_t, Mode) == 24, "GOP Mode offset");

static EFI_GUID gop_guid = {
    0x9042a9de, 0x23dc, 0x4a38,
    { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a }
};

#define KERNEL_PATH     L"\\kernel.elf"
#define MAX_KERNEL_SIZE (16u * 1024u * 1024u)
#define PAGE_SIZE       0x1000ULL

/* ---------------- 串口 ---------------- */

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

#define COM1 0x3F8

/* 虚拟机没有配置串口时，不能死等 LSR 的发送保持位 */
static int serial_alive = 1;

static void serial_init(void)
{
    serial_alive = 1;
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x01);
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x03);
}

static void serial_putc(char c)
{
    if (!serial_alive) {
        return;
    }
    for (volatile UINT32 spin = 0; spin < 200000u; spin++) {
        if ((inb(COM1 + 5) & 0x20) != 0) {
            outb(COM1, (UINT8)c);
            return;
        }
    }
    /* 超时：视为没有串口，后续只走屏幕，不再阻塞启动 */
    serial_alive = 0;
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

/* ---------------- 日志与停机 ---------------- */

static void halt_forever(void)
{
    /*
     * 不用 hlt：如果中断被关闭，hlt 会让 VMware 判定
     * "客户机操作系统已禁用 CPU"。忙等更安全，便于我们看日志。
     */
    for (;;) {
        __asm__ volatile ("pause");
    }
}

/* ---------------- 时间戳与日志 ---------------- */

/* ExitBootServices 之后固件服务失效，必须关闭屏幕输出 */
static int g_screen = 1;

static void clock_str(char *out)
{
    EFI_TIME now;

    if (EFI_ERROR(uefi_call_wrapper(RT->GetTime, 2, &now, NULL))) {
        const char *unknown = "??:??:??.???";
        for (int i = 0; i < 12; i++) {
            out[i] = unknown[i];
        }
        out[12] = 0;
        return;
    }

    int n = 0;
    out[n++] = (char)('0' + (now.Hour / 10) % 10);
    out[n++] = (char)('0' + now.Hour % 10);
    out[n++] = ':';
    out[n++] = (char)('0' + (now.Minute / 10) % 10);
    out[n++] = (char)('0' + now.Minute % 10);
    out[n++] = ':';
    out[n++] = (char)('0' + (now.Second / 10) % 10);
    out[n++] = (char)('0' + now.Second % 10);
    out[n++] = '.';
    UINT32 ms = now.Nanosecond / 1000000U;
    out[n++] = (char)('0' + (ms / 100) % 10);
    out[n++] = (char)('0' + (ms / 10) % 10);
    out[n++] = (char)('0' + ms % 10);
    out[n] = 0;
}

static void hex_str(UINT64 value, char *out)
{
    static const char digits[] = "0123456789abcdef";

    out[0] = '0';
    out[1] = 'x';
    for (int i = 0; i < 16; i++) {
        out[2 + i] = digits[(value >> (60 - 4 * i)) & 0xF];
    }
    out[18] = 0;
}

/* 把窄字符串转成 CHAR16 后交给固件控制台；超过 127 字节截断 */
static void screen_puts(const char *s)
{
    CHAR16 buf[128];
    int n = 0;

    if (!g_screen) {
        return;
    }

    while (*s && n < 127) {
        buf[n++] = (CHAR16)(UINT8)*s++;
    }
    buf[n] = 0;
    Print(L"%s", buf);
}

static void trace(const char *msg)
{
    char clock[16];
    clock_str(clock);

    serial_puts("[boot ");
    serial_puts(clock);
    serial_puts("] ");
    serial_puts(msg);
    serial_puts("\n");

    screen_puts("[boot ");
    screen_puts(clock);
    screen_puts("] ");
    screen_puts(msg);
    screen_puts("\r\n");
}

static void trace_hex(const char *label, UINT64 value)
{
    char clock[16];
    char hex[19];

    clock_str(clock);
    hex_str(value, hex);

    serial_puts("[boot ");
    serial_puts(clock);
    serial_puts("] ");
    serial_puts(label);
    serial_puts(" = ");
    serial_puts(hex);
    serial_puts("\n");

    screen_puts("[boot ");
    screen_puts(clock);
    screen_puts("] ");
    screen_puts(label);
    screen_puts(" = ");
    screen_puts(hex);
    screen_puts("\r\n");
}

static void fail(const char *msg, EFI_STATUS status)
{
    char clock[16];
    char hex[19];

    clock_str(clock);
    hex_str((UINT64)status, hex);

    serial_puts("\n[boot ");
    serial_puts(clock);
    serial_puts("] ERROR: ");
    serial_puts(msg);
    serial_puts(" (status ");
    serial_puts(hex);
    serial_puts(")\n");

    screen_puts("\r\n[boot ");
    screen_puts(clock);
    screen_puts("] ERROR: ");
    screen_puts(msg);
    screen_puts(" (status ");
    screen_puts(hex);
    screen_puts(")\r\n");

    halt_forever();
}

/* ---------------- ELF ---------------- */

static int elf_magic_ok(const unsigned char *ident)
{
    return ident[EI_MAG0] == ELFMAG0 &&
           ident[EI_MAG1] == ELFMAG1 &&
           ident[EI_MAG2] == ELFMAG2 &&
           ident[EI_MAG3] == ELFMAG3;
}

/*
 * 一次性分配整个内核跨度，再逐段拷贝。
 * 不按段分别 AllocateAddress：相邻段可能落在同一页，
 * 第二次分配会因为页面已被占用而失败。
 */
static EFI_STATUS load_kernel_exec(Elf64_Ehdr *eh, UINT64 *out_base, UINT64 *out_size)
{
    UINT64 lo = ~0ULL;
    UINT64 hi = 0;

    for (UINTN i = 0; i < eh->e_phnum; i++) {
        Elf64_Phdr *ph = (Elf64_Phdr *)((UINT8 *)eh + eh->e_phoff +
                                        i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) {
            continue;
        }
        UINT64 dst = ph->p_paddr ? ph->p_paddr : ph->p_vaddr;
        if (dst < lo) {
            lo = dst;
        }
        if (dst + ph->p_memsz > hi) {
            hi = dst + ph->p_memsz;
        }
    }

    if (hi == 0) {
        return EFI_LOAD_ERROR;
    }

    UINT64 start = lo & ~(PAGE_SIZE - 1);
    UINT64 end   = (hi + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    UINTN pages  = (UINTN)((end - start) / PAGE_SIZE);

    EFI_PHYSICAL_ADDRESS addr = start;
    EFI_STATUS st = uefi_call_wrapper(BS->AllocatePages, 4,
                                      AllocateAddress, EfiLoaderData,
                                      pages, &addr);
    if (EFI_ERROR(st)) {
        trace_hex("AllocateAddress failed at", start);
        return st;
    }

    for (UINTN i = 0; i < eh->e_phnum; i++) {
        Elf64_Phdr *ph = (Elf64_Phdr *)((UINT8 *)eh + eh->e_phoff +
                                        i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD || ph->p_memsz == 0) {
            continue;
        }
        UINT64 dst = ph->p_paddr ? ph->p_paddr : ph->p_vaddr;
        ZeroMem((void *)(UINTN)dst, (UINTN)ph->p_memsz);
        CopyMem((void *)(UINTN)dst, (UINT8 *)eh + ph->p_offset,
                (UINTN)ph->p_filesz);
        trace_hex("segment at", dst);
    }

    *out_base = start;
    *out_size = end - start;
    return EFI_SUCCESS;
}

/* ---------------- 入口 ---------------- */

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *systab)
{
    InitializeLib(image, systab);

    Print(L"[BigSmallBird] HELLO UEFI\r\n");
    Print(L"[boot] loader up\r\n");

    serial_init();
    trace("start");

    /* 1. 找到启动卷 */
    EFI_LOADED_IMAGE *li = NULL;
    EFI_STATUS st = uefi_call_wrapper(BS->HandleProtocol, 3, image,
                                      &LoadedImageProtocol, (void **)&li);
    if (EFI_ERROR(st) || li == NULL) {
        fail("HandleProtocol(LoadedImage)", st);
    }
    trace("loaded image ok");

    EFI_FILE *root = LibOpenRoot(li->DeviceHandle);
    if (root == NULL) {
        fail("LibOpenRoot", 0);
    }
    trace("boot volume opened");

    /* 2. 读取 kernel.elf */
    EFI_FILE *file = NULL;
    st = uefi_call_wrapper(root->Open, 5, root, &file,
                           KERNEL_PATH, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(st)) {
        fail("open \\kernel.elf", st);
    }
    trace("kernel.elf opened");

    void *buf = NULL;
    st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData,
                           MAX_KERNEL_SIZE, &buf);
    if (EFI_ERROR(st)) {
        fail("AllocatePool(kernel buffer)", st);
    }

    UINTN total = 0;
    for (;;) {
        UINTN chunk = MAX_KERNEL_SIZE - total;
        if (chunk == 0) {
            fail("kernel.elf too large", 0);
        }
        st = uefi_call_wrapper(file->Read, 3, file, &chunk,
                               (UINT8 *)buf + total);
        if (EFI_ERROR(st)) {
            fail("read kernel.elf", st);
        }
        if (chunk == 0) {
            break;
        }
        total += chunk;
    }
    uefi_call_wrapper(file->Close, 1, file);
    trace_hex("kernel.elf size", total);

    /* 3. 校验 ELF */
    Elf64_Ehdr *eh = (Elf64_Ehdr *)buf;
    if (!elf_magic_ok(eh->e_ident)) {
        fail("not an ELF file", 0);
    }
    if (eh->e_ident[EI_CLASS] != ELFCLASS64) {
        fail("not ELF64", 0);
    }
    if (eh->e_machine != EM_X86_64) {
        fail("not x86_64", 0);
    }
    if (eh->e_type != ET_EXEC) {
        fail("kernel must be ET_EXEC (PIE comes later)", 0);
    }
    trace_hex("entry", eh->e_entry);

    /* 4. 加载各段 */
    UINT64 image_base = 0;
    UINT64 image_size = 0;
    st = load_kernel_exec(eh, &image_base, &image_size);
    if (EFI_ERROR(st)) {
        fail("load kernel segments", st);
    }
    trace_hex("image base", image_base);
    trace_hex("image size", image_size);

    /* 5. 构造 boot_info */
    struct boot_info *bi = NULL;
    st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData,
                           sizeof(*bi), (void **)&bi);
    if (EFI_ERROR(st)) {
        fail("AllocatePool(boot_info)", st);
    }
    ZeroMem(bi, sizeof(*bi));
    bi->magic      = BOOT_INFO_MAGIC;
    bi->image_base = image_base;
    bi->image_size = image_size;

    /* 5.1 查询 GOP，把帧缓冲参数交给内核 */
    gop_protocol_t *gop = NULL;
    st = uefi_call_wrapper(BS->LocateProtocol, 3, &gop_guid,
                           NULL, (void **)&gop);
    if (!EFI_ERROR(st) && gop != NULL && gop->Mode != NULL && gop->Mode->Info != NULL) {
        gop_mode_info_t *info = gop->Mode->Info;

        bi->fb_addr   = (UINT64)gop->Mode->FrameBufferBase;
        bi->fb_width  = info->HorizontalResolution;
        bi->fb_height = info->VerticalResolution;
        bi->fb_pitch  = (UINT64)info->PixelsPerScanLine * 4;
        bi->fb_bpp    = 32;
        bi->fb_format = (info->PixelFormat == GopPixelBlueGreenRedReserved) ? 0 : 1;

        trace_hex("framebuffer", bi->fb_addr);
        trace_hex("fb width",    bi->fb_width);
        trace_hex("fb height",   bi->fb_height);
    } else {
        trace("no GOP, screen output disabled");
    }

    /* 6. 内存映射 —— 必须在退出前拿到，key 用于 ExitBootServices */
    UINTN mm_size = 0;
    UINTN mm_key = 0;
    UINTN mm_desc_size = 0;
    UINT32 mm_desc_ver = 0;
    EFI_MEMORY_DESCRIPTOR *mmap = NULL;

    uefi_call_wrapper(BS->GetMemoryMap, 5, &mm_size, NULL,
                      &mm_key, &mm_desc_size, &mm_desc_ver);
    if (mm_size == 0) {
        fail("GetMemoryMap size", 0);
    }
    mm_size += 8 * mm_desc_size;

    st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData,
                           mm_size, (void **)&mmap);
    if (EFI_ERROR(st)) {
        fail("AllocatePool(memory map)", st);
    }

    st = uefi_call_wrapper(BS->GetMemoryMap, 5, &mm_size, mmap,
                           &mm_key, &mm_desc_size, &mm_desc_ver);
    if (EFI_ERROR(st)) {
        fail("GetMemoryMap", st);
    }

    bi->mmap_addr      = (UINT64)(UINTN)mmap;
    bi->mmap_size      = mm_size;
    bi->mmap_desc_size = mm_desc_size;
    bi->mmap_desc_ver  = mm_desc_ver;
    trace_hex("mmap size", mm_size);

    UINT64 entry_addr = eh->e_entry;

    /* 7. 退出 Boot Services（失败时重新取 map 再试）
     *
     * 注意：st 同时被 GetMemoryMap 重试复用，不能用它判断退出是否成功。
     * 用独立的 exited 标志记录，只有 ExitBootServices 真正成功才允许跳转。 */
    trace("exiting boot services");
    int exited = 0;
    EFI_STATUS exit_status = EFI_SUCCESS;
    for (int attempt = 0; attempt < 8 && !exited; attempt++) {
        exit_status = uefi_call_wrapper(BS->ExitBootServices, 2, image, mm_key);
        if (!EFI_ERROR(exit_status)) {
            exited = 1;
            break;
        }

        /*
         * 传 NULL 缓冲区只查询大小：固件按规范返回 EFI_BUFFER_TOO_SMALL
         * 并写入所需字节数，这是正常结果，不是错误，不能当失败处理。
         */
        UINTN new_size = 0;
        EFI_STATUS mm_st = uefi_call_wrapper(BS->GetMemoryMap, 5, &new_size, NULL,
                                             &mm_key, &mm_desc_size, &mm_desc_ver);
        if (new_size == 0) {
            fail("GetMemoryMap retry(size)", mm_st);
        }
        new_size += 8 * mm_desc_size;

        EFI_MEMORY_DESCRIPTOR *new_map = NULL;
        mm_st = uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData,
                                  new_size, (void **)&new_map);
        if (EFI_ERROR(mm_st) || new_map == NULL) {
            fail("AllocatePool(memory map retry)", mm_st);
        }
        mm_st = uefi_call_wrapper(BS->GetMemoryMap, 5, &new_size, new_map,
                                  &mm_key, &mm_desc_size, &mm_desc_ver);
        if (EFI_ERROR(mm_st)) {
            fail("GetMemoryMap retry", mm_st);
        }

        mmap = new_map;
        mm_size = new_size;
        bi->mmap_addr      = (UINT64)(UINTN)mmap;
        bi->mmap_size      = mm_size;
        bi->mmap_desc_size = mm_desc_size;
        bi->mmap_desc_ver  = mm_desc_ver;
    }
    if (!exited) {
        fail("ExitBootServices", exit_status);
    }

    /* 固件服务已经失效：从这里开始只能写串口 */
    g_screen = 0;
    __asm__ volatile ("cli" ::: "memory");
    serial_puts("\n[boot] boot services exited\n");

    /* 8. 跳转。loader 与内核都是 SysV，boot_info 走 RDI */
    typedef void (*kernel_entry_t)(struct boot_info *);
    kernel_entry_t entry = (kernel_entry_t)(UINTN)entry_addr;

    serial_puts("[boot] jumping to kernel\n");
    entry(bi);

    halt_forever();
    return EFI_SUCCESS;
}
