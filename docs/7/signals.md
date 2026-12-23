# signals(7)

## NAME

`signals - signal namespace, delivery, and queued realtime signals`

## Decision

Astia implements the classic 1..31 signal namespace and the POSIX realtime
extension. Realtime signals are `SIGRTMIN..SIGRTMAX` = 34..64 (31 numbers);
32 and 33 stay reserved, following the conventional libc split. Every send
of a realtime signal queues an instance carrying its own payload, and
`sigqueue` transports a `sigval`.

The libc mirrors the kernel ABI header (`astia/api/signal.h`) and reports
the realtime surface through `sysconf(_SC_REALTIME_SIGNALS)` and
`sysconf(_SC_SIGQUEUE_MAX)`.

## Namespace

- Classic signals are numbered 1..31 and the classic mask is 32 bits.
- Realtime signals are 34..64. They live in a parallel 32-bit mask indexed
  from `SIGRTMIN`, so the two namespaces never share a bit.
- Signal 0 is the `kill(pid, 0)` liveness probe and never becomes pending.
- 32, 33, and numbers above 64 are invalid: `kill`, `sigaction`, `sigqueue`,
  and the set helpers reject them with `EINVAL`.
- `KILL` and `STOP` cannot be caught, blocked, or ignored. Every realtime
  signal is catchable and blockable, and its default action is termination.

## Signal sets

The public set is `astia_sigset_t`:

- `mask` - classic set, bit `n` is signal `n`.
- `rt_mask` - realtime set, bit `n` is signal `SIGRTMIN + n`.

`sigprocmask`, `sigpending`, `sigwait`, `sigtimedwait`, `sigsuspend`, and
`sigaction` masks all carry both halves.

## Pending state and coalescing

Each process and each thread keeps its own pending state and one metadata
record per signal number for the classic namespace, plus a queue for the
realtime namespace:

- Repeated sends of a classic signal to the same target coalesce into one
  pending signal; only the most recent `siginfo_t` metadata survives.
- A realtime send queues instead of replacing. Instances of one number are
  delivered FIFO and each keeps its own `si_code`, `si_value`, sender, and
  signal number. A target holds a bounded number of queued instances
  (`SIGQUEUE_MAX`); a send past the bound fails with `EAGAIN`.
- Across numbers, the lowest-numbered pending signal is selected first.
  Classic numbers are lower than every realtime number.
- Process-directed sends (`kill`, `sigqueue`) update the process pending
  state; thread-directed sends (`thread_kill`) update that thread's pending
  state. The masks are separate, so the same signal sent to both a thread
  and its process can be delivered twice. Thread-directed delivery is
  considered first.
- A send to a target whose disposition is ignore is dropped at send time,
  except `SIGCHLD` (whose pending notification parents need) and the
  uncatchable `SIGKILL`/`SIGSTOP`.
- Changing a disposition to `SIG_IGN` with `sigaction`/`signal` discards any
  pending instances of that one signal, both in the process queue and in
  every thread queue (all queued instances for a realtime number).
  Installing a handler or `SIG_DFL` leaves pending instances alone.
- `sigpending` returns `(thread pending | process pending) & blocked` for
  both halves; it reports presence, never multiplicity.

## Delivery order

- Normal delivery selects the lowest-numbered pending signal that is not
  blocked, classic or realtime.
- `sigwaitinfo` and `sigtimedwait` select the lowest-numbered pending signal
  in the requested set and consume exactly one instance, returning its
  queued `siginfo_t` (`si_signo`, `si_code`, `si_value`, ...). Other pending
  signals remain pending and keep their own metadata.
- A timed wait that expires returns `-1` with `errno == EAGAIN`.
- While a caught signal's handler runs, that signal is blocked (unless
  `SA_NODEFER`) together with the handler's mask, for both halves. The
  saved port context carries the classic mask; the realtime half of the
  handler frame is kernel-owned and restored by `sigreturn`.
- Default dispositions follow the classic table: `CHLD`, `CONT`, `URG`,
  `WINCH`, `AIO`, and `IO` ignore; `STOP`/`TSTP`/`TTIN`/`TTOU` stop; core
  faults dump; the rest (including every realtime signal) terminate.

## Permissions and errors

Sending follows the existing rule: root may signal anything; otherwise the
sender's real or effective UID must match the target process's real or
effective UID. `kill`/`sigqueue` report `-ESRCH` for a missing process,
`-EPERM` for a permission failure, `-EINVAL` for an invalid signal number,
and `-EAGAIN` when a realtime queue is full.

## Limits

- 31 realtime signal numbers (34..64).
- A bounded queue of realtime instances per target; the exact bound is the
  kernel's `SIGQUEUE_MAX` policy and is reported through `sysconf`.
- `si_value` is pointer-sized: 64 bits on 64-bit ports, 32 bits on ILP32.

## Unsupported POSIX surface

- Thread-directed payload sends (`pthread_sigqueue`) are not provided;
  `thread_kill` sends a classic-style notification without a payload.
- Timer and AIO completions still use their existing signal sources rather
  than queuing `SI_TIMER`/`SI_ASYNCIO` realtime instances.
- `_SC_SIGQUEUE_MAX` reflects the kernel queue bound once the libc mirrors
  this ABI; programs must not assume a specific value.
- The LTP `sigqueue/*` and realtime `sigwaitinfo/*` cases can be enabled
  once the libc lane ships the mirrored set type.
