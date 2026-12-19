# mlockall(2)

## SYNOPSIS

```c
long astia_mlockall(uint32_t flags);
```

## DESCRIPTION

Lock all mapped memory of the calling process.

Accepts `MCL_CURRENT`, `MCL_FUTURE` and `MCL_ONFAULT`. The kernel has no
swap, so every mapping is already resident as far as eviction is
concerned and a valid request needs no further work; `MCL_ONFAULT` is
accepted as the weaker form of the same lock.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-EINVAL`: The flags are not a combination of the known `MCL_*` values.
- `-ESRCH`: There is no current process.
