/*
 * Legacy <net/if.h> ioctls, emulated over the Astia netlink control socket.
 *
 * The kernel exposes exactly one network control plane (netlink).  Programs
 * that still call ioctl(fd, SIOCGIFADDR, ...) get the same behaviour here:
 * the request becomes GETLINK/GETADDR/SETLINK/SETADDR messages and the
 * 16-byte ifreq sockaddr is filled in locally.
 */

#include <astia/api/netlink.h>

#include "internal/net_ifreq.h"
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define IFREQ_SEQ 1u

static int nl_open(void) {
    const int fd = socket(AF_NETLINK, SOCK_DGRAM, 0);
    if (fd < 0)
        return -errno;

    return fd;
}

static int nl_send(int fd, uint16_t type, const void* body, uint32_t length) {
    uint8_t buffer[512];

    if (sizeof(astia_nlmsghdr) + length > sizeof buffer)
        return -EINVAL;

    astia_nlmsghdr header = {0};

    header.length = (uint32_t) (sizeof header + length);
    header.type   = type;
    header.seq    = IFREQ_SEQ;

    memcpy(buffer, &header, sizeof header);

    if (length != 0)
        memcpy(buffer + sizeof header, body, length);

    astia_sockaddr_nl destination = {0};

    destination.nl_family = AF_NETLINK;

    const ssize_t sent =
        sendto(fd, buffer, header.length, 0, (const struct sockaddr*) &destination,
               sizeof destination);

    if (sent < 0)
        return -errno;

    return (uint32_t) sent == header.length ? 0 : -EIO;
}

static int nl_receive(int fd, uint8_t* buffer, size_t capacity, astia_nlmsghdr* header) {
    const ssize_t received = recvfrom(fd, buffer, capacity, 0, NULL, NULL);
    if (received < 0)
        return -errno;

    if ((size_t) received < sizeof *header)
        return -EIO;

    memcpy(header, buffer, sizeof *header);

    if (header->length < sizeof *header || header->length > (uint32_t) received)
        return -EIO;

    return 0;
}

static int nl_error(const uint8_t* buffer, const astia_nlmsghdr* header) {
    astia_nlmsgerr error = {0};

    if (header->length - sizeof *header >= sizeof error)
        memcpy(&error, buffer + sizeof *header, sizeof error);

    return error.error != 0 ? error.error : -EIO;
}

static int nl_expect_ack(int fd) {
    uint8_t        buffer[256];
    astia_nlmsghdr header = {0};

    const int rc = nl_receive(fd, buffer, sizeof buffer, &header);
    if (rc < 0)
        return rc;

    if (header.type != ASTIA_NLMSG_ERROR ||
        header.length - sizeof header < sizeof(astia_nlmsgerr))
        return -EIO;

    astia_nlmsgerr error = {0};

    memcpy(&error, buffer + sizeof header, sizeof error);

    return error.error;
}

/* Dumps drain to DONE so the socket can carry the next request; the first
 * matching row is kept. */
static int dump_links(int fd, const char* name, astia_nl_link* out) {
    int rc = nl_send(fd, ASTIA_NL_GETLINK, NULL, 0);
    if (rc < 0)
        return rc;

    int found = 0;

    for (;;) {
        uint8_t        buffer[1024];
        astia_nlmsghdr header = {0};

        rc = nl_receive(fd, buffer, sizeof buffer, &header);
        if (rc < 0)
            return rc;

        if (header.type == ASTIA_NLMSG_DONE)
            return found ? 0 : -ENODEV;

        if (header.type == ASTIA_NLMSG_ERROR)
            return nl_error(buffer, &header);

        if (header.length < sizeof header + sizeof(astia_nl_link))
            continue;

        astia_nl_link row = {0};

        memcpy(&row, buffer + sizeof header, sizeof row);

        if (!found && strncmp(row.name, name, ASTIA_NL_IFNAME_MAX) == 0) {
            *out  = row;
            found = 1;
        }
    }
}

