#include "../../src/internal/socket_wire.h"
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/uio.h>

#include <errno.h>
#include <stdint.h>

extern long syscall(long number, ...);
extern int* __errno_location(void);

#define HOST_ERRNO (*__errno_location())

typedef struct {
    uint32_t      length;
    uint32_t      family;
    unsigned char data[120];
} astia_sockaddr_shim;

static long host_sockaddr(const void* address, unsigned char* raw, unsigned int* length) {
    const astia_sockaddr_shim* in = address;

    if (!in || (in->family != AF_UNIX && in->family != AF_INET) || in->length < 2 ||
        in->length > 2 + sizeof in->data)
        return -EINVAL;

    /* The kernel ABI carries IPv4 as sin_port then sin_addr; the host
     * syscall wants a full sockaddr_in. */
    if (in->family == AF_INET) {
        struct sockaddr_in converted;

        if (in->length < 8)
            return -EINVAL;

        __builtin_memset(&converted, 0, sizeof converted);

        converted.sin_family = AF_INET;

        __builtin_memcpy(&converted.sin_port, in->data, 2);
        __builtin_memcpy(&converted.sin_addr, in->data + 2, 4);
        __builtin_memcpy(raw, &converted, sizeof converted);

        *length = sizeof converted;

        return 0;
    }

    raw[0] = (unsigned char) (in->family & 0xff);
    raw[1] = (unsigned char) ((in->family >> 8) & 0xff);

    __builtin_memcpy(raw + 2, in->data, in->length - 2);

    *length = in->length;

    return 0;
}

static void read_host_sockaddr(const unsigned char* raw, unsigned int raw_length,
                               void* address) {
    astia_sockaddr_shim* out = address;

    __builtin_memset(out, 0, sizeof *out);

    unsigned int copied = raw_length > 2 ? raw_length - 2 : 0;

    if (copied > sizeof out->data)
        copied = sizeof out->data;

    out->length = copied + (raw_length >= 2 ? 2 : raw_length);

    if (raw_length >= 2) {
        out->family = (uint32_t) raw[0] | ((uint32_t) raw[1] << 8);

        if (copied)
            __builtin_memcpy(out->data, raw + 2, copied);
    }
}

