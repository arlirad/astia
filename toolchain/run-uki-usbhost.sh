#!/bin/sh
# Boot an Astia UKI under OVMF and pass one host USB device through
# qemu-xhci.  This lets the USB/NCM driver drive a real phone inside QEMU
# without rebooting the machine that runs the test.
#
# usage: run-uki-usbhost.sh <uki.efi> <hostbus> <hostaddr>
#
# Find the phone with:
#   lsusb -d 18d1:            # Google
#   lsusb -t                  # bus/port tree
#
# If QEMU reports "device busy", release the phone from the Linux cdc
# driver first (replace 1-2 with the phone's sysfs name):
#   echo 1-2 | sudo tee /sys/bus/usb/drivers/usb/unbind
set -eu

efi=${1:-}
hostbus=${2:-}
hostaddr=${3:-}

if [ -z "$efi" ] || [ ! -f "$efi" ] || [ -z "$hostbus" ] || [ -z "$hostaddr" ]; then
    echo "usage: $0 <uki.efi> <hostbus> <hostaddr>" >&2
    exit 2
fi

work=${ASTIA_UKI_USB_RUN:-/tmp/astia-uki-usb-run}
qemu=${QEMU:-qemu-system-x86_64}

ovmf_code=${OVMF_CODE:-}
ovmf_vars=${OVMF_VARS:-}
if [ -z "$ovmf_code" ]; then
    for candidate in \
        /usr/share/OVMF/OVMF_CODE_4M.fd \
        /usr/share/ovmf/x64/OVMF_CODE.4m.fd \
        /usr/share/OVMF/OVMF_CODE.fd; do
        if [ -f "$candidate" ]; then
            ovmf_code=$candidate
            break
        fi
    done
fi
if [ -z "$ovmf_vars" ]; then
    for candidate in \
        /usr/share/OVMF/OVMF_VARS_4M.fd \
        /usr/share/ovmf/x64/OVMF_VARS.4m.fd \
        /usr/share/OVMF/OVMF_VARS.fd; do
        if [ -f "$candidate" ]; then
            ovmf_vars=$candidate
            break
        fi
    done
fi

for command in mformat mmd mcopy; do
    command -v "$command" >/dev/null 2>&1 || {
        echo "$command (mtools) is required" >&2
        exit 2
    }
done
[ -f "$ovmf_code" ] || {
    echo "OVMF code not found; set OVMF_CODE" >&2
    exit 2
}
[ -f "$ovmf_vars" ] || {
    echo "OVMF vars not found; set OVMF_VARS" >&2
    exit 2
}

rm -rf "$work"
mkdir -p "$work"
cp "$ovmf_vars" "$work/OVMF_VARS.fd"
truncate -s 64M "$work/esp.img"
mformat -i "$work/esp.img" -m 0xf8 ::
mmd -i "$work/esp.img" ::/EFI ::/EFI/BOOT
mcopy -i "$work/esp.img" "$efi" ::/EFI/BOOT/BOOTX64.EFI

exec "$qemu" \
    -machine q35 -m 512 -display none -no-reboot \
    -device qemu-xhci,id=xhci \
    -device "usb-host,bus=xhci.0,hostbus=$hostbus,hostaddr=$hostaddr,guest-reset=on" \
    -drive if=pflash,format=raw,readonly=on,file="$ovmf_code" \
    -drive if=pflash,format=raw,file="$work/OVMF_VARS.fd" \
    -drive if=virtio,format=raw,file="$work/esp.img" \
    -serial stdio -monitor none