static int dump_address(int fd, uint32_t index, astia_nl_address* out) {
    int rc = nl_send(fd, ASTIA_NL_GETADDR, NULL, 0);
    if (rc < 0)
        return rc;

    int found = 0;

    for (;;) {
        uint8_t        buffer[1024];
        astia_nlmsghdr header = {0};

        rc = nl_receive(fd, buffer, sizeof buffer, &header);
        if (rc < 0)
            return rc;

        if (header.type == ASTIA_NLMSG_DONE)
            return found ? 0 : -ENOENT;

        if (header.type == ASTIA_NLMSG_ERROR)
            return nl_error(buffer, &header);

        if (header.length < sizeof header + sizeof(astia_nl_address))
            continue;

        astia_nl_address row = {0};

        memcpy(&row, buffer + sizeof header, sizeof row);

        if (!found && row.index == index && row.family == AF_INET) {
            *out  = row;
            found = 1;
        }
    }
}

static short wire_flags(uint32_t flags) {
    short value = 0;

    if ((flags & ASTIA_NL_LINK_UP) != 0)
        value |= IFF_RUNNING;

    if ((flags & ASTIA_NL_LINK_ADMIN_UP) != 0)
        value |= IFF_UP;

    return value;
}

static int ipv4_bytes(const struct sockaddr* address, uint8_t bytes[4]) {
    if (address->sa_family != AF_INET)
        return -EINVAL;

    const struct sockaddr_in* value = (const struct sockaddr_in*) address;

    memcpy(bytes, &value->sin_addr, 4);

    return 0;
}

static void write_ipv4(struct sockaddr* address, const uint8_t bytes[4]) {
    struct sockaddr_in* value = (struct sockaddr_in*) address;

    memset(value, 0, sizeof *value);

    value->sin_family = AF_INET;

    memcpy(&value->sin_addr, bytes, 4);
}

static int prefix_from_mask(const uint8_t bytes[4], uint8_t* prefix) {
    uint32_t bits = 0;

    int zero = 0;

    for (uint32_t octet = 0; octet < 4; ++octet) {
        for (uint32_t bit = 0; bit < 8; ++bit) {
            const int set = (bytes[octet] & (0x80u >> bit)) != 0;

            if (set && zero)
                return -EINVAL;

            if (set)
                ++bits;
            else
                zero = 1;
        }
    }

    *prefix = (uint8_t) bits;

    return 0;
}

static void mask_from_prefix(uint8_t prefix, uint8_t bytes[4]) {
    for (uint32_t octet = 0; octet < 4; ++octet) {
        const uint32_t remaining = prefix > octet * 8 ? prefix - octet * 8 : 0;
        const uint32_t bits      = remaining > 8 ? 8 : remaining;

        bytes[octet] = (uint8_t) (bits == 0 ? 0 : 0xffu << (8 - bits));
    }
}

static int get_request(unsigned long request, struct ifreq* value) {
    const int fd = nl_open();
    if (fd < 0)
        return fd;

    astia_nl_link link = {0};

    int rc = dump_links(fd, value->ifr_name, &link);

    if (rc == 0) {
        switch (request) {
        case SIOCGIFFLAGS:
            value->ifr_flags = wire_flags(link.flags);

            break;
        case SIOCGIFMTU:
            value->ifr_mtu = link.mtu;

            break;
        default: {
            astia_nl_address address = {0};

            rc = dump_address(fd, link.index, &address);
            if (rc < 0)
                break;

            if (request == SIOCGIFADDR) {
                write_ipv4(&value->ifr_addr, address.bytes);
            }
            else {
                uint8_t mask[4] = {0};

                mask_from_prefix(address.prefix, mask);
                write_ipv4(&value->ifr_netmask, mask);
            }

            break;
        }
        }
    }

    close(fd);

    return rc;
}

