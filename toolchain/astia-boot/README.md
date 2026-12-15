# Astia UKI boot cycle

Downloads the released UKI from `https://astia.nodivia.pl/astia.uki` to
`/boot/efi/EFI/astia/astia.efi`, validates its checksum, and on every second
Linux boot sets the UEFI `BootNext` entry to Astia and reboots.

## Install

```sh
sudo ./install.sh
```

The installer removes the old `astia-uki-main-dev.efi` (about 60 MB) so the
compressed image fits on the ESP, creates the `Astia` UEFI entry, pulls the
current image once, and enables:

- `astia-uki-pull.service` — waits for `network-online.target` at boot, then
  pulls the image
- `astia-boot-cycle.service` — runs after the pull and alternates the target

If the desktop uses NetworkManager, the installer also enables
`NetworkManager-wait-online.service` so `network-online.target` means a real
connection. The pull script waits up to two minutes for DNS/TLS in any case.

## State

The boot counter and the last boot id live in `/var/lib/astia-boot-cycle/`.
Delete `count` to restart the alternation from a normal Linux boot.

## Disable

```sh
sudo systemctl disable astia-boot-cycle.service
```

The pull timer can stay enabled to keep the image current.
