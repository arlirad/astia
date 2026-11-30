#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/un.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

extern long syscall(long number, ...);

static int failures;

#define CHECK(condition)                                                            \
    do {                                                                            \
        if (!(condition)) {                                                         \
            fprintf(stderr, "socket check failed: %s:%d: %s\n", __FILE__, __LINE__, \
                    #condition);                                                    \
            ++failures;                                                             \
        }                                                                           \
    } while (0)

static void sendto_null_destination_connected(void) {
    int stream[2] = {-1, -1};
    int dgram[2]  = {-1, -1};

    static const char payload[] = "null-destination";
    char              received[sizeof payload];

    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, stream) == 0);
    CHECK(socketpair(AF_UNIX, SOCK_DGRAM, 0, dgram) == 0);

    if (stream[0] >= 0) {
        CHECK(sendto(stream[0], payload, sizeof payload, 0, NULL, 0) ==
              (long) sizeof payload);
        CHECK(recv(stream[1], received, sizeof received, 0) == (long) sizeof payload);
        CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);

        close(stream[0]);
        close(stream[1]);
    }

    if (dgram[0] >= 0) {
        CHECK(sendto(dgram[0], payload, sizeof payload, 0, NULL, 0) ==
              (long) sizeof payload);
        CHECK(recv(dgram[1], received, sizeof received, 0) == (long) sizeof payload);
        CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);

        close(dgram[0]);
        close(dgram[1]);
    }
}

static void sendto_null_destination_unconnected(void) {
    static const int types[] = {SOCK_STREAM, SOCK_DGRAM};

    for (int i = 0; i < 2; ++i) {
        int fd = socket(AF_UNIX, types[i], 0);
        if (fd < 0) {
            CHECK(0);

            continue;
        }

        errno = 0;

        CHECK(sendto(fd, "x", 1, 0, NULL, 0) == -1);
        CHECK(errno == ENOTCONN);

        close(fd);
    }
}

static int bind_loopback_ephemeral(int fd, struct sockaddr_in* address) {
    struct sockaddr_in local;
    socklen_t          length = sizeof *address;

    __builtin_memset(&local, 0, sizeof local);

    local.sin_family      = AF_INET;
    local.sin_port        = 0;
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(fd, (struct sockaddr*) &local, sizeof local) != 0)
        return -1;

    __builtin_memset(address, 0, sizeof *address);

    return syscall(SYS_getsockname, fd, address, &length) == 0 ? 0 : -1;
}

static int make_udp_pair(int fds[2], struct sockaddr_in addresses[2]) {
    fds[0] = -1;
    fds[1] = -1;

    fds[0] = socket(AF_INET, SOCK_DGRAM, 0);

    if (fds[0] < 0)
        return -1;

    fds[1] = socket(AF_INET, SOCK_DGRAM, 0);

    if (fds[1] < 0 || bind_loopback_ephemeral(fds[0], &addresses[0]) != 0 ||
        bind_loopback_ephemeral(fds[1], &addresses[1]) != 0) {
        close(fds[0]);
        close(fds[1]);

        return -1;
    }

    return 0;
}

