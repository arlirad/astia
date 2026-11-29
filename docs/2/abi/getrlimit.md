# getrlimit(2)

## SYNOPSIS

```c
long astia_getrlimit(int32_t resource, astia_rlimit* limit);
```

## DESCRIPTION

Reads the calling process's resource limit into output. Every standard
`RLIMIT_*` identifier in `<astia/api/syscalls.h>` is recognised.

Enforced resources return the stored per-process value:

| Resource | Default `{cur, max}` | Enforced by |
| --- | --- | --- |
| `RLIMIT_NOFILE` | `{64, 64}` | descriptor allocation and lookup |
| `RLIMIT_AS` | `{~0, ~0}` | `mmap`/`mremap` address-space accounting |
| `RLIMIT_STACK` | `{262144, 262144}` | main-thread stack mapping at exec |
| `RLIMIT_FSIZE` | `{~0, ~0}` | regular-file `write`/`writev` and `ftruncate` |
| `RLIMIT_NPROC` | `{64, 64}` | per-uid process creation |

Recognised resources without an enforcement point report a documented fixed
default. `setrlimit` rejects any change to these values.

| Resource | Reported `{cur, max}` | Reason |
| --- | --- | --- |
| `RLIMIT_CPU` | `{~0, ~0}` | no per-process CPU accounting |
| `RLIMIT_DATA` | `{~0, ~0}` | no separate data-segment accounting |
| `RLIMIT_RSS` | `{~0, ~0}` | no resident-set accounting |
| `RLIMIT_CORE` | `{0, 0}` | no core-dump path |
| `RLIMIT_MEMLOCK` | `{0, 0}` | no `mlock` facility |
| `RLIMIT_LOCKS` | `{~0, ~0}` | no per-process lock accounting |
| `RLIMIT_SIGPENDING` | `{~0, ~0}` | no per-user signal queue limit |
| `RLIMIT_MSGQUEUE` | `{0, 0}` | no POSIX message queues |
| `RLIMIT_NICE` | `{0, 0}` | no nice-limit policy |
| `RLIMIT_RTPRIO` | `{0, 0}` | no realtime-priority policy |
| `RLIMIT_RTTIME` | `{~0, ~0}` | no realtime CPU budget |

## RETURN VALUE

Returns zero, or a negative errno.

## ERRORS

- `-EFAULT`: Output is null or not writable userspace memory.
- `-EINVAL`: Resource is not a recognised `RLIMIT_*` identifier.
- `-ESRCH`: There is no current process.

## NOTES

The limits are process-local and are inherited by fork and exec. An identifier
at or above `RLIMIT_NLIMITS`, or a negative identifier, is unknown.
