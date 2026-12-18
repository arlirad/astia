# AP mode architecture

## Current state

- hwsim implements an access point inside the kernel: the AP ABI
  (`START_AP`, `STOP_AP`, `ADD_STATION`, `REMOVE_STATION`), scan
  advertisement, station association and an internal authenticator that
  drives the 4-way handshake for the simulated station.
- wpad has the supplicant handshake and, since the authenticator slice,
  `handshake_ap` (message 1, PTK/MIC checks, wrapped GTK, message 4).
- The 8265 driver has no AP support: beacons, AP MAC/PHY contexts and
  per-station firmware entries would need dozens of host commands, far
  beyond what the uCode drains today.

## Goal

A userspace AP daemon in wpad that owns the authenticator role, so AP
policy (PSK, station admission, GTK rotation) lives in one place and the
kernel only moves frames.

## ABI additions

1. Station events.  `ASTIA_NL_WIFI_STATION = 76`, an event row of
   `astia_wifi_station_event { uint32_t index; uint8_t address[6];
   uint8_t aid; uint8_t flags; }` where bit 0 of `flags` means
   associated.  Delivered on `ASTIA_WIFI_STATION_GROUP = 2`.
2. AP EAPOL direction.  The existing `ASTIA_NL_WIFI_EAPOL` and
   `_EAPOL_SEND` stay station-side.  Two new messages carry the AP side
   of the exchange, both with `astia_wifi_eapol` bodies where `index` is
   the station AID:
   - `ASTIA_NL_WIFI_AP_EAPOL = 77` (event: station to AP),
   - `ASTIA_NL_WIFI_AP_EAPOL_SEND = 78` (request: AP to station).

## hwsim routing

- When an AP is started through the ABI, association emits the station
  event and the internal authenticator is disabled; the device becomes a
  relay: station EAPOL (`EAPOL_SEND`) is re-emitted as `AP_EAPOL`, and
  `AP_EAPOL_SEND` is delivered to the station as `EAPOL`.
- Without a started AP, the existing built-in simulated AP keeps working
  so the supplicant tests stay unchanged.
- Keys: `SET_KEY` stays station-side; the AP daemon's keys are stored in
  the hwsim station table (they are only used by the simulation).

## wpad AP daemon

- `wpad ap-serve <ifindex> <ssid> [passphrase] [channel]` starts the AP,
  subscribes to station and AP EAPOL events, keeps one `handshake_ap`
  per station and installs keys after message 4.
- `handshake_ap` becomes per-station state (PMK, ANonce, PTK, GTK) with
  no globals.
- Control socket verbs: `ap-status`, `ap-kick <aid>`.

## hwsim data path

hwsim is a control-plane simulation: it has no netdev and no frame
TX/RX path, so real traffic through the AP (for example an echo
exchange between station and AP) cannot be exercised there.  Adding a
data path would mean a separate network-stack integration; the current
harness validates association and the 4-way handshake only.

## Driver gaps (8265)

Real AP support needs beacon templates and a broadcast station, an AP MAC
context, PHY context, per-station `ADD_STA` and key upload.  That is only
reachable after the SCD command-queue ceiling is solved; hwsim remains
the AP testbed until then.

## Test plan

- hwsim E2E: `wpad ap-serve` plus the supplicant client, full 4-way and
  key installation, then a second station.
- Regression: the internal simulated AP tests stay green until the
  routing lands.

## Implemented

- AP ABI (`START_AP`, `STOP_AP`, `ADD_STATION`, `REMOVE_STATION`) and hwsim
  AP association with a station table.
- Station event on group 2 and AP-direction EAPOL carrying the station
  address; hwsim relays EAPOL between the station supplicant and the AP
  daemon once an AP is started through the ABI.
- `wpad ap-serve` runs the authenticator with a four-session table, and
  `netctl wifi ap` / `wifi ap-stop` drive the AP.
- The hwsim harness drives four stations in one run.
- Still open: hwsim has no data path, and the 8265 AP datapath waits on the
  SCD command-queue ceiling.
