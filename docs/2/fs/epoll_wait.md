# epoll_wait(2)

## SYNOPSIS

```c
long astia_epoll_wait(int epfd, struct astia_epoll_event* events, int maxevents, int timeout);
```

## DESCRIPTION

Waits for watched descriptors to become ready and writes up to maxevents events to events. A negative timeout waits without limit, zero polls once, and a positive timeout is in milliseconds. maxevents is capped at the instance's 64 watch slots.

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

This is an asynchronous wrapper: it parks the calling thread until a watched descriptor is ready, the timeout expires, or the thread is cancelled. Each delivered event carries the descriptor's registered data value.
