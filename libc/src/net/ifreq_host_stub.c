/*
 * Host-test stand-in for the legacy ifreq emulation.
 *
 * ifreq.c talks to the netlink control socket, which only exists on Astia.
 * Host libc tests link their own file backend and do not exercise SIOC*
 * requests, so this stub keeps ioctl() linkable without pulling the Astia
 * AIO port (backend_aio.c) into the test binaries.
 */

#include "internal/net_ifreq.h"

#include <errno.h>

int __astia_ifreq_supported(unsigned long request) {
    (void) request;

    return 0;
}

long __astia_ifreq_ioctl(int fd, unsigned long request, void* argument) {
    (void) fd;
    (void) request;
    (void) argument;

    return -ENOTTY;
}
