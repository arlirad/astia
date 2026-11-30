#include "internal/file_port.h"
#include "internal/net_ifreq.h"
#include <sys/ioctl.h>
#include <sys/stat.h>

#include <errno.h>
#include <stdarg.h>
#include <termios.h>
#include <unistd.h>

int ioctl(int fd, unsigned long request, ...) {
    va_list ap;
    void*   arg;

    size_t length = 0;
    long   rc;

    if (fd < 0) {
        errno = EBADF;

        return -1;
    }

    if (request == TIOCSCTTY) {
        arg = NULL;
    }
    else {
        va_start(ap, request);

        arg = va_arg(ap, void*);

        va_end(ap);
    }

    /* Legacy <net/if.h> requests are a Linux ABI that libc emulates over the
     * netlink control socket; the kernel never sees them. */
    if (__astia_ifreq_supported(request)) {
        struct stat status;

        if (fstat(fd, &status) != 0)
            return -1;

        rc = __astia_ifreq_ioctl(request, arg);
        if (rc < 0) {
            errno = (int) -rc;

            return -1;
        }

        return (int) rc;
    }

    if (request == TCGETS || request == TCSETS || request == TCSETSW ||
        request == TCSETSF) {
        length = sizeof(struct termios);
    }
    else if (request == TCFLSH) {
        length = sizeof(int);
    }
    else if (request == TCSBRK || request == TCXONC) {
        length = sizeof(int);
    }
    else if (request == TIOCGWINSZ || request == TIOCSWINSZ) {
        length = sizeof(struct winsize);
    }
    else if (request == TIOCGPGRP || request == TIOCSPGRP) {
        length = sizeof(int);
    }
    else if (request == TIOCGPTN || request == TIOCSPTLCK || request == TIOCGPTLCK) {
        length = sizeof(int);
    }
    else if (request == TIOCSCTTY) {
        length = 0;
    }
    else if (request == TIOCGNAME) {
        length = sizeof(struct astia_tty_name);
    }
    else {
        errno = ENOTTY;

        return -1;
    }

    rc = __astia_fio_ioctl(fd, request, arg, length);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    return (int) rc;
}
