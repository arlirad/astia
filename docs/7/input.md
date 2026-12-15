# input(7)

## NAME

`input - keyboard event normalization, US layout, lock state and typematic repeat`

## Public boundary

| Header | Contract |
|---|---|
| `<astia/input/key.hpp>` | `astia::input::key`: the device-neutral logical key identity. |
| `<astia/input/event.hpp>` | `key_event` (one press/release edge) and `event_sink`. |
| `<astia/input/device.hpp>` | `device_handle`, `open_device()`, `close_device()`, `submit()`, `reset_device()`. |

The keyboard drivers in `kernel/modules/ps2-keyboard` and
`kernel/modules/usb` only decode their transport and map its native codes onto
`astia::input::key`. The kernel input core owns everything after that point:
modifier and lock state, the US layout, xterm chord encoding, typematic repeat
and forwarding bytes to the terminal.

## Common key identity

`input::key` is a logical enum, not a borrowed transport numbering: HID usage
ids and PS/2 set-2 scan codes are mapped into it by each driver, and the core
never sees either. Values deliberately keep distinctions that change output:
left and right modifiers are separate, and keypad keys are separate from the
main keys.

Mappers are pure and transport-owned:

- PS/2: `set2_decoder` maps make/break, `E0`/`E1` prefixes, fake shifts and
  error recovery onto key events.
- USB HID: `key_for_usage()` maps boot-keyboard usages, and
  `key_for_modifier_bit()` maps the eight modifier bits; the report decoder
  emits one event per changed key or modifier bit, press and release.

Mappers do no layout, lock or repeat work. Unsupported native codes map to
`key::none` and produce no event.

## Device model

`open_device()` returns a generation-checked handle into a fixed slot table.
`close_device()` stops the repeat timer, waits for a running callback, and only
then makes the slot reusable, so a stale handle can never observe a later
device. Each device keeps its own modifiers, locks and held-key set; two
keyboards never interfere.

`submit()` consumes one normalized edge:

- Modifier keys update the aggregated state.
- Lock keys toggle once per press edge, so a held key or a transport repeat
  does not flicker the lock.
- A press edge emits the mapped sequence and starts repeat for that key.
- A repeated make code for an already-held key is absorbed; the core owns
  repeat timing.
- A release edge clears the held key and stops repeat when it was repeating.

`reset_device()` forgets held keys and repeat after a transport desync (USB
rollover/error report or a PS/2 decoder reset). Modifier state is kept because
the transport reports it again.

## Layout and sequences

The layout is US. Letters honor `shift XOR caps_lock`; digits and punctuation
use their shifted forms. Ctrl maps letters to control bytes and handles space,
`[`, `\`, `]`, `^` and `_`. Backspace is `0x7f`, Enter is `CR`, Tab is `HT`.

Navigation and function keys use ANSI sequences identical to a plain xterm:

- Arrows, Home, End: `CSI A` .. `CSI H`/`F`.
- Insert, Delete, PgUp, PgDn, F5-F12: `CSI n ~`.
- F1-F4: `SS3 P` .. `SS3 S`.

Modified keys use the xterm parameter `m = 1 + shift + 2*alt + 4*ctrl`:
`CSI 1;m A` for arrows, `CSI n;m ~` for tilde keys, `CSI 1;m P` for F1-F4.
Shift+Tab is `CSI Z`. For keys that produce a single byte, Alt prefixes ESC,
so Alt+a is `ESC a` and Alt+Ctrl+a is `ESC 0x01`.

The keypad is NumLock-aware: with NumLock on it produces digits and operators;
with NumLock off it acts as the navigation cluster. Shift inverts NumLock, as
on a PC keyboard.

## Typematic repeat

The core, not the keyboard, generates repeat: a 500 ms delay followed by one
event every 33.3 ms (30 cps). The most recently pressed repeatable key wins;
modifiers and locks never repeat. Repeat re-runs the keymap with the modifier
state current at repeat time, so holding Shift after pressing a letter changes
the repeated case. PS/2 hardware typematic make codes are absorbed, so a PS/2
and a USB keyboard repeat with identical timing.

## Sink

The core forwards mapped bytes to `astia::dev::tty_input_write()`, the same
boundary the UART console uses. The tty keeps its line discipline, canonical
mode, echo and job control; the input core only decides which bytes a key
produces.

## Tests

Kernel host tests cover the keymap (letters, punctuation, control bytes,
navigation, xterm chords, meta, keypad overlays), the device lifecycle
(handles, stale handles, slot exhaustion), lock/modifier transitions and the
typematic state machine. Driver tests cover the transport mappers, and the
`astia_ps2_keyboard_qemu` and `usb_keyboard_qemu` probes exercise the full
device-to-ttv0 path.
