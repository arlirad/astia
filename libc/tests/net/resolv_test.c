#include "internal/resolv.h"
#include <arpa/inet.h>

#include <resolv.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                            \
    do {                                                                            \
        if (!(condition)) {                                                         \
            fprintf(stderr, "resolv check failed: %s:%d: %s\n", __FILE__, __LINE__, \
                    #condition);                                                    \
            ++failures;                                                             \
        }                                                                           \
    } while (0)

static void check_name_codec(void) {
    unsigned char encoded[64];

    const int length = __astia_dns_encode_name("example.com", encoded, sizeof encoded);

    CHECK(length == 13);
    CHECK(encoded[0] == 7);
    CHECK(memcmp(encoded + 1, "example", 7) == 0);
    CHECK(encoded[8] == 3);
    CHECK(memcmp(encoded + 9, "com", 3) == 0);
    CHECK(encoded[12] == 0);

    char   decoded[64];
    size_t next = 0;

    CHECK(__astia_dns_decode_name(encoded, (size_t) length, 0, decoded, sizeof decoded,
                                  &next) == 0);
    CHECK(strcmp(decoded, "example.com") == 0);
    CHECK(next == (size_t) length);
}

static void check_query(void) {
    unsigned char query[64];
    size_t        length = 0;

    CHECK(__astia_dns_build_query("example.com", 1, 1, 0x1234, query, sizeof query,
                                  &length) == 0);

    CHECK(length == 29);
    CHECK(query[0] == 0x12 && query[1] == 0x34);
    CHECK(query[2] == 0x01 && query[3] == 0x00);
    CHECK(query[4] == 0x00 && query[5] == 0x01);
    CHECK(query[length - 4] == 0x00 && query[length - 3] == 0x01);
    CHECK(query[length - 2] == 0x00 && query[length - 1] == 0x01);
}

static void check_answer(void) {
    unsigned char packet[] = {
        0x12,
        0x34,
        0x81,
        0x80,
        0x00,
        0x01,
        0x00,
        0x02,
        0x00,
        0x00,
        0x00,
        0x00,
        7,
        'e',
        'x',
        'a',
        'm',
        'p',
        'l',
        'e',
        3,
        'c',
        'o',
        'm',
        0,
        0x00,
        0x01,
        0x00,
        0x01,
        /* CNAME answer: pointer to the question name, type 5, class 1. */
        0xc0,
        0x0c,
        0x00,
        0x05,
        0x00,
        0x01,
        0x00,
        0x00,
        0x00,
        0x3c,
        0x00,
        0x05,
        'a',
        'l',
        'i',
        'a',
        's',
        /* A answer: pointer to the same name, type 1, class 1, 203.0.113.7. */
        0xc0,
        0x0c,
        0x00,
        0x01,
        0x00,
        0x01,
        0x00,
        0x00,
        0x00,
        0x3c,
        0x00,
        0x04,
        203,
        0,
        113,
        7,
    };

    unsigned char address[4] = {0};

    CHECK(__astia_dns_parse_a(packet, sizeof packet, 0x1234, address) == 0);
    CHECK(memcmp(address, "\xcb\x00\x71\x07", 4) == 0);

    char   name[64];
    size_t next = 0;

    CHECK(__astia_dns_decode_name(packet, sizeof packet, 12, name, sizeof name, &next) ==
          0);
    CHECK(strcmp(name, "example.com") == 0);
    CHECK(next == 25);

    char expanded[64];

    const int consumed =
        dn_expand(packet, packet + sizeof packet, packet + 12, expanded, sizeof expanded);

    CHECK(consumed == 13);
    CHECK(strcmp(expanded, "example.com") == 0);
}

static void check_config(void) {
    uint32_t servers[ASTIA_RESOLV_MAX_SERVERS] = {0};

    const char* yaml = "servers:\n"
                       "  - 1.1.1.1\n"
                       "  - 1.0.0.1\n";

    CHECK(__astia_resolv_parse(yaml, servers, 0) == 2);
    CHECK(memcmp(&servers[0], "\x01\x01\x01\x01", 4) == 0);
    CHECK(memcmp(&servers[1], "\x01\x00\x00\x01", 4) == 0);

    const char* conf = "nameserver 9.9.9.9\nnameserver 8.8.8.8\n";

    CHECK(__astia_resolv_parse(conf, servers, 0) == 2);
    CHECK(memcmp(&servers[0], "\x09\x09\x09\x09", 4) == 0);
    CHECK(memcmp(&servers[1], "\x08\x08\x08\x08", 4) == 0);

    CHECK(__astia_resolv_parse("", servers, 1) == 2);
    CHECK(memcmp(&servers[0], "\x01\x01\x01\x01", 4) == 0);
    CHECK(memcmp(&servers[1], "\x01\x00\x00\x01", 4) == 0);
    CHECK(__astia_resolv_parse("", servers, 0) == 0);
}

int main(void) {
    check_name_codec();
    check_query();
    check_answer();
    check_config();

    return failures != 0;
}
