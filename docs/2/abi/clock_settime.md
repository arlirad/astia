# clock_settime(2)

## SYNOPSIS

```c
long astia_clock_settime(uint32_t clock_id, const astia_timespec* value);
```

## DESCRIPTION

Sets CLOCK_REALTIME from value. The seconds are also stored in the platform wall clock so the next boot agrees with the new epoch.

## RETURN VALUE

Returns zero or a negative errno.

## ERRORS

- `-EFAULT`: The timespec pointer is not readable userspace memory.
- `-EINVAL`: The clock ID is unsupported, the pointer is null, tv_sec or tv_nsec is negative, or tv_nsec is at least one second.
- `-EPERM`: The caller is not root.
- `-ESRCH`: The caller has no process context.

## NOTES

Only CLOCK_REALTIME is settable. The wall-clock write is best effort: the kernel epoch changes even when the platform cannot persist it. Arguments enter through the direct syscall ABI.
