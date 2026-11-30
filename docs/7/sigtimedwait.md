# sigtimedwait(7)

`sigtimedwait(set, info, timeout)` consumes the lowest-numbered matching
pending signal from the calling thread or process. A non-null timeout is a
relative interval; invalid timespec values return `EINVAL`, and expiry returns
`-1` with `errno == EAGAIN`. A null timeout waits without a timer. Pending
signals outside `set` are not consumed. An unblocked unrelated signal may
interrupt the wait with `EINTR`.

The current implementation supports Astia's 32-bit signal set and one pending
bit per signal. It does not provide realtime queued-signal multiplicity or
`sigqueue` payloads. `sigwaitinfo(set, info)` uses the same pending-signal
selection and blocking path with no timeout; it returns the signal number and
fills `info`, or returns `-1` with `errno` set on failure. A positive timeout
returns `ENOTSUP` only when the active architecture has no timer source
(`arch::timer_hz() == 0`).
