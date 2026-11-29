#include "../internal/socket_wire.h"
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
long __astia_fio_socket(int, int, int);
long __astia_fio_bind(int, const void*, uint32_t);
long __astia_fio_socketpair(int, int, int, int[2]);
long __astia_fio_getsockopt(int, int, int, void*, uint32_t, uint32_t*);
long __astia_fio_setsockopt(int, int, int, const void*, uint32_t);
long __astia_fio_getsockname(int, void*, uint32_t);
long __astia_fio_getpeername(int, void*, uint32_t);
long __astia_fio_shutdown(int, int);
long __astia_fio_listen(int, int);
long __astia_fio_accept(int, void*, uint32_t*);
long __astia_fio_connect(int, const void*, uint32_t);
long __astia_fio_send(int, const void*, unsigned long, int);
long __astia_fio_recv(int, void*, unsigned long, int);
long __astia_fio_sendto(int, const void*, unsigned long, int, const void*, uint32_t);
long __astia_fio_recvfrom(int, void*, unsigned long, int, void*, uint32_t*);
long __astia_fio_sendmsg(int, const void*, unsigned long,
                         const struct __astia_socket_msghdr*);
long __astia_fio_recvmsg(int, void*, unsigned long, struct __astia_socket_msghdr*);

static int r(long v) {
    if (v < 0) {
        errno = (int) -v;

        return -1;
    }

    return (int) v;
}

typedef struct {
    uint32_t      len;
    uint32_t      family;
    unsigned char data[120];
} astia_sockaddr;

int socket(int d, int t, int p) {
    return r(__astia_fio_socket(d, t, p));
}

int socketpair(int d, int t, int p, int fds[2]) {
    return r(__astia_fio_socketpair(d, t, p, fds));
}

int shutdown(int f, int how) {
    return r(__astia_fio_shutdown(f, how));
}

int getsockopt(int fd, int level, int option, void* value, socklen_t* length) {
    uint32_t capacity;

    long rc;

    if (value == NULL || length == NULL) {
        errno = EFAULT;

        return -1;
    }

    capacity = *length;
    rc       = __astia_fio_getsockopt(fd, level, option, value, capacity, &capacity);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    *length = (socklen_t) capacity;

    return 0;
}

/*
 * The AF_INET transport owns socket options in the TCP/UDP modules.  Until
 * that path grows an AIO op, accept the options the HTTP clients set and
 * reject the rest; returning failure here would only produce noisy logs.
 */
int setsockopt(int fd, int level, int option, const void* value, socklen_t length) {
    if (fd < 0 || value == NULL) {
        errno = value == NULL ? EFAULT : EBADF;

        return -1;
    }

    if (length != sizeof(int)) {
        errno = EINVAL;

        return -1;
    }

    if (level == SOL_SOCKET) {
        switch (option) {
        case SO_KEEPALIVE:
            return r(__astia_fio_setsockopt(fd, level, option, value, sizeof(int)));
        case SO_REUSEADDR:
        case SO_REUSEPORT:
        case SO_BROADCAST:
        case SO_RCVBUF:
        case SO_SNDBUF:
        case SO_LINGER:
        case SO_RCVTIMEO:
        case SO_SNDTIMEO:
            return 0;
        default:
            break;
        }
    }
    else if (level == IPPROTO_TCP) {
        switch (option) {
        case TCP_KEEPIDLE:
        case TCP_KEEPINTVL:
        case TCP_KEEPCNT:
            return r(__astia_fio_setsockopt(fd, level, option, value, sizeof(int)));
        case TCP_NODELAY:
            return 0;
        default:
            break;
        }
    }

    errno = ENOPROTOOPT;

    return -1;
}

static unsigned int fill_address(const astia_sockaddr* in, struct sockaddr* out,
                                 unsigned int capacity);

static int socket_address(int fd, struct sockaddr* address, socklen_t* length, int peer) {
    if (address == NULL || length == NULL) {
        errno = EFAULT;

        return -1;
    }

    astia_sockaddr value;

    memset(&value, 0, sizeof value);

    value.len = sizeof value;

    long rc;

    if (peer)
        rc = __astia_fio_getpeername(fd, &value, sizeof value);
    else
        rc = __astia_fio_getsockname(fd, &value, sizeof value);

    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    *length = fill_address(&value, address, *length);

    return 0;
}

int getsockname(int fd, struct sockaddr* address, socklen_t* length) {
    return socket_address(fd, address, length, 0);
}

int getpeername(int fd, struct sockaddr* address, socklen_t* length) {
    return socket_address(fd, address, length, 1);
}