static void recvmsg_reports_udp_source_unconnected(void) {
    int fds[2];

    struct sockaddr_in addresses[2];
    struct sockaddr_in from;
    struct sockaddr_in from_recvfrom;

    static const char payload[] = "udp-unconnected";

    char received[sizeof payload];

    struct iovec  iov      = {received, sizeof received};
    struct msghdr incoming = {0};

    socklen_t from_recvfrom_length;

    if (make_udp_pair(fds, addresses) != 0) {
        CHECK(0);

        return;
    }

    incoming.msg_name    = &from;
    incoming.msg_namelen = sizeof from;
    incoming.msg_iov     = &iov;
    incoming.msg_iovlen  = 1;

    CHECK(sendto(fds[1], payload, sizeof payload, 0, (struct sockaddr*) &addresses[0],
                 sizeof addresses[0]) == (long) sizeof payload);
    CHECK(recvmsg(fds[0], &incoming, 0) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(incoming.msg_namelen == sizeof from);
    CHECK(from.sin_family == AF_INET);
    CHECK(from.sin_port == addresses[1].sin_port);
    CHECK(from.sin_addr.s_addr == addresses[1].sin_addr.s_addr);

    from_recvfrom_length = sizeof from_recvfrom;

    CHECK(sendto(fds[1], payload, sizeof payload, 0, (struct sockaddr*) &addresses[0],
                 sizeof addresses[0]) == (long) sizeof payload);
    CHECK(recvfrom(fds[0], received, sizeof received, 0,
                   (struct sockaddr*) &from_recvfrom,
                   &from_recvfrom_length) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(from_recvfrom_length == sizeof from_recvfrom);
    CHECK(from_recvfrom.sin_family == AF_INET);
    CHECK(from_recvfrom.sin_port == addresses[1].sin_port);
    CHECK(from_recvfrom.sin_addr.s_addr == addresses[1].sin_addr.s_addr);

    close(fds[0]);
    close(fds[1]);
}

static void recvmsg_reports_udp_source_connected(void) {
    int fds[2];

    struct sockaddr_in addresses[2];
    struct sockaddr_in from;

    static const char payload[] = "udp-connected";

    char received[sizeof payload];

    struct iovec  iov      = {received, sizeof received};
    struct msghdr incoming = {0};

    if (make_udp_pair(fds, addresses) != 0) {
        CHECK(0);

        return;
    }

    CHECK(connect(fds[0], (struct sockaddr*) &addresses[1], sizeof addresses[1]) == 0);
    CHECK(connect(fds[1], (struct sockaddr*) &addresses[0], sizeof addresses[0]) == 0);

    incoming.msg_name    = &from;
    incoming.msg_namelen = sizeof from;
    incoming.msg_iov     = &iov;
    incoming.msg_iovlen  = 1;

    CHECK(send(fds[1], payload, sizeof payload, 0) == (long) sizeof payload);
    CHECK(recvmsg(fds[0], &incoming, 0) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(incoming.msg_namelen == sizeof from);
    CHECK(from.sin_family == AF_INET);
    CHECK(from.sin_port == addresses[1].sin_port);
    CHECK(from.sin_addr.s_addr == addresses[1].sin_addr.s_addr);

    close(fds[0]);
    close(fds[1]);
}

static void recvmsg_truncates_udp_source_silently(void) {
    int fds[2];

    struct sockaddr_in addresses[2];

    static const char payload[] = "udp-truncated-source";

    char received[sizeof payload];

    struct {
        struct sockaddr_in address;
        unsigned char      canary[16];
    } truncated;

    struct iovec  iov      = {received, sizeof received};
    struct msghdr incoming = {0};

    if (make_udp_pair(fds, addresses) != 0) {
        CHECK(0);

        return;
    }

    __builtin_memset(&truncated, 0xaa, sizeof truncated);

    incoming.msg_name    = &truncated.address;
    incoming.msg_namelen = 8;
    incoming.msg_iov     = &iov;
    incoming.msg_iovlen  = 1;

    CHECK(sendto(fds[1], payload, sizeof payload, 0, (struct sockaddr*) &addresses[0],
                 sizeof addresses[0]) == (long) sizeof payload);
    CHECK(recvmsg(fds[0], &incoming, 0) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(incoming.msg_namelen == sizeof(struct sockaddr_in));
    CHECK(truncated.address.sin_family == AF_INET);

    for (unsigned long i = 0; i < sizeof truncated.address.sin_zero; ++i) {
        CHECK(truncated.address.sin_zero[i] == 0xaa);
    }

    for (unsigned long i = 0; i < sizeof truncated.canary; ++i) {
        CHECK(truncated.canary[i] == 0xaa);
    }

    close(fds[0]);
    close(fds[1]);
}

static void recvmsg_without_name_still_receives(void) {
    int fds[2];

    struct sockaddr_in addresses[2];

    static const char payload[] = "udp-no-name";

    char received[sizeof payload];

    struct iovec  iov      = {received, sizeof received};
    struct msghdr incoming = {0};

    if (make_udp_pair(fds, addresses) != 0) {
        CHECK(0);

        return;
    }

    incoming.msg_iov    = &iov;
    incoming.msg_iovlen = 1;

    CHECK(sendto(fds[1], payload, sizeof payload, 0, (struct sockaddr*) &addresses[0],
                 sizeof addresses[0]) == (long) sizeof payload);
    CHECK(recvmsg(fds[0], &incoming, 0) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);

    close(fds[0]);
    close(fds[1]);
}

static void recvmsg_unnamed_unix_peer_reports_zero(void) {
    int fds[2] = {-1, -1};

    static const char payload[] = "unix-unnamed";

    char received[sizeof payload];

    struct sockaddr_un from;
    struct iovec       iov      = {received, sizeof received};
    struct msghdr      incoming = {0};

    if (socketpair(AF_UNIX, SOCK_DGRAM, 0, fds) != 0) {
        CHECK(0);

        return;
    }

    __builtin_memset(&from, 0xaa, sizeof from);

    incoming.msg_name    = &from;
    incoming.msg_namelen = sizeof from;
    incoming.msg_iov     = &iov;
    incoming.msg_iovlen  = 1;

    CHECK(send(fds[0], payload, sizeof payload, 0) == (long) sizeof payload);
    CHECK(recvmsg(fds[1], &incoming, 0) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(incoming.msg_namelen == 0);

    close(fds[0]);
    close(fds[1]);
}

static void recvfrom_stream_pair(void) {
    int fds[2] = {-1, -1};

    static const char payload[] = "stream-recvfrom";

    char received[sizeof payload];

    struct sockaddr_un from;
    socklen_t          from_length = sizeof from;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        CHECK(0);

        return;
    }

    __builtin_memset(&from, 0xaa, sizeof from);

    CHECK(send(fds[0], payload, sizeof payload, 0) == (long) sizeof payload);
    CHECK(recvfrom(fds[1], received, sizeof received, 0, (struct sockaddr*) &from,
                   &from_length) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(from_length == 0);

    for (unsigned long i = 0; i < sizeof from; ++i) {
        CHECK(((const unsigned char*) &from)[i] == 0xaa);
    }

    close(fds[0]);
    close(fds[1]);
}

static void recvfrom_stream_null_address(void) {
    int fds[2] = {-1, -1};

    static const char payload[] = "stream-null-address";

    char received[sizeof payload];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        CHECK(0);

        return;
    }

    CHECK(send(fds[0], payload, sizeof payload, 0) == (long) sizeof payload);
    CHECK(recvfrom(fds[1], received, sizeof received, 0, NULL, NULL) ==
          (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);

    close(fds[0]);
    close(fds[1]);
}

static void recvfrom_stream_honours_flags(void) {
    int fds[2] = {-1, -1};

    static const char payload[] = "stream-flags";

    char received[sizeof payload];

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        CHECK(0);

        return;
    }

    CHECK(send(fds[0], payload, sizeof payload, 0) == (long) sizeof payload);

    CHECK(recvfrom(fds[1], received, sizeof received, MSG_PEEK, NULL, NULL) ==
          (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(recvfrom(fds[1], received, sizeof received, 0, NULL, NULL) ==
          (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);

    errno = 0;

    CHECK(recvfrom(fds[1], received, sizeof received, MSG_DONTWAIT, NULL, NULL) == -1);
    CHECK(errno == EAGAIN || errno == EWOULDBLOCK);

    close(fds[0]);
    close(fds[1]);
}

static void recvfrom_matches_recvmsg_datagram_source(void) {
    int fds[2];

    struct sockaddr_in addresses[2];
    struct sockaddr_in from_recvfrom;
    struct sockaddr_in from_recvmsg;

    static const char payload[] = "udp-source-parity";

    char received[sizeof payload];

    struct iovec  iov      = {received, sizeof received};
    struct msghdr incoming = {0};

    socklen_t from_recvfrom_length;

    if (make_udp_pair(fds, addresses) != 0) {
        CHECK(0);

        return;
    }

    from_recvfrom_length = sizeof from_recvfrom;

    CHECK(sendto(fds[1], payload, sizeof payload, 0, (struct sockaddr*) &addresses[0],
                 sizeof addresses[0]) == (long) sizeof payload);
    CHECK(recvfrom(fds[0], received, sizeof received, 0,
                   (struct sockaddr*) &from_recvfrom,
                   &from_recvfrom_length) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(from_recvfrom_length == sizeof from_recvfrom);

    incoming.msg_name    = &from_recvmsg;
    incoming.msg_namelen = sizeof from_recvmsg;
    incoming.msg_iov     = &iov;
    incoming.msg_iovlen  = 1;

    CHECK(sendto(fds[1], payload, sizeof payload, 0, (struct sockaddr*) &addresses[0],
                 sizeof addresses[0]) == (long) sizeof payload);
    CHECK(recvmsg(fds[0], &incoming, 0) == (long) sizeof payload);
    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
    CHECK(incoming.msg_namelen == from_recvfrom_length);
    CHECK(from_recvmsg.sin_family == from_recvfrom.sin_family);
    CHECK(from_recvmsg.sin_port == from_recvfrom.sin_port);
    CHECK(from_recvmsg.sin_addr.s_addr == from_recvfrom.sin_addr.s_addr);

    close(fds[0]);
    close(fds[1]);
}

static void setsockopt_validates_descriptor(void) {
    int value = 1;
    int fd    = socket(AF_INET, SOCK_DGRAM, 0);

    CHECK(fd >= 0);

    if (fd < 0)
        return;

    close(fd);

    errno = 0;

    CHECK(setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &value, sizeof value) == -1);
    CHECK(errno == EBADF);

    errno = 0;

    CHECK(setsockopt(-1, SOL_SOCKET, SO_REUSEADDR, &value, sizeof value) == -1);
    CHECK(errno == EBADF);

    fd = open("/dev/null", O_RDONLY);
    if (fd >= 0) {
        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &value, sizeof value) == -1);
        CHECK(errno == ENOTSOCK);

        close(fd);
    }
}

static void setsockopt_rejects_wrong_sizes(void) {
    struct linger  linger  = {1, 0};
    struct timeval timeout = {1, 0};

    int value  = 1;
    int fd     = socket(AF_INET, SOCK_DGRAM, 0);
    int stream = socket(AF_INET, SOCK_STREAM, 0);

    CHECK(fd >= 0);
    CHECK(stream >= 0);

    if (fd >= 0) {
        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &linger, sizeof linger) == -1);
        CHECK(errno == EINVAL);

        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_LINGER, &value, sizeof value) == -1);
        CHECK(errno == EINVAL);

        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &value, sizeof value) == -1);
        CHECK(errno == EINVAL);

        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &value, sizeof value) == -1);
        CHECK(errno == EINVAL);

        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &value, 0) == -1);
        CHECK(errno == EINVAL);

        errno = 0;

        CHECK(setsockopt(fd, SOL_SOCKET, SO_SNDBUF, NULL, sizeof value) == -1);
        CHECK(errno == EFAULT);

        CHECK(setsockopt(fd, SOL_SOCKET, SO_LINGER, &linger, sizeof linger) == 0);
        CHECK(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) == 0);
        CHECK(setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout) == 0);

        close(fd);
    }

    if (stream >= 0) {
        errno = 0;

        CHECK(setsockopt(stream, IPPROTO_TCP, TCP_NODELAY, &value, 1) == -1);
        CHECK(errno == EINVAL);

        close(stream);
    }
}

