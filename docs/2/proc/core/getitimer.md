# getitimer(2)

## SYNOPSIS

```c
long astia_getitimer(int32_t which, astia_itimerval* value);
```

## DESCRIPTION

Reports the calling process's real-time interval timer. Only
`ASTIA_ITIMER_REAL` is supported.

`value->it_value` receives the time remaining until the next expiry and
`value->it_interval` receives the repeat interval. Both fields are zero when
the timer is disarmed.

## RETURN VALUE

Returns zero. It does not block.

## ERRORS

- `-EINVAL`: `which` is not `ASTIA_ITIMER_REAL` or `value` is null.
- `-EFAULT`: `value` is not accessible.
- `-ESRCH`: There is no current process.
- `-EIO`: The timer source is unavailable.

## NOTES

`ASTIA_ITIMER_VIRTUAL` and `ASTIA_ITIMER_PROF` are rejected with `EINVAL`.
The reported remainder is derived from the armed deadline and the current
kernel tick, so it rounds up to the next microsecond within one tick of the
actual expiry.
