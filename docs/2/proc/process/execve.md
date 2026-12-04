# execve(2)

## SYNOPSIS

```c
int execve(const char* path, char* const argv[], char* const envp[]);
```

## DESCRIPTION

Replaces the calling process image with the executable at path. The process ID, process group, and working directory remain associated with the process. Descriptors without FD_CLOEXEC remain open; descriptors marked FD_CLOEXEC are closed. The argument and environment vectors are copied before the image is replaced.

## RETURN VALUE

Does not return on success. On failure, returns -1 and sets errno.

## ERRORS

- `E2BIG`: The argument or environment vector exceeds its limit.
- `EFAULT`: An argv or envp vector or string pointer is not readable userspace memory. libc resolves path before the syscall, so a null path returns EINVAL and an invalid non-null path pointer can fault in libc instead of returning EFAULT.
- `EINVAL`: The path is null, the file is nonempty but is not a valid ELF executable image (malformed header, unsupported executable type, or invalid segment metadata), or the process has more than one thread.
- `ENAMETOOLONG`: The resolved path exceeds the libc path buffer.
- `ENOENT`: The executable path does not exist or cannot be opened. The kernel also returns this when there is no current process or thread context.
- `ENOEXEC`: The file is empty.
- `ENOMEM`: The replacement image cannot be allocated.
- `ESRCH`: The current process or thread could not be retained for image replacement.

## NOTES

Argument limits come from the kernel resource policy in [kernel/include/astia/resource_limits.hpp](https://github.com/arlirad/astia/blob/main/kernel/include/astia/resource_limits.hpp):

- `argv` and `envp` each accept at most 256 entries, counting `argv[0]`. A non-NULL entry at index 256 fails with `E2BIG`.
- Each argument or environment string is at most 4096 bytes including its NUL terminator.
- All `argv` and `envp` strings together use at most 131072 bytes, matching libc's `ARG_MAX`.

Exceeding any of these limits fails before the old image is replaced, so the calling process keeps running with its original arguments and memory.

Multithreaded exec is not supported: a process with more than one thread is rejected with EINVAL instead of leaving the other threads pointing at the replaced image. Join or detach the other threads before exec.

Relative paths are resolved against the caller's working directory by libc before the syscall. The public wrapper is implemented in [libc/src/sys/unistd.c](https://github.com/arlirad/astia/blob/main/libc/src/sys/unistd.c); the kernel syscall entry is [kernel/src/proc/syscalls/process/execve.cpp](https://github.com/arlirad/astia/blob/main/kernel/src/proc/syscalls/process/execve.cpp), and image loading is [kernel/src/exec/elf/loader/exec.cpp](https://github.com/arlirad/astia/blob/main/kernel/src/exec/elf/loader/exec.cpp).
