#!/bin/sh
# 无头启动 QEMU，抓串口日志并断言
set -eu

BUILD=build
LOG="$BUILD/serial.log"
OVMF=${OVMF:-/usr/share/OVMF/OVMF_CODE.fd}
QEMU=${QEMU:-qemu-system-x86_64}

rm -f "$LOG"

"$QEMU" -M q35 -m 512M -bios "$OVMF" \
    -cdrom "$BUILD/os.iso" \
    -serial "file:$LOG" \
    -display none -no-reboot >/dev/null 2>&1 &

PID=$!
sleep 8
kill "$PID" 2>/dev/null || true
wait "$PID" 2>/dev/null || true

echo "----- serial -----"
cat "$LOG" 2>/dev/null || true
echo "------------------"

if grep -q "jumping to kernel" "$LOG" 2>/dev/null &&
   grep -q "\[os\] hello from kernel" "$LOG" 2>/dev/null &&
   grep -q "\[os\] ticks" "$LOG" 2>/dev/null; then
    echo "TEST PASS"
else
    echo "TEST FAIL"
    exit 1
fi
