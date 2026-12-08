#!/bin/sh
# QEMU ECM load test with a manual DHCP client, so it does not depend on
# daemond starting dhcpcd.
set -eu

efi=${1:-/tmp/opencode/rebuild/kernel/src/efi/uki/astia-uki.efi}
work=${ASTIA_USBNET_RUN:-/tmp/opencode/astia-usbnet-load}
qemu=${QEMU:-qemu-system-x86_64}
ovmf_code=${OVMF_CODE:-/usr/share/ovmf/x64/OVMF_CODE.4m.fd}
ovmf_vars=${OVMF_VARS:-/usr/share/ovmf/x64/OVMF_VARS.4m.fd}
url=${URL:-http://10.0.2.2:8001/large.bin}

rm -rf "$work"
mkdir -p "$work"
cp "$ovmf_vars" "$work/OVMF_VARS.fd"
truncate -s 64M "$work/esp.img"
mformat -i "$work/esp.img" -m 0xf8 ::
mmd -i "$work/esp.img" ::/EFI ::/EFI/BOOT
mcopy -i "$work/esp.img" "$efi" ::/EFI/BOOT/BOOTX64.EFI

mkfifo "$work/serial.in" "$work/serial.out"

"$qemu" \
    -machine q35 -m 512 -display none -no-reboot \
    -device qemu-xhci,id=xhci \
    -device usb-net,netdev=n0 \
    -netdev user,id=n0 \
    -drive if=pflash,format=raw,readonly=on,file="$ovmf_code" \
    -drive if=pflash,format=raw,file="$work/OVMF_VARS.fd" \
    -drive if=virtio,format=raw,file="$work/esp.img" \
    -serial pipe:"$work/serial" -monitor none \
    >"$work/qemu.out" 2>"$work/qemu.err" &
qpid=$!

cat "$work/serial.out" >"$work/serial.log" &
cpid=$!

(
    sleep 15
    printf 'netctl link\r'
    sleep 2
    printf 'netctl show\r'
    sleep 2
    printf 'dhcpcd -1 -v -i eth0\r'
    sleep 25
    printf 'netctl show\r'
    sleep 2
    printf 'curl -4 -m 30 -o /dev/null %s\r' "$url"
    sleep 32
    printf 'netctl show\r'
    sleep 2
    printf 'poweroff\r'
    sleep 3
    kill "$qpid" 2>/dev/null || true
) >"$work/serial.in" &

wait "$qpid" 2>/dev/null || true
kill "$cpid" 2>/dev/null || true
echo done >"$work/test.done"
