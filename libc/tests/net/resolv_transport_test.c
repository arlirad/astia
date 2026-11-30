#include "internal/resolv.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <poll.h>
#include <stdio.h>
#include <string.h>

static unsigned char query_copy[512];
static size_t        query_length;

int socket(int domain, int type, int protocol) {
    (void) domain;
    (void) type;
    (void) protocol;

    return 123;
}

ssize_t sendto(int fd, const void* buffer, size_t length, int flags,
               const struct sockaddr* destination, socklen_t destination_length) {
    (void) fd;
    (void) flags;
    (void) destination;
    (void) destination_length;

    if (length > sizeof query_copy)
        return -1;

    memcpy(query_copy, buffer, length);

    query_length = length;

    return (ssize_t) length;
}

int poll(struct pollfd* descriptors, size_t count, int timeout) {
    (void) descriptors;
    (void) count;
    (void) timeout;

    return 1;
}

ssize_t recvfrom(int fd, void* buffer, size_t length, int flags, struct sockaddr* source,
                 socklen_t* source_length) {
    (void) fd;
    (void) flags;

    if (length < query_length + 16)
        return -1;

    unsigned char* response = buffer;

    memcpy(response, query_copy, query_length);

    response[2] = 0x81; /* response, recursion available */
    response[3] = 0x80;
    response[6] = 0x00; /* one answer */
    response[7] = 0x01;

    size_t offset = query_length;

    response[offset++] = 0xc0; /* name pointer to the question */
    response[offset++] = 0x0c;
    response[offset++] = 0x00; /* type A */
    response[offset++] = 0x01;
    response[offset++] = 0x00; /* class IN */
    response[offset++] = 0x01;
    response[offset++] = 0x00; /* ttl */
    response[offset++] = 0x00;
    response[offset++] = 0x00;
    response[offset++] = 60;
    response[offset++] = 0x00; /* rdlength */
    response[offset++] = 0x04;
    response[offset++] = 203;
    response[offset++] = 0;
    response[offset++] = 113;
    response[offset++] = 7;

    if (source != NULL) {
        struct sockaddr_in* address = (struct sockaddr_in*) source;

        memset(address, 0, sizeof *address);

        address->sin_family = AF_INET;
        address->sin_port   = htons(53);

        if (inet_pton(AF_INET, "1.1.1.1", &address->sin_addr) != 1)
            return -1;
    }

    if (source_length != NULL)
        *source_length = sizeof(struct sockaddr_in);

    return (ssize_t) offset;
}

const char* __astia_resolv_config_path(void) {
    return "/dev/null";
}

const char* __astia_resolv_conf_path(void) {
    return "/dev/null";
}

int main(void) {
    unsigned char address[4] = {0};

    if (__astia_resolve_ipv4("example.com", address) != 0) {
        fprintf(stderr, "transport resolution failed\n");

        return 1;
    }

    if (memcmp(address, "\xcb\x00\x71\x07", 4) != 0) {
        fprintf(stderr, "transport returned the wrong address\n");

        return 1;
    }

    return 0;
}
