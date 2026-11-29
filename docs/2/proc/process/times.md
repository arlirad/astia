# times(2)

## SYNOPSIS

```c
long astia_times(astia_tms* output);
```

## DESCRIPTION

Read elapsed time and this process's accumulated CPU time.

`elapsed_ticks` is the number of timer ticks since boot — an arbitrary but
monotonic origin, as POSIX permits.  `utime_ticks` and `stime_ticks` are the
CPU ticks charged to the calling process's live threads: a tick that
interrupts a ring-3 context is user time, and a tick that interrupts kernel
code running on behalf of one of those threads is system time.  All counters
are measured at `tick_hz` ticks per second.

`cutime_ticks` and `cstime_ticks` are always zero.  The kernel discards a
reaped child's thread records and does not retain cumulative child
accounting, so no truthful value exists.

`output` may be NULL when only the elapsed value is wanted.

## RETURN VALUE

Returns zero on success or a negative errno.  The counters are a relaxed
snapshot: a tick may land between two fields, so a later call is not
guaranteed to differ, but no counter ever decreases.

## ERRORS

- `-EFAULT`: Output is not writable userspace memory.
- `-EIO`: The timer source is not running, so ticks cannot be measured.
- `-ESRCH`: There is no current process.

## NOTES

The libc `times()` wrapper converts these kernel ticks to `CLK_TCK` units and
returns `elapsed_ticks` as its `clock_t` result.
