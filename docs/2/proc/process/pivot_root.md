# pivot_root(2)

## SYNOPSIS

```c
long astia_pivot_root(const char* new_root, const char* put_old);
```

## DESCRIPTION

Makes new_root the process root and moves the previous root, with every mount below it, underneath put_old. Both paths are resolved inside the current root, and the caller must be root (effective UID zero) with "/" as its root.

## RETURN VALUE

Returns zero on success, or a negative errno. On success the working directory is "/" in the new root, so no path from the old tree survives.

## ERRORS

- `-EFAULT`: Either path is not readable userspace memory or is not NUL-terminated within the path limit.
- `-EPERM`: The caller is not root.
- `-ESRCH`: The caller has no process context.
- `-EINVAL`: The process root is not "/".
- Path resolution and filesystem errors are returned as-is, for example `-ENOENT`, `-ENOTDIR` or `-EBUSY`.

## NOTES

The caller must own the filesystem root, and put_old must be reachable below the new root in the mount tree. This is an asynchronous wrapper: path resolution may suspend the caller.
