/*
 * kernel/linker.ld — 内核链接脚本
 *
 * 第一阶段用固定物理地址 0x100000，内核类型 ET_EXEC。
 * 等 loader 跑通后，再切换到 ET_DYN（PIE）+ 重定位。
 */
ENTRY(_start)
OUTPUT_FORMAT(elf64-x86-64)

SECTIONS
{
    . = 0x100000;

    .text : ALIGN(0x1000) {
        KEEP(*(.text.entry))
        *(.text .text.*)
    }

    .rodata : ALIGN(0x1000) {
        *(.rodata .rodata.*)
    }

    .data : ALIGN(0x1000) {
        *(.data .data.*)
    }

    .bss : ALIGN(0x1000) {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        __bss_end = .;
    }

    /DISCARD/ : {
        *(.eh_frame)
        *(.comment)
        *(.note .note.*)
    }
}
