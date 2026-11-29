# setresgid(2)

## SYNOPSIS

```c
long astia_setresgid(uint32_t r, uint32_t e, uint32_t s);
```

## DESCRIPTION

Sets the real, effective, and saved gid IDs. The raw ABI represents the libc sentinel value -1 as the unsigned all-ones value, leaving that ID unchanged.

## RETURN VALUE

Returns zero, or a negative errno.

## ERRORS

- `-EINVAL`: An argument is below the sentinel or outside the unsigned 32-bit range.
- `-EPERM`: The requested transition is not allowed for the current credentials.
- `-ESRCH`: There is no current process.

## NOTES

A non-root caller may name only the current real, effective, or saved ID for each field; an effective ID of zero may select any 32-bit value. Setting one field leaves the others untouched, and the kernel records the new saved ID for later credential checks.
