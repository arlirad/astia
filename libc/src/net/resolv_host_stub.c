#include "internal/resolv.h"

/*
 * Host-test stand-in for the DNS transport.  The codec and configuration
 * parser live in resolv_codec.c and stay available to the host tests; only
 * the socket path is stubbed.
 */

int __astia_resolve_ipv4(const char* name, unsigned char address[4]) {
    (void) name;
    (void) address;

    return -1;
}
