#!/bin/sh
# 生成 EFI 系统分区镜像
set -eu

BUILD=build
IMG="$BUILD/esp.img"

rm -f "$IMG"

# 16 MiB = 64 柱面 × 16 磁头 × 32 扇区 × 512 字节
dd if=/dev/zero of="$IMG" bs=1M count=16 2>/dev/null
mformat -i "$IMG" -t 64 -h 16 -n 32 ::

mmd -i "$IMG" ::/EFI
mmd -i "$IMG" ::/EFI/BOOT
mcopy -i "$IMG" "$BUILD/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$IMG" "$BUILD/kernel.elf" ::/kernel.elf
