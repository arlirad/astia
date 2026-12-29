# module(7)

## NAME

`module - loadable ET_REL module contract and lifetime`

## Header layout

| Header | Contract |
|---|---|
| `<astia/module.hpp>` | Generic lifecycle and typed ownership: `module_main`, PCI/MSI-X helpers, net device aliases, copy-in/out, logging, `make_resident()`. |
| `<astia/dev/capabilities.hpp>` | Generic capabilities: granted PIO windows (`io_port_window`, `claim_io_window`), IRQ lines (`irq_line`), module-owned routes (`irq_route`). |
| `<astia/dev/uart_platform.hpp>` | UART platform capability line. |
| `<astia/dev/tty_input.hpp>` | Terminal input sink (`tty_input_write`) used by the input core. |
| `<astia/input/device.hpp>` | Keyboard input core (`input::device_handle`, open/close/submit/reset). |
| `<astia/mm/*>`, `<astia/io.hpp>`, `<astia/net.hpp>` | Memory, I/O and network contracts as before. |

The generic module header carries no device-specific entry points. A device
module owns its device identity (line numbers, port addresses, protocol and
decoding) and includes the generic capability headers it uses. A new kernel
capability is added to the capability header, not to `module.hpp`.

Modules state the resources they need; the platform grants them only from its
resource policy. A module never receives the raw bus, and never a port range
it did not ask for: `claim_io_window(first, last)` returns an invalid window
when the request is not fully inside a granted range.

`astia::module::msix_route`, `astia::module::user_pin`, and
`astia::mm::dma_buffer` are move-only ownership types; release, unpin,
cancellation, and completion invalidate their state. The kernel owns PCI
devices, mapped BARs, interrupt routes, DMA frames, user-buffer pins,
registered files, and asynchronous bridges. A module must not retain one of
these handles after its matching release, unpin, cancellation, or completion.
`astia::module::read_registered` and `write_registered` are task-shaped and
never spin while a device completion is outstanding.

## Entry point and loading

Every loadable ET_REL object defines the C++ coroutine:

```cpp
astia::core::task<void> module_main();
```

The loader resolves its exact Itanium C++ symbol `_Z11module_mainv`. The
return type is not encoded in that symbol name; the synchronous `int
module_main()` form is no longer a valid module ABI and is rejected at load.
ET_REL images carry many COMDAT function sections, so the loader accepts up
to 640 section headers.
The entrypoint reports success by returning `astia::error_t::enone` through the
task result; any other error fails the run and is mapped onto
`module_error`. Module builds compile `core::task<void>` against the kernel
allocator rather than the in-kernel frame pool, so an ET_REL image does not
embed a private copy of the pool.
`load_image` relocates and registers the image without calling the entrypoint.
`run(id)` is a `core::task<module_error>`: it marks one execution slot
busy, pins one active reference for the whole continuation, invokes every
validated `.init_array` function in array order synchronously, then
`co_await`s `module_main()`. The entry may suspend once a scheduler exists; no
registry, callback, or IRQ lock is held across that suspension. `exit(id)` is
also a task: it runs atexit/CXA handlers and validated `.fini_array` functions
in reverse order synchronously, then clears the running state so teardown can
be followed by `unload(id)` or the task-shaped `close(id)`.

`run_boot(id)` is the boot-only synchronous driver used before the
scheduler exists. It starts the run task and requires the entry to complete
without a real suspension; a module that suspends during boot is reported as
`would_block` and rolled back.

Constructor/destructor arrays and atexit/CXA handlers remain plain function
pointers. They run synchronously inside the run/exit task and must not yield or
call a task wait. Callback context (the active module used by atexit
registration) is kept on the executing thread for the continuation; a module
entry must not migrate threads while it still has callback context installed.

There is no legacy synchronous entry adapter and no pointer-based lifecycle
surface. Stable `module_id` handles and the task-shaped lifecycle are the only
module ABI.
## Module image mapping

ET_REL images are owned by the kernel frame allocator but are published through
the kernel direct map (`frame_allocator::to_virt()`), not as raw physical
addresses. Module text and static state can execute while a user process is
active, whose page table keeps the kernel high half but not the boot identity
mapping. Unmap converts the direct-map alias back to the owned physical base
before releasing frames, so ownership and address-space visibility stay
separate. See #173 and #332 for the lifetime and resource contracts that
module teardown composes with.

