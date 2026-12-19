# munlockall(2)

## SYNOPSIS

```c
long astia_munlockall(void);
```

## DESCRIPTION

Unlock all mapped memory of the calling process.

The kernel has no swap, so there is no residency state to release; the
call succeeds once a current process is established.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-ESRCH`: There is no current process.
