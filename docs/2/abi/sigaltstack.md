# sigaltstack(2)

## SYNOPSIS

```c
long astia_sigaltstack(const astia_stack_t* stack, astia_stack_t* old_stack);
```

## DESCRIPTION

Reads or changes the calling thread's alternate signal stack.

An enabled stack (`ss_flags == 0`) must be a mapped, writable range of at
least `ASTIA_MINSIGSTKSZ` bytes whose `ss_sp` is 16-byte aligned: delivery
places the saved context and restorer address on that stack.

## RETURN VALUE

Returns zero or a negative errno.

## ERRORS

- `-EFAULT`: Next or old points to inaccessible userspace memory.
- `-EINVAL`: The stack range or flags are invalid, or `ss_sp` is not aligned.
- `-EACCES`: The stack range is mapped but not writable.
- `-ENOMEM`: `ss_size` is smaller than `ASTIA_MINSIGSTKSZ`, the range
  overflows, or the stack range is not mapped.
- `-EPERM`: The alternate stack is being changed while the thread executes on
  it.
- `-ESRCH`: There is no current thread.

## NOTES

The alternate stack is per-thread.