## Device-node registration and devfs

The generic device-node contract is `kernel/include/astia/fs/device_node.hpp`.
Producers submit a versioned descriptor containing a root-relative canonical
name, a typed `fs::file`, node type, permissions, uid/gid, capability set,
aliases, an optional module lifetime token, and an optional quiesce hook.
The core registry owns the bounded table, generation-checked handles,
canonicalisation, collision/alias errors, pending-before-activation state, and
open-file leases. The core never contains `/dev` policy or hardcoded device
names.

`kernel/modules/devfs` is a resident ET_REL boot module. It registers the `devfs`
filesystem type, mounts `/dev`, materialises the pending registry, and owns
`/tty`, `/ptmx`, and `pts/N` policy. The module is loaded by the normal module
loader before producer nodes are opened; failure to load, run, mount `/dev`, or
activate the namespace fails boot deterministically. The old
`fs::register_device()` path is removed rather than kept as a compatibility
adapter.

Registration before the namespace is active is bounded and returns success;
lookups and opens return `-ENODEV` until a filesystem module activates the
namespace. Duplicate names return `-EEXIST`, exhausted node slots return
`-ENFILE`, exhausted name/alias slots return `-ENOSPC`, malformed descriptors
return `-EINVAL`, stale handles return `-ENOENT`, and a failed quiesce leaves a
stopping node retryable. See #331, #201, #199, and #303 for the surrounding
module, filesystem, control-plane, and management-syscall boundaries.

## Lifetime and references

A module claim on a capability takes a kernel-held reference on the calling
module, and every guarded dispatch takes and drops one for its duration. While
those references exist, `mod::close()` waits for them and for dependent
modules; only then does it run finalizers and unmap the image. Close waiters
resume through the resume queue. A waiter that becomes ready in interrupt or
module-callback context is parked and delivered by the normal-context
`service_module_waits()` pump, so finalizers and the final unmap never run in
interrupt context.

## Residency

`astia::module::make_resident()` resolves the calling module from the
execution context and marks it permanently non-unloadable. A subsequent close
returns `resident` without running fini handlers or unmapping. Residency is
resolved for the caller only; a module cannot request it for another image.

## Guarded IRQ routes

The guarded `arch::register_irq_handler(irq, handler, enter, leave, context)`
overload calls `enter` before the handler, runs the handler only when `enter`
returns true, then calls `leave`. The EOI is unconditional, including for a
refused or masked dispatch. `arch::mask_irq_handler(irq)` masks the line while
keeping the claim; `arch::unmask_irq_handler(irq)` reopens it.
`arch::unregister_irq_handler(irq)` clears the binding and refuses while a
dispatch is in flight, so the caller can retry after references drain.

`dev::irq_line` is the kernel's own unguarded line: a kernel-owned handler and
no module reference (uart16550 uses it). `dev::irq_route` is the module-facing
form: `claim()` resolves the calling module, holds a reference for the claim,
and guards every dispatch with that reference; `release()` masks the line,
retries unregistration, and drops the claim. A route is a value constructed
with its line, e.g. `astia::dev::irq_route route{1}`. One route owns a line.

`dev::io_port_window` is a restricted byte-access window over a granted
absolute port range. A module asks for the range it owns with
`dev::claim_io_window(first, last)`; the platform grants only ranges in its
policy. The raw `pio_bus` is kernel-private.
`dev::tty_input_write()` is the input sink into the terminal line discipline.

The PS/2 keyboard module is the example consumer: it owns line 1 and the 8042
port pair, calls `route.claim(handler)`, reads its ports through the platform
window, submits normalized key events to the input core, and marks itself
resident.

## Relocation and placement

`astia::elf::loader::audit_relocatable()` runs before mapping any module.
Kernel modules are placed above 4 GiB through the kernel direct map, so
`R_X86_64_32`/`R_X86_64_32S` are rejected with a diagnostic naming
`-mcmodel=large`, and relocation types outside the module ABI are rejected as
unsupported. Images live in the direct map, so module text and data are
executable and addressable from every process address space. The ABI applies
RELA relocations only; a `SHT_REL` section patching an allocated section is
rejected.


## Loader contract

