# ============================================================
#  微型操作系统 — Phase 0
#  构建环境：WSL2 / Ubuntu (x86_64)
#  产物：build/os.iso（UEFI 可启动）
# ============================================================

CLANG    ?= clang
LLD_LINK ?= lld-link
QEMU     ?= qemu-system-x86_64

# OVMF 固件路径：Ubuntu 22.04+ 常见为 OVMF_CODE_4M.fd
OVMF ?= $(firstword $(wildcard \
        /usr/share/OVMF/OVMF_CODE.fd \
        /usr/share/OVMF/OVMF_CODE_4M.fd \
        /usr/share/qemu/edk2-x86_64-code.fd))

ifeq ($(OVMF),)
$(warning OVMF firmware not found; override with OVMF=/path/to/OVMF_CODE.fd)
endif

BUILD := build

EFI_CFLAGS := --target=x86_64-unknown-windows \
              -ffreestanding \
              -fno-builtin \
              -fno-stack-protector \
              -mno-red-zone \
              -mno-stack-arg-probe \
              -O2 -Wall -Wextra

all: $(BUILD)/os.iso

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/boot.o: boot/main.c | $(BUILD)
	$(CLANG) $(EFI_CFLAGS) -c $< -o $@

$(BUILD)/BOOTX64.EFI: $(BUILD)/boot.o
	$(LLD_LINK) /subsystem:efi_application /entry:efi_main /nodefaultlib /out:$@ $<

$(BUILD)/esp.img: $(BUILD)/BOOTX64.EFI tools/mkesp.sh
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
