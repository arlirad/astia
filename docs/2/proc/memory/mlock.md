# mlock(2)

## SYNOPSIS

```c
long astia_mlock(const void* addr, uint64_t len);
```

## DESCRIPTION

Lock a virtual range in memory.

Validates that the whole range is mapped in the calling process. The
kernel has no swap, so every present page is already unevictable and a
valid range needs no further residency work.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-EINVAL`: The length is negative or the range wraps.
- `-ENOMEM`: The range contains an unmapped hole, or the length exceeds
  `RLIMIT_MEMLOCK`.
- `-ESRCH`: There is no current process.
