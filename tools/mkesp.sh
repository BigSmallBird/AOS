#!/bin/sh
# 生成 FAT16 格式的 EFI 系统分区镜像
set -eu

BUILD=build
IMG="$BUILD/esp.img"

rm -f "$IMG"

# 16 MiB。不指定几何和 FAT 类型：
# mformat 会按文件大小自动选择，UEFI 固件对 FAT12/16/32 都能读。
dd if=/dev/zero of="$IMG" bs=1M count=16 2>/dev/null
mformat -i "$IMG" ::

mmd -i "$IMG" ::/EFI
mmd -i "$IMG" ::/EFI/BOOT
mcopy -i "$IMG" "$BUILD/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
