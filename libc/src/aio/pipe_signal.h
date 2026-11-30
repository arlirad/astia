#pragma once

/*
 * One rule for every write-like operation: the kernel reports EPIPE, the
 * libc raises SIGPIPE, and MSG_NOSIGNAL suppresses the signal (the result
 * stays EPIPE).  errno is preserved around the raise so the caller still
 * sees the error the operation would have reported.
 *
 * Kept in a header so the AIO backend and its host test share the exact
 * rule.  <sys/socket.h> cannot be included here: the AIO ABI header defines
 * its own AF_* enumerators and the two collide in the backend; the test
 * asserts that this value matches the public MSG_NOSIGNAL instead.
 */

#include <errno.h>
#include <signal.h>

#define ASTIA_AIO_MSG_NOSIGNAL 0x4000

static inline long __astia_aio_pipe_signal(long result, int flags) {
    if (result != -EPIPE || (flags & ASTIA_AIO_MSG_NOSIGNAL) != 0)
        return result;

    const int saved = errno;

    (void) raise(SIGPIPE);

    errno = saved;

    return result;
}