static int addr(const struct sockaddr* in, unsigned int n, astia_sockaddr* out) {
    if (in == NULL) {
        errno = EFAULT;

        return -1;
    }

    switch (in->sa_family) {
    case AF_UNIX:
    case AF_INET:
    case AF_INET6:
    case AF_NETLINK:
        break;
    default:
        errno = EAFNOSUPPORT;

        return -1;
    }

    memset(out, 0, sizeof *out);

    out->family = in->sa_family;

    if (in->sa_family == AF_UNIX) {
        if (n < 3 || n > 110) {
            errno = EINVAL;

            return -1;
        }

        out->len = n;

        memcpy(out->data, ((const unsigned char*) in) + 2, n - 2);

        return 0;
    }

    if (in->sa_family == AF_INET) {
        const struct sockaddr_in* address = (const struct sockaddr_in*) in;

        if (n < sizeof *address) {
            errno = EINVAL;

            return -1;
        }

        /* The kernel ABI carries the IPv4 payload without sockaddr framing:
         * sin_port then sin_addr, both in network byte order. */
        out->len = 8;

        memcpy(out->data, &address->sin_port, 2);
        memcpy(out->data + 2, &address->sin_addr, 4);

        return 0;
    }

    if (n < 2 || n > 2 + sizeof(out->data)) {
        errno = EINVAL;

        return -1;
    }

    out->len = n;

    memcpy(out->data, ((const unsigned char*) in) + 2, n - 2);

    return 0;
}

static unsigned int fill_address(const astia_sockaddr* in, struct sockaddr* out,
                                 unsigned int capacity) {
    unsigned int path;

    if (in->family == AF_INET) {
        struct sockaddr_in address;

        if (in->len < 8)
            return in->len;

        memset(&address, 0, sizeof address);

        address.sin_family = AF_INET;

        memcpy(&address.sin_port, in->data, 2);
        memcpy(&address.sin_addr, in->data + 2, 4);

        if (out != NULL && capacity > 0) {
            unsigned int copied = sizeof address;

            if (copied > capacity)
                copied = capacity;

            memcpy(out, &address, copied);
        }

        return sizeof address;
    }

    if (in->len < 2)
        return in->len;

    path = in->len - 2;

    if (path > sizeof(struct sockaddr_un) - 2)
        path = sizeof(struct sockaddr_un) - 2;

    if (out != NULL && capacity >= 2) {
        unsigned int copied = path;

        if (copied > capacity - 2)
            copied = capacity - 2;

        out->sa_family = (unsigned short) in->family;

        if (copied)
            memcpy((unsigned char*) out + 2, in->data, copied);
    }

    return 2 + path;
}

int bind(int f, const struct sockaddr* a, unsigned int n) {
    astia_sockaddr x;

    if (addr(a, n, &x) < 0)
        return -1;

    return r(__astia_fio_bind(f, &x, sizeof x));
}

int listen(int f, int b) {
    return r(__astia_fio_listen(f, b));
}

int accept(int f, struct sockaddr* a, unsigned int* n) {
    astia_sockaddr x;
    uint32_t       length;

    unsigned int capacity;
    long         rc;

    if (a == NULL)
        return r(__astia_fio_accept(f, NULL, NULL));

    if (n == NULL) {
        errno = EFAULT;

        return -1;
    }

    memset(&x, 0, sizeof x);

    capacity = *n;
    length   = capacity;

    rc = __astia_fio_accept(f, &x, &length);
    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    *n = fill_address(&x, a, capacity);

    return (int) rc;
}

int connect(int f, const struct sockaddr* a, unsigned int n) {
    astia_sockaddr x;

    if (addr(a, n, &x) < 0)
        return -1;

    return r(__astia_fio_connect(f, &x, sizeof x));
}

long send(int f, const void* b, unsigned long n, int flags) {
    long v = __astia_fio_send(f, b, n, flags);
    if (v < 0) {
        errno = (int) -v;

        return -1;
    }

    return v;
}

long recv(int f, void* b, unsigned long n, int flags) {
    long v = __astia_fio_recv(f, b, n, flags);
    if (v < 0) {
        errno = (int) -v;

        return -1;
    }

    return v;
}

long sendto(int f, const void* b, unsigned long n, int flags, const struct sockaddr* a,
            unsigned int alen) {
    if (a == NULL)
        return send(f, b, n, flags);

    astia_sockaddr x;

    if (addr(a, alen, &x) < 0)
        return -1;

    long v = __astia_fio_sendto(f, b, n, flags, &x, sizeof x);
    if (v < 0) {
        errno = (int) -v;

        return -1;
    }

    return v;
}

