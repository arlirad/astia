#pragma once

#include <stdint.h>

struct __astia_socket_msghdr {
    void*    control;
    uint32_t controllen;
    uint32_t flags;
    uint32_t msg_flags;
    void*    name;
};

static inline void __astia_socket_msghdr_set_name(struct __astia_socket_msghdr* header,
                                                  const void*                   name) {
    header->name = (void*) name;
}

static inline const void*
__astia_socket_msghdr_name(const struct __astia_socket_msghdr* header) {
    return header->name;
}