| Item | Definition | Lifetime rule |
| --- | --- | --- |
| Image | x86-64 ELF `ET_REL` | The loader owns one contiguous relocated image until `mod::unload` succeeds. |
| Entry point | C++ `core::task<void> module_main()` returning `astia::error_t` | Task-shaped entry; `run` awaits it with one active reference pinned; `enone` succeeds, other values fail the run. A suspended entry is restored to `loaded` on failure. |
| Symbols | Linked kernel export table | Imported addresses are valid only while the matching kernel build is running. |
| Registration | `astia::hw::driver_registry` and endpoint registries | Registration objects and callback tables must remain in the image for the whole registered lifetime. |
| Removal | `hw::driver::remove`, task-shaped `exit`, and endpoint unregister functions | Driver and endpoint removal must complete before `exit`; finalizers run synchronously inside the exit task, in reverse order, before `unload`/`close`. |

Modules remain resident after `module_main` completes because their driver
objects, callback tables, interrupt handlers, and device contexts may still be
referenced. The owner must unregister those resources, await `mod::exit(id)`,
and then call `mod::unload(id)` (or await the task-shaped `mod::close(id)`).
`module_id` is the stable public handle; `loaded_module*` values are
host-test-only registry addresses and are invalid after unload.

### Public header

`kernel/include/astia/module.hpp` is the sole public loadable-module header.
It contains typed PCI, MSI-X, user-memory, logging, and registered-I/O
operations. It intentionally provides no C headers, C entrypoint aliases, or
compatibility facade.

The module entrypoint is a global C++ coroutine with signature
`astia::core::task<void> module_main()` returning `astia::error_t`. The ELF loader matches
`_Z11module_mainv`, validates the coroutine-frame ABI, and rejects malformed
or synchronous entrypoints transactionally. `mod::run(id)` and
`mod::exit(id)` are stable-id `core::task<module_error>` drivers; they do not
hold the registry lock across an await and account active references across
their complete lifetimes.

Initializers, finalizers, `atexit`, `__cxa_atexit`, and `__cxa_finalize` are
synchronous no-yield callbacks. Their callback context belongs to the current
run/exit continuation and is not migrated across coroutine execution. Before
the scheduler exists, the boot one-step driver accepts only a completed run
task; a suspended entry is rejected and rolled back to the loaded state.

## I/O and address-space ownership

Asynchronous module I/O creates a ring owned by the current process. The ring
retains that process until destruction, and every parked operation retains its
open file and pinned buffer list. Deferred readiness is consumed by the owner
process; IRQ paths set readiness state and request a reschedule instead of
resuming device code inline.

Completion copies use the ring owner rather than whichever process executes
the deferred worker. User mappings are pinned until operation cleanup;
completed and canceled slots release pins, file references, and device state in
task context.

## Validation inventory

- `kernel/src/mod/module.cpp`: ET_REL allocation, relocation, constructor and
  destructor arrays, registry, and unload policy.
- `kernel/src/mod/module_driver.cpp`: typed PCI/MSI-X, DMA/user-buffer,
  logging, and registered-I/O helpers.
- `kernel/src/elf/loader/reloc.cpp`: C++ task-shaped entrypoint and symbol resolution.
- `kernel/modules/tests/typed_*`: typed contract and header fixtures.
- `kernel/tests/elf_test.cpp`: ET_REL and executable loader coverage.
- `kernel/modules/virtio-blk/run-qemu.sh`: read/write, flush, read-only, and attached
  process kernel-buffer regression.
- `astiamod-nvme/nvme/run-qemu.sh`, `astiamod-rtl8139/rtl8139/run-qemu.sh`, and
  `kernel/modules/usb/run-qemu.sh`: typed module consumers and device teardown paths.

## Verification

`kernel/modules/tests` compiles the public headers independently and builds typed
ET_REL fixtures. `kernel/tests/elf_test.cpp` verifies symbol resolution,
relocation auditing, entrypoint execution, and malformed-image rejection.
`kernel/tests/module_lifecycle_test.cpp` covers ownership, route claims,
residency, deferred close delivery, and claim rollback.
`kernel/tests/interrupts_guard_test.cpp` covers enter/handler/leave/EOI
ordering, masking, and unregister refusal. The PS/2 QEMU proof boots the
module, asserts `ready irq=1`, and injects keystrokes (`PS2_READY`,
`PS2_KEYS:abc`).
