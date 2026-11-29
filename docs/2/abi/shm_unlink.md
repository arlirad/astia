# shm_unlink(2)

## SYNOPSIS

```c
long astia_shm_unlink(const char* name);
```

## DESCRIPTION

Removes the name of a process-owned shared-memory object.

## RETURN VALUE

Returns zero or a negative errno.

## ERRORS

- `-EACCES`: The caller is neither the object's owner nor privileged.
- `-EFAULT`: Name is not readable userspace memory.
- `-ENOENT`: The named object does not exist.
- `-ESRCH`: There is no current process.

## NOTES

Only the creator and privileged callers may remove a name.  Open references
remain valid after unlink.
