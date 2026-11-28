# setreuid(2)

## SYNOPSIS

```c
long astia_setreuid(uint32_t r, uint32_t e);
```

## DESCRIPTION

Sets the real and effective UIDs. The raw ABI represents the libc sentinel value -1 as the unsigned all-ones value.

## RETURN VALUE

Returns zero, or a negative errno.

## ERRORS

- `-EINVAL`: Either argument is below the sentinel or outside the unsigned 32-bit range.
- `-EPERM`: The requested UID transition is not allowed for the current effective UID.
- `-ESRCH`: There is no current process.

## NOTES

Each requested UID must match the caller's real, effective, or saved set-user-ID unless the effective UID is zero, which may select any 32-bit UID. The sentinel all-ones value leaves the corresponding UID unchanged. Setting the real UID, or setting the effective UID to a value other than the previous real UID, sets the saved set-user-ID to the new effective UID.
