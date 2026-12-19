# madvise(2)

## SYNOPSIS

```c
long astia_madvise(void* addr, uint64_t len, uint32_t advice);
```

## DESCRIPTION

Advise the kernel about a virtual range.

The advice must be one of the known `MADV_*` hints, and `addr` must name
a page boundary of a range mapped in the calling process. Accepted
advice is a hint this kernel can honour by leaving the pages alone.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-EINVAL`: The advice is unknown, the base is not page-aligned, or the
  range is invalid.
- `-ENOMEM`: The range contains an unmapped hole.
- `-ESRCH`: There is no current process.
