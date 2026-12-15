#!/bin/sh
# Install the Astia UKI pull and boot-cycle units on this machine.
#
# Run with sudo from this directory. The pull step removes the legacy 60 MB
# raw image only after the compressed image has been downloaded and verified;
# the boot cycle is enabled afterwards.
set -eu

if [ "$(id -u)" -ne 0 ]; then
    echo "run this installer as root (sudo $0)" >&2
    exit 1
fi

here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)

for command in curl efibootmgr findmnt lsblk sha256sum systemctl; do
    if ! command -v "$command" >/dev/null 2>&1; then
        echo "missing required command: $command" >&2
        exit 1
    fi
done

install -Dm755 "$here/astia-uki-pull" /usr/local/libexec/astia-uki-pull
install -Dm755 "$here/astia-boot-cycle" /usr/local/libexec/astia-boot-cycle
install -Dm644 "$here/astia-uki-pull.service" /etc/systemd/system/astia-uki-pull.service
install -Dm644 "$here/astia-boot-cycle.service" /etc/systemd/system/astia-boot-cycle.service

# Retire the old timer-based setup, if it was installed.
systemctl disable --now astia-uki-pull.timer >/dev/null 2>&1 || true
rm -f /etc/systemd/system/astia-uki-pull.timer

systemctl daemon-reload

# Make the UEFI entry now, so the first cycle does not have to create it.
if ! efibootmgr 2>/dev/null | grep -qi ' astia'; then
    espdev=$(findmnt -no SOURCE /boot/efi)
    disk=/dev/$(lsblk -no PKNAME "$espdev")
    part=$(lsblk -no PARTN "$espdev")

    efibootmgr --create --disk "$disk" --part "$part" \
        --label "Astia" --loader '\EFI\astia\astia.efi' >/dev/null
fi

/usr/local/libexec/astia-uki-pull

# Make network-online.target actually wait for a usable connection before the
# pull starts. The pull script also has a bounded wait for DNS/TLS.
if systemctl list-unit-files --type=service 2>/dev/null |
        grep -q '^NetworkManager-wait-online.service'; then
    systemctl enable --now NetworkManager-wait-online.service >/dev/null 2>&1 || true
elif systemctl list-unit-files --type=service 2>/dev/null |
        grep -q '^systemd-networkd-wait-online.service'; then
    systemctl enable --now systemd-networkd-wait-online.service >/dev/null 2>&1 || true
fi

systemctl enable astia-uki-pull.service
systemctl enable astia-boot-cycle.service

echo
echo "installed. Every second Linux boot will reboot into Astia."
echo "disable with: sudo systemctl disable astia-boot-cycle.service"
echo "image:        /boot/efi/EFI/astia/astia.efi"
