#include "internal/resolv.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <resolv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct __res_state _res;

/* Tests may override these to point at a temporary configuration. */
__attribute__((weak)) const char* __astia_resolv_config_path(void) {
    return "/etc/resolv.yaml";
}

__attribute__((weak)) const char* __astia_resolv_conf_path(void) {
    return "/etc/resolv.conf";
}

static uint32_t servers[ASTIA_RESOLV_MAX_SERVERS];
static size_t   server_count;
static int      initialized;

static uint16_t transaction_id(void) {
    uint16_t value = 0;

    if (getentropy(&value, sizeof value) == 0)
        return value;

    static uint16_t counter = 0x1234;

    return ++counter;
}

static int load_file(const char* path, char* text, size_t capacity) {
    FILE* file = fopen(path, "r");
    if (file == NULL)
        return 0;

    const size_t length = fread(text, 1, capacity - 1, file);

    fclose(file);

    text[length] = '\0';

    return 1;
}

static void load_config(void) {
    char        text[1024];

    const char* path = __astia_resolv_config_path();

    if (path != NULL && load_file(path, text, sizeof text)) {
        const int count = __astia_resolv_parse(text, servers, 0);
        if (count > 0) {
            server_count = (size_t) count;
            initialized  = 1;

            return;
        }
    }

    path = __astia_resolv_conf_path();

    if (path != NULL && load_file(path, text, sizeof text)) {
        const int count = __astia_resolv_parse(text, servers, 0);
        if (count > 0) {
            server_count = (size_t) count;
            initialized  = 1;

            return;
        }
    }

    server_count = (size_t) __astia_resolv_parse("", servers, 1);
    initialized  = 1;
}

int res_init(void) {
    load_config();

    _res.options |= RES_INIT;

    return 0;
}

static int exchange(const unsigned char* query, size_t query_length, uint16_t id,
                    unsigned char* response, size_t capacity, size_t* response_length) {
    (void) id;

    if (!initialized)
        load_config();

    for (int attempt = 0; attempt < 2; ++attempt) {
        for (size_t index = 0; index < server_count; ++index) {
            const int fd = socket(AF_INET, SOCK_DGRAM, 0);
            if (fd < 0)
                continue;

            struct sockaddr_in destination;

            memset(&destination, 0, sizeof destination);

            destination.sin_family = AF_INET;
            destination.sin_port   = htons(53);

            memcpy(&destination.sin_addr, &servers[index], 4);

            const ssize_t sent =
                sendto(fd, query, query_length, 0, (struct sockaddr*) &destination,
                       sizeof destination);

            if (sent == (ssize_t) query_length) {
                struct pollfd watch = {.fd = fd, .events = POLLIN, .revents = 0};

                if (poll(&watch, 1, 2000) > 0) {
                    struct sockaddr_in source;
                    socklen_t          source_length = sizeof source;

                    const ssize_t received =
                        recvfrom(fd, response, capacity, 0, (struct sockaddr*) &source,
                                 &source_length);

                    if (received > 0 &&
                        source.sin_addr.s_addr == destination.sin_addr.s_addr &&
                        source.sin_port == destination.sin_port) {
                        *response_length = (size_t) received;

                        close(fd);

                        return 0;
                    }
                }
            }

            close(fd);
        }
    }

    return -1;
}

int res_query(const char* name, int dns_class, int dns_type, unsigned char* answer,
              int answer_length) {
    if (name == NULL || answer == NULL || answer_length <= 0 || !initialized)
        load_config();

    unsigned char  query[512];
    size_t         query_length = 0;

    const uint16_t id           = transaction_id();

    if (__astia_dns_build_query(name, (uint16_t) dns_type, (uint16_t) dns_class, id,
                                query, sizeof query, &query_length) < 0) {
        h_errno = NO_RECOVERY;

        return -1;
    }

    size_t response_length = 0;

    if (exchange(query, query_length, id, answer, (size_t) answer_length,
                 &response_length) < 0) {
        h_errno = TRY_AGAIN;

        return -1;
    }

    return (int) response_length;
}

int __astia_resolve_ipv4(const char* name, unsigned char address[4]) {
    if (name == NULL || address == NULL)
        return -1;

    if (!initialized)
        load_config();

    unsigned char  query[512];
    size_t         query_length = 0;

    const uint16_t id           = transaction_id();

    if (__astia_dns_build_query(name, 1, 1, id, query, sizeof query, &query_length) < 0)
        return -1;

    unsigned char response[512];
    size_t        response_length = 0;

    if (exchange(query, query_length, id, response, sizeof response, &response_length) <
        0)
        return -1;

    return __astia_dns_parse_a(response, response_length, id, address);
}
