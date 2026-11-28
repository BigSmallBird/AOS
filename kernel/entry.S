/*
 * kernel/entry.S — 内核入口
 *
 * loader 按 SysV 约定调用这里：
 *   RDI = struct boot_info *
 *
 * 进入时的状态：
 *   - 64 位长模式
 *   - 分页开启（loader 退出 BootServices 时固件的页表仍有效）
 *   - 中断关闭（loader 负责 cli）
 *   - 栈不可依赖，所以第一件事是换成自己的栈
 */
.section .text.entry, "ax"
.global _start
.type _start, @function

_start:
    cli
    leaq stack_top(%rip), %rsp
    xorl %ebp, %ebp

    /* RDI 仍是 boot_info 指针，直接作为 kmain 的第一个参数 */
    call kmain

.Lhalt:
    /* 中断已关闭，不能用 hlt（VMware 会判定客户机禁用 CPU） */
    pause
    jmp .Lhalt

.size _start, . - _start

.section .note.GNU-stack,"",@progbits

.section .bss
.align 16
stack_bottom:
    .skip 0x40000          /* 256 KiB 内核栈 */
stack_top:
