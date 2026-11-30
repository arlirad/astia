# setitimer(2)

## SYNOPSIS

```c
long astia_setitimer(int32_t which, const astia_itimerval* value, astia_itimerval* old_value);
```

## DESCRIPTION

Arms, replaces, or disarms the calling process's real-time interval timer.
Only `ASTIA_ITIMER_REAL` is supported; its expiry queues `SIGALRM`.

`value->it_value` selects the first expiry and `value->it_interval` selects
the repeat interval. A zero `it_value` disarms the timer and clears the
interval. A zero `it_interval` with a nonzero `it_value` is a one-shot timer.
Both fields are validated as non-negative and `tv_usec` must be below one
million.

When `old_value` is non-null it receives the previous interval and the time
remaining until the previous expiry. A disarmed timer reports zeros.

`alarm(2)` and `setitimer(2)` operate on the same timer, so each replaces the
other. `alarm(0)` cancels a `setitimer`-armed timer.

## RETURN VALUE

Returns zero. It does not block.

## ERRORS

- `-EINVAL`: `which` is not `ASTIA_ITIMER_REAL`, `value` is null, or a
  timeval field is negative or not canonical.
- `-EFAULT`: The value or old-value memory is not accessible.
- `-ESRCH`: There is no current process.
- `-EIO`: The timer source is unavailable.

## NOTES

`ASTIA_ITIMER_VIRTUAL` and `ASTIA_ITIMER_PROF` are rejected with `EINVAL`;
the kernel does not provide per-process virtual or profiling timers.
Expiry is tick based, so the resolution is one kernel timer tick (10 ms on
the current x86_64 build). Multiple expiries that fall in one tick coalesce
into one `SIGALRM`.
