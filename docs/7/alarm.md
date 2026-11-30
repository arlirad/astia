# alarm(7)

## NAME

`alarm` - schedule a one-shot `SIGALRM` for the calling process

## SYNOPSIS

```c
#include <unistd.h>

unsigned int alarm(unsigned int seconds);
```

## DESCRIPTION

`alarm(seconds)` replaces the caller's pending alarm. A nonzero value arms a
timer in seconds; zero cancels it. The call returns the number of whole
seconds remaining on the replaced timer, rounded up, or zero when none was
active. When the timer expires, the kernel queues `SIGALRM` and wakes an
interruptible wait in the process.

Only one alarm is tracked per process. Re-arming replaces rather than queues
alarms, and a process that exits cannot receive its pending alarm.

## ERRORS

The libc wrapper returns zero and sets `errno` if the syscall fails. The
kernel returns `-EINVAL` for a negative or unrepresentable interval, `-ESRCH`
when no current process is available, and `-EIO` when the architecture has no
timer source.

## NOTES

Alarm delivery is tick based, so expiration has timer-tick resolution. Only one
alarm is tracked per process.
