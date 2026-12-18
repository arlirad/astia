# epoll_pwait(2)

## SYNOPSIS

```c
long astia_epoll_pwait(int epfd, struct astia_epoll_event* events, int maxevents, int timeout, const void* sigmask);
```

## DESCRIPTION

Waits like epoll_wait while a signal mask is supplied. The current implementation forwards the wait unchanged; sigmask is accepted but not yet applied.

## RETURN VALUE

Returns the number of ready events, zero on timeout, or a negative errno.

## ERRORS

- `-EAGAIN`: No waiter slot is free.
- `-EBADF`: epfd is not an epoll descriptor.
- `-EFAULT`: The event array is not writable userspace memory for maxevents entries.
- `-EINTR`: Cancellation is pending while the caller is parked.
- `-EINVAL`: maxevents is not positive.
- `-ESRCH`: The caller has no process or thread context.

## NOTES

Until the mask argument is implemented, use sigprocmask around epoll_wait for the same effect. This is an asynchronous wrapper.