static int set_request(unsigned long request, struct ifreq* value) {
    const int fd = nl_open();
    if (fd < 0)
        return fd;

    astia_nl_link link = {0};

    int rc = dump_links(fd, value->ifr_name, &link);

    if (rc == 0) {
        switch (request) {
        case SIOCSIFFLAGS: {
            astia_nl_link change = {0};

            change.index  = link.index;
            change.change = ASTIA_NL_LINK_CHANGE_ADMIN;
            change.flags  = (value->ifr_flags & IFF_UP) != 0 ? ASTIA_NL_LINK_ADMIN_UP : 0;

            rc = nl_send(fd, ASTIA_NL_SETLINK, &change, sizeof change);
            if (rc == 0)
                rc = nl_expect_ack(fd);

            break;
        }
        case SIOCSIFMTU: {
            astia_nl_link change = {0};

            change.index  = link.index;
            change.change = ASTIA_NL_LINK_CHANGE_MTU;
            change.mtu    = (uint16_t) value->ifr_mtu;

            rc = nl_send(fd, ASTIA_NL_SETLINK, &change, sizeof change);
            if (rc == 0)
                rc = nl_expect_ack(fd);

            break;
        }
        case SIOCSIFADDR: {
            uint8_t bytes[4] = {0};

            rc = ipv4_bytes(&value->ifr_addr, bytes);
            if (rc < 0)
                break;

            astia_nl_address current = {0};

            uint8_t prefix = 32;

            if (dump_address(fd, link.index, &current) == 0)
                prefix = current.prefix;

            astia_nl_address address = {0};

            address.index  = link.index;
            address.family = AF_INET;
            address.prefix = prefix;
            address.length = 4;

            memcpy(address.bytes, bytes, 4);

            rc = nl_send(fd, ASTIA_NL_SETADDR, &address, sizeof address);
            if (rc == 0)
                rc = nl_expect_ack(fd);

            break;
        }
        case SIOCSIFNETMASK: {
            uint8_t mask[4] = {0};

            rc = ipv4_bytes(&value->ifr_netmask, mask);
            if (rc < 0)
                break;

            uint8_t prefix = 0;

            rc = prefix_from_mask(mask, &prefix);
            if (rc < 0)
                break;

            astia_nl_address address = {0};

            rc = dump_address(fd, link.index, &address);
            if (rc < 0)
                break;

            address.prefix         = prefix;
            address.gateway_length = 0;

            rc = nl_send(fd, ASTIA_NL_SETADDR, &address, sizeof address);
            if (rc == 0)
                rc = nl_expect_ack(fd);

            break;
        }
        default:
            rc = -ENOTTY;

            break;
        }
    }

    close(fd);

    return rc;
}

static int changes_interface(unsigned long request) {
    return request == SIOCSIFFLAGS || request == SIOCSIFADDR ||
           request == SIOCSIFNETMASK || request == SIOCSIFMTU;
}

int __astia_ifreq_supported(unsigned long request) {
    switch (request) {
    case SIOCGIFFLAGS:
    case SIOCSIFFLAGS:
    case SIOCGIFADDR:
    case SIOCSIFADDR:
    case SIOCGIFNETMASK:
    case SIOCSIFNETMASK:
    case SIOCGIFMTU:
    case SIOCSIFMTU:
        return 1;
    default:
        return 0;
    }
}

long __astia_ifreq_ioctl(int fd, unsigned long request, void* argument) {
    struct ifreq* value = argument;
    if (value == NULL)
        return -EFAULT;

    if (changes_interface(request) && geteuid() != 0)
        return -EPERM;

    switch (request) {
    case SIOCGIFFLAGS:
    case SIOCGIFADDR:
    case SIOCGIFNETMASK:
    case SIOCGIFMTU:
        return get_request(request, value);
    case SIOCSIFFLAGS:
    case SIOCSIFADDR:
    case SIOCSIFNETMASK:
    case SIOCSIFMTU:
        return set_request(request, value);
    default:
        return -ENOTTY;
    }
}