static void setsockopt_int_options_round_trip(void) {
    int value  = 0;
    int one    = 1;
    int buffer = 65536;
    int fd     = socket(AF_INET, SOCK_DGRAM, 0);

    socklen_t length;

    CHECK(fd >= 0);

    if (fd < 0)
        return;

    CHECK(setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == 1);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof one) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == 1);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_BROADCAST, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == 1);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == 1);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &buffer, sizeof buffer) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value >= buffer);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_SNDBUF, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value >= buffer);

    close(fd);
}

static void setsockopt_structured_options_round_trip(void) {
    struct linger  linger;
    struct timeval timeout;
    struct linger  set_linger  = {1, 4};
    struct timeval set_timeout = {2, 0};

    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    socklen_t length;

    CHECK(fd >= 0);

    if (fd < 0)
        return;

    __builtin_memset(&linger, 0, sizeof linger);
    __builtin_memset(&timeout, 0, sizeof timeout);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_LINGER, &set_linger, sizeof set_linger) == 0);

    length = sizeof linger;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_LINGER, &linger, &length) == 0);
    CHECK(length == sizeof linger);
    CHECK(linger.l_onoff == 1);
    CHECK(linger.l_linger == 4);

    CHECK(setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &set_timeout, sizeof set_timeout) == 0);

    length = sizeof timeout;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, &length) == 0);
    CHECK(length == sizeof timeout);
    CHECK(timeout.tv_sec == set_timeout.tv_sec);
    CHECK(timeout.tv_usec == set_timeout.tv_usec);

    set_timeout.tv_sec  = 1;
    set_timeout.tv_usec = 0;

    CHECK(setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &set_timeout, sizeof set_timeout) == 0);

    length = sizeof timeout;

    CHECK(getsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, &length) == 0);
    CHECK(length == sizeof timeout);
    CHECK(timeout.tv_sec == set_timeout.tv_sec);
    CHECK(timeout.tv_usec == set_timeout.tv_usec);

    close(fd);
}

