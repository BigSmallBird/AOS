# ============================================================
#  微型操作系统 — Phase 0
#  构建环境：WSL2 / Ubuntu (x86_64)
#  loader 使用 gnu-efi，产物：build/os.iso（UEFI 可启动）
# ============================================================

# 优先 gcc，没有则用 clang（gnu-efi 对两者都兼容）
CC       := $(shell command -v gcc 2>/dev/null || command -v clang 2>/dev/null || echo gcc)
LD       := ld
OBJCOPY  := objcopy
QEMU     ?= qemu-system-x86_64

# OVMF 固件路径：Ubuntu 22.04+ 常见为 OVMF_CODE_4M.fd
OVMF ?= $(firstword $(wildcard \
        /usr/share/OVMF/OVMF_CODE.fd \
        /usr/share/OVMF/OVMF_CODE_4M.fd \
        /usr/share/qemu/edk2-x86_64-code.fd))

# gnu-efi 的 crt0 和链接脚本：不同发行版路径不同，自动定位
EFI_CRT0 := $(firstword $(shell find /usr/lib -name 'crt0-efi-x86_64.o' 2>/dev/null))
EFI_LDS  := $(firstword $(shell find /usr/lib -name 'elf_x86_64_efi.lds' 2>/dev/null))
EFI_LIBDIR := $(dir $(EFI_CRT0))

ifeq ($(EFI_CRT0),)
$(warning gnu-efi not found; install with: sudo apt install gnu-efi)
endif

ifeq ($(OVMF),)
$(warning OVMF firmware not found; override with OVMF=/path/to/OVMF_CODE.fd)
endif

BUILD := build

EFI_CFLAGS := -I/usr/include/efi -I/usr/include/efi/x86_64 -Iinclude \
              -fPIC -fshort-wchar -ffreestanding \
              -fno-stack-protector -mno-red-zone \
              -O2 -Wall

all: $(BUILD)/os.iso $(BUILD)/kernel.elf

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/boot.o: boot/main.c | $(BUILD)
	$(CC) $(EFI_CFLAGS) -c $< -o $@

$(BUILD)/BOOTX64.EFI: $(BUILD)/boot.o
	$(LD) -nostdlib -znocombreloc -T $(EFI_LDS) -shared -Bsymbolic \
	      -o $(BUILD)/boot.so $(EFI_CRT0) $< \
	      -L$(EFI_LIBDIR) -L/usr/lib -lefi -lgnuefi
	$(OBJCOPY) -j .text -j .sdata -j .data -j .dynamic -j .dynsym \
	           -j .rel -j .rela -j .reloc \
	           --target=efi-app-x86_64 $(BUILD)/boot.so $@

# ---------------- 内核（ELF64） ----------------

# 内核优先用 clang；没有则退到 gcc（x86_64 主机上两者都产出 ELF）
KCC := $(shell command -v clang 2>/dev/null || command -v gcc 2>/dev/null || echo clang)

KCFLAGS := -m64 -ffreestanding -fno-builtin -fno-stack-protector \
           -fno-pic -fno-pie -mno-red-zone -mgeneral-regs-only \
           -fno-asynchronous-unwind-tables -Iarch/x86_64/include \
           -O2 -g -Wall -Wextra

KOBJS := $(BUILD)/entry.o $(BUILD)/kmain.o $(BUILD)/kconsole.o \
         $(BUILD)/kserial.o $(BUILD)/kfbcon.o \
         $(BUILD)/gdt.o $(BUILD)/idt.o $(BUILD)/isr.o $(BUILD)/exceptions.o \
         $(BUILD)/pic.o $(BUILD)/irq.o $(BUILD)/timer.o $(BUILD)/pmm.o \
         $(BUILD)/vmm.o $(BUILD)/kstring.o

$(BUILD)/entry.o: kernel/entry.S | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/kmain.o: kernel/main.c kernel/console.h include/boot_info.h mm/pmm.h mm/vmm.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Ikernel -Imm -c $< -o $@

$(BUILD)/kconsole.o: kernel/console.c kernel/console.h drivers/serial.h drivers/fbcon.h include/boot_info.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Ikernel -Idrivers -c $< -o $@

$(BUILD)/kserial.o: drivers/serial.c drivers/serial.h arch/x86_64/include/asm/io.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Idrivers -c $< -o $@

$(BUILD)/kfbcon.o: drivers/fbcon.c drivers/fbcon.h drivers/font8x16.h include/boot_info.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Idrivers -c $< -o $@

$(BUILD)/gdt.o: arch/x86_64/gdt.c arch/x86_64/include/asm/gdt.h | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/idt.o: arch/x86_64/idt.c arch/x86_64/include/asm/idt.h arch/x86_64/include/asm/registers.h | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/isr.o: arch/x86_64/isr.S | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/exceptions.o: arch/x86_64/exceptions.c arch/x86_64/include/asm/registers.h kernel/console.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Ikernel -c $< -o $@

$(BUILD)/pic.o: arch/x86_64/pic.c arch/x86_64/include/asm/pic.h arch/x86_64/include/asm/io.h | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/irq.o: arch/x86_64/irq.c arch/x86_64/include/asm/irq.h arch/x86_64/include/asm/interrupts.h arch/x86_64/include/asm/pic.h | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/timer.o: arch/x86_64/timer.c arch/x86_64/include/asm/timer.h kernel/console.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Ikernel -c $< -o $@

$(BUILD)/pmm.o: mm/pmm.c mm/pmm.h include/boot_info.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Imm -c $< -o $@

$(BUILD)/vmm.o: mm/vmm.c mm/vmm.h mm/pmm.h include/boot_info.h | $(BUILD)
	$(KCC) $(KCFLAGS) -Iinclude -Imm -c $< -o $@

$(BUILD)/kstring.o: kernel/string.c | $(BUILD)
	$(KCC) $(KCFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KOBJS) kernel/linker.ld
	$(LD) -m elf_x86_64 -T kernel/linker.ld -z max-page-size=0x1000 -o $@ $(KOBJS)

$(BUILD)/esp.img: $(BUILD)/BOOTX64.EFI $(BUILD)/kernel.elf tools/mkesp.sh
	sh tools/mkesp.sh

$(BUILD)/os.iso: $(BUILD)/esp.img tools/mkiso.sh
	sh tools/mkiso.sh

run: $(BUILD)/os.iso
	$(QEMU) -M q35 -m 512M -bios $(OVMF) -cdrom $(BUILD)/os.iso \
	        -serial stdio -display none -no-reboot

test: $(BUILD)/os.iso
	OVMF="$(OVMF)" QEMU="$(QEMU)" sh tools/test.sh

clean:
	rm -rf $(BUILD)

.PHONY: all run test clean
