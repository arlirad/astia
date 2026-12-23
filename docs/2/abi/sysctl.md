# sysctl(2)

## SYNOPSIS

```c
long astia_sysctl(const char* path, void* value, uint64_t* len, uint32_t flags);
```

## DESCRIPTION

Read or write a kernel tunable by path.

`path` is a NUL-terminated dotted name such as `proc.hostname`. The
registry decides which names exist and what each value holds: a 32- or
64-bit integer, a boolean, or a string. Exactly one of `SYSCTL_READ` and
`SYSCTL_WRITE` must be set in `flags`.

`len` is in/out: it carries the `value` capacity for a read and the
value length for a write, and the kernel always stores the value's size
back - also when a read fails with `-ENOSPC` because the buffer was too
small. Scalar values are copied in their native representation;
strings are NUL-terminated on read and stored without the terminator on
write.

The lookup is exact: there are no wildcards and no directory listing.
Each entry carries a mode, an owner UID and a GID, and access is checked
like a file - read permission for `SYSCTL_READ`, write permission for
`SYSCTL_WRITE`.

`proc.hostname` (mode 0644) is the only tunable today. It is the string
`uname` reports as `nodename`, initialized to `astia`; writing it
changes the hostname.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-EACCES`: The caller lacks read or write permission on the entry.
- `-EFAULT`: `path` is unreadable or too long, or `value`/`len` is
  inaccessible userspace memory.
- `-EINVAL`: `flags` does not select exactly one operation, a write
  length is zero or over the maximum, a scalar write length differs
  from the value size, or the value cannot be represented.
- `-ENOENT`: No tunable is registered at `path`.
- `-ENOSPC`: A read buffer is too small (the required size is stored in
  `len`), or a written string does not fit the cell.
- `-ESRCH`: There is no current process.
