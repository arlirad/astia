# munlock(2)

## SYNOPSIS

```c
long astia_munlock(const void* addr, uint64_t len);
```

## DESCRIPTION

Unlock a virtual range in memory.

Validates that the whole range is mapped in the calling process. The
kernel has no swap, so there is no residency state to release; a valid
range is the whole operation.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-EINVAL`: The length is negative or the range wraps.
- `-ENOMEM`: The range contains an unmapped hole.
- `-ESRCH`: There is no current process.
