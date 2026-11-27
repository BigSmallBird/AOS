#!/bin/sh
# 生成 El Torito UEFI 启动 ISO
set -eu

BUILD=build
ROOT="$BUILD/iso_root"

rm -rf "$ROOT"
mkdir -p "$ROOT"

# 引导镜像必须放在 ISO 树里，xorriso 用 -e 引用它
cp "$BUILD/esp.img" "$ROOT/efi.img"

xorriso -as mkisofs -o "$BUILD/os.iso" \
    -e efi.img -no-emul-boot \
    -R -J "$ROOT"
