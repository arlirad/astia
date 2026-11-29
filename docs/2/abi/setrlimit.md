# setrlimit(2)

## SYNOPSIS

```c
long astia_setrlimit(int32_t resource, const astia_rlimit* limit);
```

## DESCRIPTION

Changes a resource limit from input. Every standard `RLIMIT_*` identifier in
`<astia/api/syscalls.h>` is recognised.

Enforced resources store the requested value:

| Resource | Kernel ceiling | Enforcement |
| --- | --- | --- |
| `RLIMIT_NOFILE` | 64 | descriptor allocation and lookup |
| `RLIMIT_AS` | unlimited | `mmap`/`mremap` address-space accounting |
| `RLIMIT_STACK` | 262144 bytes | main-thread stack mapping at the next exec |
| `RLIMIT_FSIZE` | unlimited | regular-file `write`/`writev` and `ftruncate` |
| `RLIMIT_NPROC` | 64 | per-uid process creation |

Recognised resources without an enforcement point (`RLIMIT_CPU`,
`RLIMIT_DATA`, `RLIMIT_RSS`, `RLIMIT_CORE`, `RLIMIT_MEMLOCK`, `RLIMIT_LOCKS`,
`RLIMIT_SIGPENDING`, `RLIMIT_MSGQUEUE`, `RLIMIT_NICE`, `RLIMIT_RTPRIO`,
`RLIMIT_RTTIME`) report the documented default from `getrlimit(2)`. A request
that differs from that default is rejected with `-EPERM` rather than storing a
limit the kernel never consults. This is stricter than Linux, where several of
these limits are settable even though they have little or no effect.

`RLIMIT_STACK` sizes the main-thread stack on the next exec, rounded down to a
page. The stack cannot grow beyond the fixed 256 KiB slot below the user stack
top, so the hard ceiling is 262144. Threads created through `thread_create`
carry their own caller-supplied stacks and are not bounded by this value.

The `RLIMIT_FSIZE` ceiling is checked before a regular-file write is submitted:
a write whose end offset would exceed the limit fails with `-EFBIG` and does not
reach the filesystem. The whole write is rejected; Astia does not perform the
POSIX partial write up to the limit and does not raise `SIGXFSZ` yet.
`ftruncate` rejects a target length above the limit with `-EFBIG`.

`RLIMIT_NPROC` is counted per real user ID at process registration, under the
process registry lock, and the child inherits the parent's limits. Exceeding the
limit makes fork or spawn fail with `-EAGAIN`. Effective UID 0 bypasses the
check.

## RETURN VALUE

Returns zero, or a negative errno.

## ERRORS

- `-EFAULT`: Input is null or not readable userspace memory.
- `-EINVAL`: Resource is unknown, `current > maximum`, or `maximum` exceeds the
  kernel ceiling for a `RLIMIT_NOFILE`, `RLIMIT_STACK`, or `RLIMIT_NPROC` limit.
  Lowering `RLIMIT_AS` below the bytes already mapped also fails with `-EINVAL`.
- `-EPERM`: An unprivileged caller tries to raise a hard limit, or any caller
  tries to change a recognised resource that has no enforcement point.
- `-ESRCH`: There is no current process.

## NOTES

An unprivileged process may lower a hard limit but may not raise it. A
privileged process (effective UID 0) may raise a hard limit up to the kernel
ceiling. Lowering a soft limit takes effect immediately and is visible on the
next `getrlimit`. The limits are process-local and are inherited by fork and
exec.