static void setsockopt_tcp_options_round_trip(void) {
    int fd    = socket(AF_INET, SOCK_STREAM, 0);
    int one   = 1;
    int idle  = 60;
    int inter = 30;
    int count = 5;
    int value = 0;

    socklen_t length;

    CHECK(fd >= 0);

    if (fd < 0)
        return;

    CHECK(setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == 1);

    CHECK(setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == idle);

    CHECK(setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &inter, sizeof inter) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == inter);

    CHECK(setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof count) == 0);

    length = sizeof value;

    CHECK(getsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &value, &length) == 0);
    CHECK(length == sizeof value);
    CHECK(value == count);

    close(fd);
}

static void setsockopt_reuseaddr_allows_rebind(void) {
    int first  = socket(AF_INET, SOCK_DGRAM, 0);
    int second = socket(AF_INET, SOCK_DGRAM, 0);
    int third  = socket(AF_INET, SOCK_DGRAM, 0);
    int one    = 1;

    struct sockaddr_in address;

    CHECK(first >= 0);
    CHECK(second >= 0);
    CHECK(third >= 0);

    if (first < 0 || second < 0 || third < 0)
        goto out;

    CHECK(setsockopt(first, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) == 0);
    CHECK(setsockopt(second, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) == 0);

    if (bind_loopback_ephemeral(first, &address) != 0) {
        CHECK(0);

        goto out;
    }

    CHECK(bind(second, (struct sockaddr*) &address, sizeof address) == 0);

    errno = 0;

    CHECK(bind(third, (struct sockaddr*) &address, sizeof address) == -1);
    CHECK(errno == EADDRINUSE);

out:

    if (first >= 0)
        close(first);

    if (second >= 0)
        close(second);

    if (third >= 0)
        close(third);
}

