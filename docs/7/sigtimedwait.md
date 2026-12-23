# sigtimedwait(7)

`sigtimedwait(set, info, timeout)` consumes the lowest-numbered matching
pending signal from the calling thread or process. The set carries both the
classic and the realtime half. A non-null timeout is a relative interval;
invalid timespec values return `EINVAL`, and expiry returns `-1` with
`errno == EAGAIN`. A null timeout waits without a timer. Pending signals
outside `set` are not consumed. An unblocked unrelated signal may interrupt
the wait with `EINTR`.

Realtime signals queue, so one call consumes exactly one queued instance and
`info` receives that instance's `si_signo`, `si_code`, and `si_value`. Equal
signal numbers are consumed FIFO and lower numbers take priority. A positive
timeout returns `ENOTSUP` only when the active architecture has no timer
source (`arch::timer_hz() == 0`).

`sigwaitinfo(set, info)` uses the same pending-signal selection and blocking
path with no timeout; it returns the signal number and fills `info`, or
returns `-1` with `errno` set on failure. `sigwait(set, &signo)` returns the
same selection without the info record.
