# spawnve(2)

## SYNOPSIS

```c
long astia_spawnve(const char* path, char* const argv[], char* const envp[]);
```

## DESCRIPTION

Create a process using asynchronous streamed ELF loading.

Copies the vectors, creates a child process, and builds its initial
user stack. The child inherits the caller's descriptors and cwd.

## RETURN VALUE

Returns the child PID, or a negative errno.

## ERRORS

- `-E2BIG`: The argument or environment vector exceeds its limit: more than 256 entries (counting `argv[0]`), a string longer than 4096 bytes including its terminator, or more than 131072 bytes of strings across both vectors.
- `-EFAULT`: A path, vector, or string pointer is invalid.
- `-ENOENT`: The executable path does not exist.
- `-EINVAL`: The file is malformed or truncated.
- `-ENOMEM`: The image or process cannot be allocated.
- `-EAGAIN`: The process or thread registry is full.

The limits come from `resource_limits::policy` in [kernel/include/astia/resource_limits.hpp](https://github.com/arlirad/astia/blob/main/kernel/include/astia/resource_limits.hpp). A vector that exceeds them is rejected instead of being truncated.
