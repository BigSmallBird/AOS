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

static void serial_init(void)
{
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

static void serial_hex(UINT64 value)
{
    static const char digits[] = "0123456789abcdef";

    serial_puts("0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        serial_putc(digits[(value >> shift) & 0xF]);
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

static void trace(const char *msg)
{
    serial_puts("[boot] ");
    serial_puts(msg);
    serial_puts("\n");
}

static void trace_hex(const char *label, UINT64 value)
{
    serial_puts("[boot] ");
    serial_puts(label);
    serial_puts(" = ");
    serial_hex(value);
    serial_puts("\n");
}

static void fail(const char *msg, EFI_STATUS status)
{
    serial_puts("\n[boot] ERROR: ");
    serial_puts(msg);
    serial_puts(" (status ");
    serial_hex((UINT64)status);
    serial_puts(")\n");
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

    /* 7. 退出 Boot Services（失败时重新取 map 再试） */
    trace("exiting boot services");
    for (int attempt = 0; attempt < 8; attempt++) {
        st = uefi_call_wrapper(BS->ExitBootServices, 2, image, mm_key);
        if (!EFI_ERROR(st)) {
            break;
        }

        UINTN new_size = 0;
        uefi_call_wrapper(BS->GetMemoryMap, 5, &new_size, NULL,
                          &mm_key, &mm_desc_size, &mm_desc_ver);
        new_size += 8 * mm_desc_size;

        EFI_MEMORY_DESCRIPTOR *new_map = NULL;
        uefi_call_wrapper(BS->AllocatePool, 3, EfiLoaderData,
                          new_size, (void **)&new_map);
        st = uefi_call_wrapper(BS->GetMemoryMap, 5, &new_size, new_map,
                               &mm_key, &mm_desc_size, &mm_desc_ver);
        if (EFI_ERROR(st)) {
            fail("GetMemoryMap retry", st);
        }

        mmap = new_map;
        mm_size = new_size;
        bi->mmap_addr      = (UINT64)(UINTN)mmap;
        bi->mmap_size      = mm_size;
        bi->mmap_desc_size = mm_desc_size;
        bi->mmap_desc_ver  = mm_desc_ver;
    }
    if (EFI_ERROR(st)) {
        fail("ExitBootServices", st);
    }

    serial_puts("\n[boot] boot services exited\n");

    /* 8. 跳转。loader 与内核都是 SysV，boot_info 走 RDI */
    typedef void (*kernel_entry_t)(struct boot_info *);
    kernel_entry_t entry = (kernel_entry_t)(UINTN)entry_addr;

    trace("jumping to kernel");
    entry(bi);

    halt_forever();
    return EFI_SUCCESS;
}
