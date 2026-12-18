# Wi-Fi stack architecture

## Components

| Layer | Where | Role |
| --- | --- | --- |
| PCI driver | `kernel/modules/intel8265/` (built into `wifi.km`) | Intel 8265 transport: BAR0 and APM bring-up, FH RX/TX queues, firmware TLV loading, SCD command queue, MAC setup |
| Wi-Fi control plane | `kernel/modules/wifi/` | device registry (`core.cpp`), Astia netlink family (`netlink.cpp`), hwsim simulator, WPA2/EAPOL crypto helpers and the module entry point |
| Netlink ABI | `kernel/include/astia/api/wifi.h` | Astia-specific fixed-width structs (not Linux wire compatible) |
| Supplicant | `wpad` | configuration and BSS selection, WPA2 4-way handshake, SAE, daemon control socket, D-Bus |
| CLI | `netctl` | thin client over the netlink ABI and the wpad control socket |

## Netlink ABI

The Wi-Fi family carries `SCAN`, `CONNECT`, `DISCONNECT`, `EAPOL` (events),
`EAPOL_SEND` and `SET_KEY`, with EAPOL events delivered on
`ASTIA_WIFI_EAPOL_GROUP`.  Bodies are fixed-width little-endian structs:
`astia_wifi_interface`, `astia_wifi_connect`, `astia_wifi_eapol`,
`astia_wifi_key`, `astia_wifi_bss`.  There is no nl80211 compatibility.

## Connect flow (station)

1. `netctl wifi scan` sends `SCAN`; the driver (or hwsim) fills
   `astia_wifi_bss` rows and sends them back.
2. `netctl wifi connect` drives `wpad` (daemon or one-shot exec).  wpad picks
   the strongest known BSS whose SSID and security match the configuration.
3. wpad sends `CONNECT`; the driver associates and EAPOL frames arrive on the
   EAPOL group.
4. The wpad handshake derives PTK/GTK and installs them with `SET_KEY`;
   connection state goes back to userspace.

## 8265 bring-up path

APM init, FH RX/TX rings, firmware TLV parse and upload (the runtime image is
booted cold), ALIVE notification, SCD command-queue programming only after
ALIVE is consumed, host commands with the wide header (group != 0), then the
radio is registered with the control plane.  The MAC address comes from the
WFMP registers; paging blocks and the shared-memory configuration are sent
and accepted by the firmware.

## Known limits

- The SCD command queue stops after at most two fetched TFDs.  Every
  comparable register matches a healthy iwlwifi run; iwlwifi itself has no
  revive path and restarts the firmware on a stuck queue.
- A warm restart of a running uCode never releases the CPU again (parked).
- PCIe FLR is not advertised by the 8265, and iwlwifi register ground truth
  needs root on the host.
- wpad has the SAE dragonfly exchange and P-256 arithmetic, but the kernel ABI
  has no SAE authentication frame path yet.
- The AR9271 USB dongle is a test AP for validation, not a driver target.

## Testing

- hwsim: the kernel simulator provides a virtual AP so wpad can be exercised
  end to end in QEMU.
- Ground-truth VM: a root Arch Linux guest with the 8265 passed through runs
  stock iwlwifi for register and command comparisons.
- Hotspot harness: hostapd and dnsmasq configuration on the AR9271 dongle for
  later control-plane validation.
