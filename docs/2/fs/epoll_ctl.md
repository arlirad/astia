# epoll_ctl(2)

## SYNOPSIS

```c
long astia_epoll_ctl(int epfd, int operation, int fd, const struct astia_epoll_event* event);
```

## DESCRIPTION

Adds, modifies or removes a descriptor in an epoll instance. operation is ASTIA_EPOLL_CTL_ADD, ASTIA_EPOLL_CTL_MOD or ASTIA_EPOLL_CTL_DEL. event carries the interest mask and the caller's data; it is not read for a delete.

## RETURN VALUE

Returns zero on success, or a negative errno.

## ERRORS

- `-EBADF`: epfd is not an epoll descriptor, or fd is not an open descriptor of the calling process.
- `-EEXIST`: The descriptor is already watched (add).
- `-EFAULT`: The event pointer is not readable userspace memory.
- `-EINVAL`: fd equals epfd, the operation is unknown, or a read descriptor is closed with epfd itself.
- `-ENOENT`: The descriptor is not watched (modify or delete).
- `-ENOSPC`: All 64 watch slots are in use.
- `-ESRCH`: The caller has no process context.

## NOTES

ASTIA_EPOLLET selects edge-triggered reporting and ASTIA_EPOLLONESHOT disables a watch after one delivery; re-arm it with a modify operation.
