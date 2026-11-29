# mprotect(2)

## SYNOPSIS

```c
long astia_mprotect(void* addr, uint64_t len, uint32_t prot);
```

## DESCRIPTION

Changes the page permissions for a mapped virtual range.

Adding `PROT_WRITE` to a `MAP_SHARED` file mapping requires the open
file description retained by the mapping to have been opened for
writing. A mapping created from a read-only descriptor cannot become
writable, even while that descriptor remains open. `MAP_PRIVATE`
mappings are copy-on-write and may gain `PROT_WRITE`, and shared
anonymous mappings have no file backing and may gain it as well.

The rule applies to every transition that adds write access,
including `PROT_NONE` to `PROT_WRITE` and a repeated `mprotect` after
an earlier successful change.

## RETURN VALUE

Returns 0 on success, or a negative errno.

## ERRORS

- `-EACCES`: `PROT_WRITE` was requested for a `MAP_SHARED` file mapping whose retained file description was not opened for writing.
- `-EINVAL`: The address, length, protection, or mapped range is invalid.
- `-ENOMEM`: Page-table metadata could not be allocated.