long __astia_fio_socket(int domain, int type, int protocol) {
    long rc = syscall(SYS_socket, domain, type, protocol);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_socketpair(int domain, int type, int protocol, int fds[2]) {
    long rc = syscall(SYS_socketpair, domain, type, protocol, fds);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_send(int fd, const void* buffer, unsigned long length, int flags) {
    long rc = syscall(SYS_sendto, fd, buffer, length, flags, 0, 0);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_setsockopt(int fd, int level, int option, const void* value,
                            uint32_t length) {
    long rc = syscall(SYS_setsockopt, fd, level, option, value, length);

    return rc < 0 ? -HOST_ERRNO : 0;
}

long __astia_fio_recv(int fd, void* buffer, unsigned long length, int flags) {
    long rc = syscall(SYS_recvfrom, fd, buffer, length, flags, 0, 0);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_sendmsg(int fd, const void* buffer, unsigned long length,
                         const struct __astia_socket_msghdr* header) {
    struct iovec  iov     = {(void*) buffer, length};
    struct msghdr message = {0};

    unsigned char raw[2 + 120];
    unsigned int  raw_length = 0;

    const void* name = __astia_socket_msghdr_name(header);

    if (name != NULL) {
        if (host_sockaddr(name, raw, &raw_length) < 0)
            return -EINVAL;

        message.msg_name    = raw;
        message.msg_namelen = raw_length;
    }

    message.msg_iov        = &iov;
    message.msg_iovlen     = 1;
    message.msg_control    = header->control;
    message.msg_controllen = header->controllen;

    long rc = syscall(SYS_sendmsg, fd, &message, header->flags);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_recvmsg(int fd, void* buffer, unsigned long length,
                         struct __astia_socket_msghdr* header) {
    struct iovec  iov     = {buffer, length};
    struct msghdr message = {0};

    unsigned char raw[sizeof(astia_sockaddr_shim)];
    unsigned int  raw_length = sizeof raw;

    void* name = (void*) __astia_socket_msghdr_name(header);

    if (name != NULL) {
        message.msg_name    = raw;
        message.msg_namelen = raw_length;
    }

    message.msg_iov        = &iov;
    message.msg_iovlen     = 1;
    message.msg_control    = header->control;
    message.msg_controllen = header->controllen;

    long rc = syscall(SYS_recvmsg, fd, &message, header->flags);

    if (rc < 0)
        return -HOST_ERRNO;

    if (name != NULL)
        read_host_sockaddr(raw, message.msg_namelen, name);

    header->msg_flags  = (uint32_t) message.msg_flags;
    header->controllen = (uint32_t) message.msg_controllen;

    return rc;
}

long __astia_fio_getsockopt(int fd, int level, int option, void* value, uint32_t capacity,
                            uint32_t* length) {
    unsigned int host_length = capacity;
    long         rc = syscall(SYS_getsockopt, fd, level, option, value, &host_length);
    if (rc < 0)
        return -HOST_ERRNO;

    *length = host_length;

    return 0;
}

#define UNSUPPORTED(name, signature) \
    long name signature {            \
        return -ENOSYS;              \
    }

long __astia_fio_bind(int fd, const void* address, uint32_t length) {
    unsigned char raw[2 + 120];
    unsigned int  n;

    (void) length;

    const long converted = host_sockaddr(address, raw, &n);
    if (converted < 0)
        return converted;

    long rc = syscall(SYS_bind, fd, raw, n);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_connect(int fd, const void* address, uint32_t length) {
    unsigned char raw[2 + 120];
    unsigned int  n;

    (void) length;

    const long converted = host_sockaddr(address, raw, &n);
    if (converted < 0)
        return converted;

    long rc = syscall(SYS_connect, fd, raw, n);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_listen(int fd, int backlog) {
    long rc = syscall(SYS_listen, fd, backlog);

    return rc < 0 ? -HOST_ERRNO : rc;
}

long __astia_fio_accept(int fd, void* address, uint32_t* length) {
    unsigned char raw[2 + 120];
    unsigned int  raw_length = sizeof raw;

    astia_sockaddr_shim* out = address;

    if (out == NULL) {
        long rc = syscall(SYS_accept, fd, 0, 0);

        return rc < 0 ? -HOST_ERRNO : rc;
    }

    if (length == NULL)
        return -EFAULT;

    long rc = syscall(SYS_accept, fd, raw, &raw_length);
    if (rc < 0)
        return -HOST_ERRNO;

    read_host_sockaddr(raw, raw_length, out);

    *length = raw_length;

    return rc;
}

long __astia_fio_recvfrom(int fd, void* buffer, unsigned long length, int flags,
                          void* address, uint32_t* address_length) {
    unsigned char raw[2 + 120];
    unsigned int  raw_length = sizeof raw;

    astia_sockaddr_shim* out = address;

    (void) address_length;

    long rc = syscall(SYS_recvfrom, fd, buffer, length, flags, raw, &raw_length);
    if (rc < 0)
        return -HOST_ERRNO;

    read_host_sockaddr(raw, raw_length, out);

    return rc;
}

long __astia_fio_sendto(int fd, const void* buffer, unsigned long length, int flags,
                        const void* address, uint32_t address_length) {
    unsigned char raw[sizeof(astia_sockaddr_shim)];
    unsigned int  raw_length = 0;

    (void) address_length;

    const long converted = host_sockaddr(address, raw, &raw_length);
    if (converted < 0)
        return converted;

    long rc = syscall(SYS_sendto, fd, buffer, length, flags, raw, raw_length);

    return rc < 0 ? -HOST_ERRNO : rc;
}

UNSUPPORTED(__astia_fio_shutdown, (int fd, int how))
UNSUPPORTED(__astia_fio_getsockname, (int fd, void* address, uint32_t length))
UNSUPPORTED(__astia_fio_getpeername, (int fd, void* address, uint32_t length))