long recvfrom(int f, void* b, unsigned long n, int flags, struct sockaddr* a,
              unsigned int* alen) {
    astia_sockaddr x;
    uint32_t       cap = sizeof x;

    if (a != NULL) {
        if (alen == NULL) {
            errno = EFAULT;

            return -1;
        }

        if (*alen < 2) {
            errno = EINVAL;

            return -1;
        }
    }

    long v = __astia_fio_recvfrom(f, b, n, flags, &x, &cap);
    if (v < 0) {
        errno = (int) -v;

        return -1;
    }

    if (a && alen)
        *alen = fill_address(&x, a, *alen);

    return v;
}

static int msg_data(const struct msghdr* m, void** out, size_t* out_total) {
    size_t total = 0;

    if (m->msg_iovlen != 0 && m->msg_iov == NULL) {
        errno = EFAULT;

        return -1;
    }

    for (size_t i = 0; i < m->msg_iovlen; ++i) {
        const struct iovec* iov = &m->msg_iov[i];

        if (iov->iov_len != 0 && iov->iov_base == NULL) {
            errno = EFAULT;

            return -1;
        }

        if (SIZE_MAX - total < iov->iov_len) {
            errno = EINVAL;

            return -1;
        }

        total += iov->iov_len;
    }

    if (total > UINT32_MAX) {
        errno = EINVAL;

        return -1;
    }

    *out       = NULL;
    *out_total = total;

    if (total == 0)
        return 0;

    *out = malloc(total);

    if (*out == NULL) {
        errno = ENOMEM;

        return -1;
    }

    return 0;
}

long sendmsg(int f, const struct msghdr* m, int flags) {
    void* data = NULL;

    size_t total = 0;

    astia_sockaddr destination;

    int has_destination = 0;

    if (m == NULL) {
        errno = EFAULT;

        return -1;
    }

    if (m->msg_controllen != 0 && m->msg_control == NULL) {
        errno = EFAULT;

        return -1;
    }

    if (m->msg_controllen > UINT32_MAX) {
        errno = EINVAL;

        return -1;
    }

    if (m->msg_name != NULL) {
        if (addr(m->msg_name, m->msg_namelen, &destination) < 0)
            return -1;

        has_destination = 1;
    }

    if (msg_data(m, &data, &total) < 0)
        return -1;

    size_t offset = 0;

    for (size_t i = 0; i < m->msg_iovlen && offset < total; ++i) {
        const struct iovec* iov = &m->msg_iov[i];

        memcpy((unsigned char*) data + offset, iov->iov_base, iov->iov_len);

        offset += iov->iov_len;
    }

    struct __astia_socket_msghdr wire = {m->msg_control, (uint32_t) m->msg_controllen,
                                         (uint32_t) flags, 0, 0};

    if (has_destination)
        __astia_socket_msghdr_set_name(&wire, &destination);

    long rc = __astia_fio_sendmsg(f, data, total, &wire);

    free(data);

    if (rc < 0) {
        errno = (int) -rc;

        return -1;
    }

    return rc;
}

long recvmsg(int f, struct msghdr* m, int flags) {
    void* data = NULL;

    size_t total = 0;

    astia_sockaddr source;

    unsigned int source_capacity = 0;

    if (m == NULL) {
        errno = EFAULT;

        return -1;
    }

    if (m->msg_controllen != 0 && m->msg_control == NULL) {
        errno = EFAULT;

        return -1;
    }

    if (m->msg_controllen > UINT32_MAX) {
        errno = EINVAL;

        return -1;
    }

    if (msg_data(m, &data, &total) < 0)
        return -1;

    if (m->msg_name != NULL) {
        memset(&source, 0, sizeof source);

        source_capacity = m->msg_namelen;
    }

    struct __astia_socket_msghdr wire = {m->msg_control, (uint32_t) m->msg_controllen,
                                         (uint32_t) flags, 0, 0};

    if (m->msg_name != NULL)
        __astia_socket_msghdr_set_name(&wire, &source);

    long rc = __astia_fio_recvmsg(f, data, total, &wire);
    if (rc < 0) {
        free(data);

        errno = (int) -rc;

        return -1;
    }

    size_t moved = 0;
    size_t left  = (size_t) rc < total ? (size_t) rc : total;

    for (size_t i = 0; i < m->msg_iovlen && left != 0; ++i) {
        const size_t take = m->msg_iov[i].iov_len < left ? m->msg_iov[i].iov_len : left;

        memcpy(m->msg_iov[i].iov_base, (unsigned char*) data + moved, take);

        moved += take;
        left -= take;
    }

    free(data);

    m->msg_flags      = (int) wire.msg_flags;
    m->msg_controllen = wire.controllen;

    if (m->msg_name != NULL)
        m->msg_namelen = fill_address(&source, m->msg_name, source_capacity);

    return rc;
}
