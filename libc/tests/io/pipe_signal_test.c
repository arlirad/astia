/*
 * The EPIPE/SIGPIPE rule shared by write, writev, send, sendto and sendmsg.
 *
 * The backend only runs on Astia, so the host test links the libc's raise()
 * with a fake process seam and checks the decision the backend makes.
 */

#include "aio/pipe_signal.h"
#include "internal/process_port.h"
#include <sys/socket.h>

#include <errno.h>
#include <signal.h>
#include <stdio.h>

_Static_assert(MSG_NOSIGNAL == ASTIA_AIO_MSG_NOSIGNAL,
               "the AIO flag value must match the public MSG_NOSIGNAL");

static int failures;
static int raised_signal;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            fprintf(stderr, "pipe_signal check failed: %s:%d: %s\n", __FILE__, __LINE__, \
                    #condition);                                                         \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

long __astia_process_gettid(void) {
    return 1;
}

long __astia_process_thread_kill(unsigned long tid, int signal) {
    (void) tid;

    raised_signal = signal;

    return 0;
}

/* signal.c contains the whole POSIX surface; only raise() is under test, so
   the rest answers "not implemented" instead of pulling a host port in. */
long __astia_process_sigaction(int signal, const struct astia_sigaction* action,
                               struct astia_sigaction* old_action) {
    (void) signal;
    (void) action;
    (void) old_action;

    return -ENOSYS;
}

long __astia_process_sigprocmask(int how, unsigned int set, unsigned int* old_set) {
    (void) how;
    (void) set;
    (void) old_set;

    return -ENOSYS;
}

long __astia_process_sigwait(const unsigned int* set, int* signal) {
    (void) set;
    (void) signal;

    return -ENOSYS;
}

long __astia_process_sigpending(unsigned int* set) {
    (void) set;

    return -ENOSYS;
}

long __astia_process_sigtimedwait(const unsigned int* set, astia_siginfo_t* info,
                                  const void* timeout) {
    (void) set;
    (void) info;
    (void) timeout;

    return -ENOSYS;
}

long __astia_process_sigsuspend(const unsigned int* mask) {
    (void) mask;

    return -ENOSYS;
}

long __astia_process_kill(int pid, int signal) {
    (void) pid;
    (void) signal;

    return -ENOSYS;
}

int main(void) {
    raised_signal = 0;

    CHECK(__astia_aio_pipe_signal(-EPIPE, 0) == -EPIPE);
    CHECK(raised_signal == SIGPIPE);

    raised_signal = 0;

    CHECK(__astia_aio_pipe_signal(-EPIPE, MSG_NOSIGNAL) == -EPIPE);
    CHECK(raised_signal == 0);

    raised_signal = 0;

    CHECK(__astia_aio_pipe_signal(-EPIPE, MSG_DONTWAIT | MSG_NOSIGNAL) == -EPIPE);
    CHECK(raised_signal == 0);

    raised_signal = 0;

    CHECK(__astia_aio_pipe_signal(-EIO, 0) == -EIO);
    CHECK(raised_signal == 0);

    raised_signal = 0;
    errno         = EBUSY;

    CHECK(__astia_aio_pipe_signal(-EPIPE, 0) == -EPIPE);
    CHECK(raised_signal == SIGPIPE);
    CHECK(errno == EBUSY);

    if (failures == 0)
        printf("pipe_signal tests ok\n");

    return failures != 0;
}
