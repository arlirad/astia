#pragma once

/*
 * Legacy <net/if.h> ioctl translation over the netlink control socket.
 *
 * The kernel exposes one network control plane (netlink); these requests are
 * a Linux-era ABI that libc emulates on top of it.  Returns 0 or a negative
 * errno.
 */

/// True for the legacy <net/if.h> requests libc handles itself.
int __astia_ifreq_supported(unsigned long request);

long __astia_ifreq_ioctl(int fd, unsigned long request, void* argument);
