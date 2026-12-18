# epoll_create1(2)

## SYNOPSIS

```c
long astia_epoll_create1(int flags);
```

## DESCRIPTION

Creates an epoll instance and returns a descriptor for it. flags may be zero or ASTIA_EPOLL_CLOEXEC; the descriptor is close-on-exec when requested.

## RETURN VALUE

Returns the new descriptor, or a negative errno.

## ERRORS

- `-EINVAL`: flags contains a bit other than ASTIA_EPOLL_CLOEXEC.
- `-ESRCH`: The caller has no process context.
- `-ENOMEM`: The instance or its open-file wrapper cannot be allocated.
- `-EMFILE`: The process descriptor table is full.

## NOTES

One instance watches at most 64 descriptors. Register interest with epoll_ctl and wait with epoll_wait or epoll_pwait.
