/*
 * include/boot_info.h — loader 与内核的唯一共享契约
 *
 * 这个头文件同时被两边的编译单元包含：
 *   - boot/  loader（gnu-efi，SysV ABI）
 *   - kernel/ 内核（裸机）
 *
 * 所以它只能用固定宽度类型，不能依赖任何一侧的私有头文件。
 */
#ifndef BOOT_INFO_H
#define BOOT_INFO_H

#include <stdint.h>

/* 任意固定值，仅用于校验 loader 与内核的版本是否匹配 */
#define BOOT_INFO_MAGIC 0x424F4F54494E464FULL

struct boot_info {
    uint64_t magic;

    /* 固件内存映射（必须在 ExitBootServices 之前复制出来） */
    uint64_t mmap_addr;       /* 物理地址 */
    uint64_t mmap_size;       /* 字节数 */
    uint64_t mmap_desc_size;  /* 每个描述符的字节数 */
    uint32_t mmap_desc_ver;
    uint32_t _pad0;

    /* 帧缓冲（Phase 1 使用，现在保持为 0） */
    uint64_t fb_addr;
    uint32_t fb_width;
    uint32_t fb_height;
    uint32_t fb_pitch;        /* 每行字节数 */
    uint32_t fb_bpp;          /* 每像素位数 */
    uint32_t fb_format;       /* 0 = BGRX, 1 = RGBX */
    uint32_t _pad1;

    /* ACPI（Phase 1 之后使用） */
    uint64_t rsdp;

    /* 内核自身 */
    uint64_t image_base;      /* 实际物理加载地址 */
    uint64_t image_size;      /* 各段总字节数 */
};

#endif /* BOOT_INFO_H */
