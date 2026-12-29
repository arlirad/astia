# input(7)

## NAME

`input - keyboard and pointer event normalization, US layout, lock state and typematic repeat`

## Public boundary

| Header | Contract |
|---|---|
| `<astia/input/key.hpp>` | `astia::input::key`: the device-neutral logical key identity. |
| `<astia/input/event.hpp>` | `key_event`, `pointer_event`, `event_sink` and `pointer_sink`. |
| `<astia/input/device.hpp>` | `device_handle`, `open_device()`, `close_device()`, `submit()`, `reset_device()`. |
| `<astia/api/input.h>` | Userspace `/dev/input0` records (`astia_input_event`). |

The drivers in `kernel/modules/ps2` (keyboard and mouse) and
`kernel/modules/usb` only decode their transport and map its native codes onto
`astia::input::key` (and, for pointers, `pointer_event`). The kernel input
core owns everything after that point: modifier and lock state, the US layout,
xterm chord encoding, typematic repeat and forwarding bytes to the terminal;
pointer samples are forwarded unchanged to the userspace event stream.

## Common key identity

`input::key` is a logical enum, not a borrowed transport numbering: HID usage
ids and PS/2 set-2 scan codes are mapped into it by each driver, and the core
never sees either. Values deliberately keep distinctions that change output:
left and right modifiers are separate, and keypad keys are separate from the
main keys.

Mappers are pure and transport-owned:

- PS/2: `set2_decoder` maps make/break, `E0`/`E1` prefixes, fake shifts and
  error recovery onto key events.
- USB HID: `mapper<input::key, usage>::from()` maps boot-keyboard usages, and
  `mapper<input::key, modifier_bit>::from()` maps the eight modifier bits; the
  `boot_keyboard` report decoder emits one event per changed key or modifier
  bit, press and release.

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
- Ctrl+Alt+F1..F12 switches virtual terminals (F1 is ttv0) instead of emitting
  the function key; a refused switch is retried on the next key event.

`submit()` also has a pointer overload: `submit(handle, pointer_event)`
forwards one relative sample to the registered pointer publisher (the
`/dev/input0` stream). Pointer samples never reach the terminal and carry no
keyboard state.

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

## Userspace event stream

Normalized key edges are also published to `/dev/input0` as fixed-width
`astia_input_event` records (`<astia/api/input.h>`, ABI version 1): the logical
key, the press/release edge, the aggregate modifier and lock mask after the
edge, and a monotonic sequence number. A pointer sample publishes as a group
of `ASTIA_INPUT_POINTER` records naming one field each (X, Y, WHEEL, BUTTONS),
in that order. The queue is bounded: when it is full, the oldest event is
dropped and the loss is reported once as an `ASTIA_INPUT_OVERFLOW` record
ahead of the surviving events.

## Tests

Kernel host tests cover the keymap (letters, punctuation, control bytes,
navigation, xterm chords, meta, keypad overlays), the device lifecycle
(handles, stale handles, slot exhaustion), lock/modifier transitions, the
typematic state machine and the bounded userspace event queue. Driver tests
cover the transport mappers (PS/2 keyboard and mouse, USB HID), and the
`astia_ps2_qemu` and `usb_keyboard_qemu` probes exercise the full
device-to-ttv0 path.