static void setsockopt_unsupported_option(void) {
    int value = 1;
    int fd    = socket(AF_INET, SOCK_DGRAM, 0);

    CHECK(fd >= 0);

    if (fd < 0)
        return;

    errno = 0;

    CHECK(setsockopt(fd, SOL_SOCKET, 0x7fff, &value, sizeof value) == -1);
    CHECK(errno == ENOPROTOOPT);

    close(fd);
}

int main(void) {
    int fds[2] = {-1, -1};
    int value  = 0;

    socklen_t length;

    int regular;

    setsockopt_validates_descriptor();
    setsockopt_rejects_wrong_sizes();
    setsockopt_int_options_round_trip();
    setsockopt_structured_options_round_trip();
    setsockopt_tcp_options_round_trip();
    setsockopt_reuseaddr_allows_rebind();
    setsockopt_unsupported_option();

    sendto_null_destination_connected();
    sendto_null_destination_unconnected();
    recvfrom_stream_pair();
    recvfrom_stream_null_address();
    recvfrom_stream_honours_flags();
    recvmsg_reports_udp_source_unconnected();
    recvmsg_reports_udp_source_connected();
    recvmsg_truncates_udp_source_silently();
    recvmsg_without_name_still_receives();
    recvmsg_unnamed_unix_peer_reports_zero();
    recvfrom_matches_recvmsg_datagram_source();

    CHECK(socketpair(AF_UNIX, SOCK_DGRAM, 0, fds) == 0);

    if (fds[0] >= 0) {
        length = sizeof value;

        CHECK(getsockopt(fds[0], SOL_SOCKET, SO_SNDBUF, &value, &length) == 0);
        CHECK(length == sizeof value);
        CHECK(value > 0);

        value  = 0;
        length = 1;

        CHECK(getsockopt(fds[0], SOL_SOCKET, SO_SNDBUF, &value, &length) == 0);
        CHECK(length == 1);

        {
            static const char first[]  = "first";
            static const char second[] = "second";
            char              received[sizeof second];

            CHECK(send(fds[0], first, sizeof first, 0) == (long) sizeof first);
            CHECK(send(fds[0], second, sizeof second, 0) == (long) sizeof second);
            CHECK(recv(fds[1], received, sizeof received, 0) == (long) sizeof first);
            CHECK(__builtin_memcmp(received, first, sizeof first) == 0);
            CHECK(recv(fds[1], received, sizeof received, 0) == (long) sizeof second);
            CHECK(__builtin_memcmp(received, second, sizeof second) == 0);
        }

        length = sizeof value;
        errno  = 0;

        CHECK(getsockopt(fds[0], SOL_SOCKET, 0x7fff, &value, &length) == -1);
        CHECK(errno == ENOPROTOOPT);
    }

    {
        int rf[2] = {-1, -1};

        CHECK(socketpair(AF_UNIX, SOCK_DGRAM, 0, rf) == 0);

        if (rf[0] >= 0) {
            struct sockaddr_un bound;

            char peer_path[64];
            int  written;

            __builtin_memset(&bound, 0, sizeof bound);

            written = snprintf(peer_path, sizeof peer_path, "/tmp/astia-rf-%012lx.sock",
                               (unsigned long) (uintptr_t) &bound);

            CHECK(written > 0 && written < (int) sizeof peer_path);

            if (written > 0 && written < (int) sizeof peer_path) {
                bound.sun_family = AF_UNIX;

                __builtin_memcpy(bound.sun_path, peer_path, (unsigned long) written + 1);

                unlink(peer_path);
                CHECK(bind(rf[0], (struct sockaddr*) &bound, sizeof bound) == 0);

                {
                    static const char payload[] = "full-address";
                    char              received[sizeof payload];

                    struct sockaddr_un from;
                    socklen_t          from_len = sizeof from;

                    __builtin_memset(&from, 0, sizeof from);

                    CHECK(send(rf[0], payload, sizeof payload, 0) ==
                          (long) sizeof payload);
                    CHECK(recvfrom(rf[1], received, sizeof received, 0,
                                   (struct sockaddr*) &from,
                                   &from_len) == (long) sizeof payload);
                    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
                    CHECK(from_len == (socklen_t) written + 3);
                    CHECK(from.sun_family == AF_UNIX);
                    CHECK(__builtin_memcmp(from.sun_path, peer_path,
                                           (unsigned long) written + 1) == 0);
                }

                {
                    static const char payload[] = "recvmsg-address";
                    char              received[sizeof payload];

                    struct sockaddr_un from;
                    struct iovec       iov      = {received, sizeof received};
                    struct msghdr      incoming = {0};

                    __builtin_memset(&from, 0, sizeof from);

                    incoming.msg_name    = &from;
                    incoming.msg_namelen = sizeof from;
                    incoming.msg_iov     = &iov;
                    incoming.msg_iovlen  = 1;

                    CHECK(send(rf[0], payload, sizeof payload, 0) ==
                          (long) sizeof payload);
                    CHECK(recvmsg(rf[1], &incoming, 0) == (long) sizeof payload);
                    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
                    CHECK(incoming.msg_namelen == (socklen_t) written + 3);
                    CHECK(from.sun_family == AF_UNIX);
                    CHECK(__builtin_memcmp(from.sun_path, peer_path,
                                           (unsigned long) written + 1) == 0);
                }

                {
                    static const char payload[] = "truncated";
                    char              received[sizeof payload];

                    struct {
                        struct sockaddr address;
                        unsigned char   canary[16];
                    } truncated;

                    socklen_t from_len = sizeof truncated.address;

                    __builtin_memset(&truncated, 0xaa, sizeof truncated);

                    CHECK(send(rf[0], payload, sizeof payload, 0) ==
                          (long) sizeof payload);
                    CHECK(recvfrom(rf[1], received, sizeof received, 0,
                                   &truncated.address,
                                   &from_len) == (long) sizeof payload);
                    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
                    CHECK(from_len == (socklen_t) written + 3);
                    CHECK(truncated.address.sa_family == AF_UNIX);
                    CHECK(__builtin_memcmp(truncated.address.sa_data, peer_path,
                                           sizeof truncated.address.sa_data) == 0);

                    for (unsigned long i = 0; i < sizeof truncated.canary; ++i) {
                        CHECK(truncated.canary[i] == 0xaa);
                    }
                }

                {
                    static const char payload[] = "not-consumed";
                    char              received[sizeof payload];

                    struct sockaddr_un from;
                    socklen_t          from_len = 1;

                    __builtin_memset(&from, 0, sizeof from);

                    CHECK(send(rf[0], payload, sizeof payload, 0) ==
                          (long) sizeof payload);

                    errno = 0;

                    CHECK(recvfrom(rf[1], received, sizeof received, 0,
                                   (struct sockaddr*) &from, &from_len) == -1);
                    CHECK(errno == EINVAL);
                    CHECK(from_len == 1);

                    from_len = sizeof from;

                    CHECK(recvfrom(rf[1], received, sizeof received, 0,
                                   (struct sockaddr*) &from,
                                   &from_len) == (long) sizeof payload);
                    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
                }

                {
                    static const char payload[] = "missing-length";
                    char              received[sizeof payload];

                    struct sockaddr_un from;

                    __builtin_memset(&from, 0, sizeof from);

                    CHECK(send(rf[0], payload, sizeof payload, 0) ==
                          (long) sizeof payload);

                    errno = 0;

                    CHECK(recvfrom(rf[1], received, sizeof received, 0,
                                   (struct sockaddr*) &from, NULL) == -1);
                    CHECK(errno == EFAULT);
                    CHECK(recvfrom(rf[1], received, sizeof received, 0, NULL, NULL) ==
                          (long) sizeof payload);
                    CHECK(__builtin_memcmp(received, payload, sizeof payload) == 0);
                }

                unlink(peer_path);
            }

            close(rf[0]);
            close(rf[1]);
        }
    }

    {
        int listener        = -1;
        int named_socket    = -1;
        int other_socket    = -1;
        int unnamed_socket  = -1;
        int rejected_socket = -1;
        int accepted;

        struct sockaddr_un server;
        struct sockaddr_un named;
        struct sockaddr_un other;
        struct sockaddr_un peer;

        char server_path[64];
        char named_path[64];
        char other_path[64];

        int server_written;
        int named_written;
        int other_written;

        socklen_t peer_length;

        unsigned int capacity;

        __builtin_memset(&server, 0, sizeof server);
        __builtin_memset(&named, 0, sizeof named);
        __builtin_memset(&other, 0, sizeof other);

        server_written =
            snprintf(server_path, sizeof server_path, "/tmp/astia-accept-%012lx.sock",
                     (unsigned long) (uintptr_t) &server);
        named_written =
            snprintf(named_path, sizeof named_path, "/tmp/astia-named-%012lx.sock",
                     (unsigned long) (uintptr_t) &named);
        other_written =
            snprintf(other_path, sizeof other_path, "/tmp/astia-other-%012lx.sock",
                     (unsigned long) (uintptr_t) &other);

        CHECK(server_written > 0 && server_written < (int) sizeof server_path);
        CHECK(named_written > 0 && named_written < (int) sizeof named_path);
        CHECK(other_written > 0 && other_written < (int) sizeof other_path);

        if (server_written > 0 && server_written < (int) sizeof server_path &&
            named_written > 0 && named_written < (int) sizeof named_path &&
            other_written > 0 && other_written < (int) sizeof other_path) {
            unlink(server_path);
            unlink(named_path);
            unlink(other_path);

            listener = socket(AF_UNIX, SOCK_STREAM, 0);

            CHECK(listener >= 0);

            if (listener >= 0) {
                server.sun_family = AF_UNIX;

                __builtin_memcpy(server.sun_path, server_path, server_written + 1);

                CHECK(bind(listener, (struct sockaddr*) &server, sizeof server) == 0);
                CHECK(listen(listener, 4) == 0);

                named_socket = socket(AF_UNIX, SOCK_STREAM, 0);

                CHECK(named_socket >= 0);

                if (named_socket >= 0) {
                    named.sun_family = AF_UNIX;

                    __builtin_memcpy(named.sun_path, named_path, named_written + 1);

                    CHECK(bind(named_socket, (struct sockaddr*) &named, sizeof named) ==
                          0);
                    CHECK(connect(named_socket, (struct sockaddr*) &server,
                                  sizeof server) == 0);

                    __builtin_memset(&peer, 0, sizeof peer);

                    peer_length = sizeof peer;
                    accepted = accept(listener, (struct sockaddr*) &peer, &peer_length);

                    CHECK(accepted >= 0);
                    CHECK(peer_length == (socklen_t) named_written + 3);
                    CHECK(peer.sun_family == AF_UNIX);
                    CHECK(__builtin_memcmp(peer.sun_path, named_path,
                                           named_written + 1) == 0);

                    if (accepted >= 0)
                        close(accepted);
                }

                other_socket = socket(AF_UNIX, SOCK_STREAM, 0);

                CHECK(other_socket >= 0);

                if (other_socket >= 0) {
                    other.sun_family = AF_UNIX;

                    __builtin_memcpy(other.sun_path, other_path, other_written + 1);

                    CHECK(bind(other_socket, (struct sockaddr*) &other, sizeof other) ==
                          0);
                    CHECK(connect(other_socket, (struct sockaddr*) &server,
                                  sizeof server) == 0);

                    __builtin_memset(&peer, 0xaa, sizeof peer);

                    capacity    = 8;
                    peer_length = capacity;
                    accepted = accept(listener, (struct sockaddr*) &peer, &peer_length);

                    CHECK(accepted >= 0);
                    CHECK(peer_length == (socklen_t) other_written + 3);
                    CHECK(peer.sun_family == AF_UNIX);
                    CHECK(__builtin_memcmp(peer.sun_path, other_path, 6) == 0);
                    CHECK(((unsigned char*) &peer)[8] == 0xaa);

                    if (accepted >= 0)
                        close(accepted);
                }

                unnamed_socket = socket(AF_UNIX, SOCK_STREAM, 0);

                CHECK(unnamed_socket >= 0);

                if (unnamed_socket >= 0) {
                    CHECK(connect(unnamed_socket, (struct sockaddr*) &server,
                                  sizeof server) == 0);

                    __builtin_memset(&peer, 0xaa, sizeof peer);

                    peer_length = sizeof peer;
                    accepted = accept(listener, (struct sockaddr*) &peer, &peer_length);

                    CHECK(accepted >= 0);
                    CHECK(peer_length == 2);
                    CHECK(peer.sun_family == AF_UNIX);

                    if (accepted >= 0)
                        close(accepted);
                }

                rejected_socket = socket(AF_UNIX, SOCK_STREAM, 0);

                CHECK(rejected_socket >= 0);

                if (rejected_socket >= 0) {
                    CHECK(connect(rejected_socket, (struct sockaddr*) &server,
                                  sizeof server) == 0);

                    peer_length = sizeof peer;
                    errno       = 0;

                    CHECK(accept(listener, (struct sockaddr*) &peer, NULL) == -1);
                    CHECK(errno == EFAULT);

                    accepted = accept(listener, NULL, NULL);

                    CHECK(accepted >= 0);

                    if (accepted >= 0)
                        close(accepted);
                }

                if (unnamed_socket >= 0)
                    close(unnamed_socket);

                if (other_socket >= 0)
                    close(other_socket);

                if (named_socket >= 0)
                    close(named_socket);

                if (rejected_socket >= 0)
                    close(rejected_socket);

                if (listener >= 0)
                    close(listener);
            }

            unlink(server_path);
            unlink(named_path);
            unlink(other_path);
        }
    }

    length = sizeof value;
    errno  = 0;

    CHECK(getsockopt(-1, SOL_SOCKET, SO_SNDBUF, &value, &length) == -1);
    CHECK(errno == EBADF);

    regular = open("/dev/null", O_RDONLY);
    if (regular >= 0) {
        length = sizeof value;
        errno  = 0;

        CHECK(getsockopt(regular, SOL_SOCKET, SO_SNDBUF, &value, &length) == -1);
        CHECK(errno == ENOTSOCK);
        close(regular);
    }

    if (fds[0] >= 0)
        close(fds[0]);

    if (fds[1] >= 0)
        close(fds[1]);

    return failures != 0;
}
