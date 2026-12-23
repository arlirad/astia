# sigqueue(2)

## SYNOPSIS

```c
long astia_sigqueue(int32_t pid, int32_t signal, astia_sigval_t value);
```

## DESCRIPTION

Queue a signal together with a pointer-sized payload.

`pid` selects the target exactly like `kill`: a positive value names
one process, zero the caller's process group, -1 every process the
caller may signal, and any other negative value the process group
`-pid`.

For a realtime signal every call queues one instance carrying `value`;
the target holds at most `ASTIA_SIGQUEUE_MAX` of them, and a send past
the bound fails with `-EAGAIN`. A classic signal still coalesces with
any pending instance of the same number, so only the most recent
payload survives, and a failed queue of a classic signal reports
`-EINVAL`.

The receiver reads the payload as `si_value` from an `SA_SIGINFO`
handler or from `sigwait`/`sigtimedwait`, with `si_code` set to
`ASTIA_SI_QUEUE` and `si_pid`/`si_uid` naming the sender.

## RETURN VALUE

Returns zero on success or a negative errno.

## ERRORS

- `-EAGAIN`: The target's realtime signal queue is full.
- `-EINVAL`: The signal number or pid selector is invalid, or a classic
  signal could not be queued.
- `-EPERM`: No process in the target audience may be signalled by the
  caller.
- `-ESRCH`: The target process or group does not exist, or there is no
  current process.
