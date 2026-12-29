# tty(7)

## NAME

`tty - virtual terminal /dev/ttv0 and input injection boundary`

## VIRTUAL TERMINAL /DEV/TTV0

`/dev/ttv0` is a first-class virtual terminal device. It has its own tty line
discipline state, input queue, readiness notifications, termios, and
controlling-terminal and foreground-process-group state. Opening it creates a
new open-file description, while the terminal state is shared by opens of the
same device as it is for a physical tty.

The device is deliberately not an alias for `/dev/tts0` or `/dev/console`.
`/dev/tts0` remains the UART tty, `/dev/console` remains the explicitly
registered console file, and `/dev/ttv0` is a separate tty whose output is sent
through the active console backend. When a linear framebuffer is discovered,
virtual-terminal initialization also selects `/dev/ttv0` as the console path,
so standard streams for new processes and kernel diagnostics that are not
already bound to a process stream reach the graphical terminal. Without a
framebuffer the console path and backend stay on the UART, and diagnostic
builds keep the serial console so their QEMU harness can read boot progress.

The backend contract is byte-oriented. On the Multiboot2 boot path, `ttv0` is
bound to the discovered linear framebuffer after paging is ready. The public
descriptor carries one physical address, width, height, pitch, and pixel
format. The implementation accepts 24-bit direct-color RGB or BGR layouts and
32-bit RGBX or BGRX layouts; indexed, text-mode, and multiple-framebuffer boot
descriptors are not supported. The framebuffer range is validated and mapped
through the kernel MMIO mapping API, and the mapping is owned by the backend
for the lifetime of the device.

The renderer uses the AEX2 PSF1 font layout (the bundled Spleen PSF asset;
see `docs/NOTICE` for its BSD license and attribution),
8-pixel glyph cells, ANSI SGR palette attributes, cursor movement, and
scrolling. Keyboard drivers submit normalized key events to the input core
(`input(7)`), which owns the US layout, lock state, xterm chord encoding and
typematic repeat and forwards the mapped bytes with `tty_input_write()` into
the existing virtual-terminal input path. The tty remains the
line-discipline boundary; there is no second terminal input protocol.

The PVH QEMU `-kernel` path currently supplies no framebuffer descriptor. In
that case framebuffer discovery succeeds without claiming a device and
`/dev/ttv0` is not registered; it never guesses VGA memory or dereferences an
unadvertised address. `/dev/tts0` and `/dev/console` remain the UART console.
The Multiboot2 header carries an optional framebuffer preference and the GRUB
configuration requests a graphical payload. The host QEMU/GRUB smoke harness
used by this tree currently does not expose a framebuffer tag even with a
graphical display backend, so its smoke test asserts the explicit
`framebuffer: unavailable` fallback. The parser and renderer tests inject a
real Multiboot2 descriptor and fake pixel surface; on a bootloader that emits
tag 8, the runtime marker is `framebuffer: ready` and `/dev/ttv0` is bound to
the mapped surface.

Without a framebuffer backend, `/dev/ttv0` is not registered and the console
stays on `/dev/console`, so writes cannot report the virtual terminal as
writable.

## INPUT INJECTION BOUNDARY

Astia does not expose `TIOCSTI` in its userspace ABI. POSIX specifies terminal input processing and job-control access, but does not standardize `TIOCSTI`; Linux treats it as a nonportable ioctl and can require `CAP_SYS_ADMIN`.

Host tty tests define `ASTIA_TTY_HOST_TEST` and use the test-only `tty::inject_input_for_test()` helper. The helper enters the normal line discipline and readiness path without adding a syscall, ioctl request, libc declaration, or production entry point. Integration coverage uses the UART loopback path and existing fd aliases.

If a public `TIOCSTI` is added later, authorization must verify that the descriptor names the caller's controlling terminal, the caller belongs to the terminal's session and foreground process group, and the caller satisfies an explicit privileged-injection policy. The check must happen before line-discipline mutation and return `EPERM` when the security boundary is not met.
