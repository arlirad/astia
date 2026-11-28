# setregid(2)

## SYNOPSIS

```c
long astia_setregid(uint32_t r, uint32_t e);
```

## DESCRIPTION

Sets the real and effective GIDs. The raw ABI represents the libc sentinel value -1 as the unsigned all-ones value.

## RETURN VALUE

Returns zero, or a negative errno.

## ERRORS

- `-EINVAL`: Either argument is below the sentinel or outside the unsigned 32-bit range.
- `-EPERM`: The requested GID transition is not allowed for the current effective GID.
- `-ESRCH`: There is no current process.

## NOTES

Each requested GID must match the caller's real, effective, or saved set-group-ID unless the effective GID is zero, which may select any 32-bit GID. The sentinel all-ones value leaves the corresponding GID unchanged. Setting the real GID, or setting the effective GID to a value other than the previous real GID, sets the saved set-group-ID to the new effective GID.
