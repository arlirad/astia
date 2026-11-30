# aio(7)

## NAME

`core::completion<T>`, `fs::io_packet` - one-shot kernel I/O completion;
Astia AIO - shared submission and completion rings.

## SYNOPSIS

```cpp
core::task<i64> fs::open_file::read(span<u8> buffer,
                                    u64 offset = offset_current,
                                    core::cltoken token = {});
core::task<i64> fs::open_file::write(span<const u8> buffer,
                                     u64 offset = offset_current,
                                     core::cltoken token = {});
core::task<i64> fs::open_file::read_exact(span<u8> buffer,
                                          u64 offset = offset_current,
                                          core::cltoken token = {});
```

```c
astia_sq_publish(ring, count);
astia_io_submit(ring, count);
while (astia_cq_ready(ring) != 0) {
    astia_cqe *cqe = astia_cq_peek(ring);
    handle_completion(cqe->user_data, cqe->result);
    astia_cq_consume(ring, 1);
}
```

## DESCRIPTION

Kernel asynchronous file operations submit work to the VFS without making a
device method wait. A request may complete immediately, park while the device
cannot progress, or complete from an interrupt-driven path.

`core::completion<T>` is a one-shot awaitable with pending, completing,
completed, and canceled states. It owns either a value or an `error_t`, plus
the awaiting continuation handle; it does not own the coroutine frame. One
producer wins the completion race. One awaiter consumes the optional result
without a callback or lock.

## OPERATION/DATA FLOW

`fs::io_packet` holds the open-file reference and the stable `io_request` for
one device flight. Its request owns the `completion<i64>` result and
continuation state.
`submit()` hands the request to the file and returns an immediate submission
result. A negative result is a submission error; zero means the operation is
in flight; a positive result is an immediate byte count. A later byte count or
operation error is delivered by the completion.

Device and AIO interrupt paths use `complete_deferred()`. It publishes the
result and queues the continuation with `schedule_resume()` on the CPU that
publishes the completion. Only that CPU drains its bounded resume queue; the
scheduler drains it after a context switch, keeping arbitrary coroutines out
of interrupt handlers and preserving owner-CPU assumptions. A full queue
returns false and leaves the continuation unwoken, although the completion
result remains published.

The file helpers return coroutine tasks. `read()` and `write()` may return
short counts. `read_exact()` issues one read and returns `error_t::eio` when
that read is short; it does not loop to fill the span.

Userspace AIO represents every operation that can block with an `OP_*` SQE.
The kernel publishes a CQE, and the SQE `user_data` is copied to it so the
caller can route the result without a side table.

## OPERATION REGISTRY

Every `OP_*` the kernel implements has one explicit handler type in its
own source file under the module that owns the operation:

- `kernel/src/fs/aio/`  -  filesystem paths, descriptors, and metadata
- `kernel/src/net/aio/`  -  pipes and sockets
- `kernel/src/io/readiness/aio/`  -  polling and sleeping
- `kernel/src/io/aio/core/`  -  AIO core fd/ioctl/eventfd work

```cpp
struct read : handler<read, opcode::read> {
    static bool invoke(ring::ring_slot&, astia_rings*, const astia_sqe&) noexcept;
};
extern const operation_descriptor read_descriptor = read::descriptor;
```

The handler names its ABI opcode and the subsystem dispatcher that owns it.
There is no registration macro. The generic AIO layer retains only the
operation contract, descriptor/linker-set mechanism, dispatch, and
validation; `astia::io::aio::registry` imports no concrete owner headers and
enumerates the `astia_aio_handlers` set instead of a hand-maintained table.
Registration must cover the ABI opcode range exactly once; a missing,
duplicate, out-of-range, or null handler fails registry validation. Opcodes
reserved by the ABI without an implementation complete with `-ENOSYS`.

## LIFETIME/OWNERSHIP

The caller must keep the file reference, buffer, and returned task valid until
the operation finishes. `io_packet` owns its open-file reference and keeps its
request stable for the complete device flight. Its completion must outlive
the device's request and is consumed once.

Each ring has one submission producer and one CQ reaper. Cross-thread use
requires userspace synchronization. Registered files and buffers remain pinned
and may be selected by SQE flags; unregistered operations use ordinary
descriptor and buffer validation.

## ERRORS

`io_packet::submit()` returns `-EBADF` for a missing file and other negative
submission errors immediately. Allocation of a kernel completion can return
`error_t::enomem`. A CQE result is non-negative on success, such as a byte
count, descriptor, process ID, or readiness mask, and negative on `-errno`.
Cancellation completes the `core::completion<T>` with `error_t::eagain`.

A short read is a normal result for `read()` but is `error_t::eio` from
`read_exact()`. A full owner-CPU resume queue does not lose the wakeup:
`wake_deferred()` falls back to an inline resume after clearing its in-flight
flag.

## NOTES

`astia_io_submit()` is a submit-only kick. It submits a batch and returns
without waiting for device completion; the CQE, not the kick's return value,
is the source of truth. SQ publication uses release ordering and CQ reads use
acquire ordering. `SIGAIO` only notifies the owning process that CQEs may be
available. Drain the CQ promptly, then advance its head with release ordering;
consuming at least one CQE acknowledges the notification generation and CQ
draining requires no syscall.

## RESUME QUEUE AND CANCELLATION

`completion::wake_deferred()` publishes the result, records the awaiter
generation, exchanges the continuation, and calls
`schedule_resume(handle, generation)`. If scheduling fails, it clears the
deferred in-flight flag and resumes the continuation inline; the awaiter and
the completion may be destroyed by that call, so the completion is not touched
again. No live continuation is dropped on queue exhaustion.

The owner-CPU resume queue holds 256 ready slots and 256 overflow slots, and
each slot records its continuation, generation, and state. The scheduler drain
skips canceled and stale-generation slots; task destruction detaches its
completion and invalidates the generation before the coroutine frame is
destroyed. The queue therefore rejects stale handles instead of resuming a
freed frame.

AIO full-CQ handling stores an inline SQE result in the fixed park slot and
retries publication through `io_submit(ring, 0)` after userspace advances the
CQ head. A parked request owns its operation, device reference, and
cancellation handshake; task destruction cancels the flight and releases only
the owner reference, and the device must acknowledge before request and
completion storage are reclaimed. This supersedes the earlier async audit at
`5a3a317`, whose deferred-wake and stale-handle findings described an older
implementation.

## CAPACITY CONTRACT

The kernel uses fixed storage for AIO rings and parked operations. The public
header exposes the read-only limits `ASTIA_AIO_MAX_RING_SLOTS` (sixteen rings),
`ASTIA_AIO_MAX_RING_ENTRIES` (64 SQ entries),
`ASTIA_AIO_MAX_PARKED_OPERATIONS` (64 parked operations per ring), and
`ASTIA_AIO_MAX_OPERATION_BYTES`. A seventeenth ring fails with `-ENFILE`; when a
ring's parked-operation queue is full, the submitted operation completes with
`-EBUSY`. These are policy and queue capacities, not CPU-topology limits, and
are not dynamically expanded.
