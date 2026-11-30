#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTIA_RESOLV_MAX_SERVERS 4

/* DNS wire codec.  No sockets here, so the host tests can exercise the
 * encoder, the name decompressor and the answer parser directly. */
int __astia_dns_encode_name(const char* name, unsigned char* out, size_t capacity);
int __astia_dns_decode_name(const unsigned char* message, size_t length, size_t offset,
                            char* out, size_t capacity, size_t* next);
int __astia_dns_build_query(const char* name, uint16_t type, uint16_t dns_class,
                            uint16_t id, unsigned char* out, size_t capacity,
                            size_t* length);
int __astia_dns_parse_a(const unsigned char* message, size_t length, uint16_t id,
                        unsigned char address[4]);

/* Parse the resolver configuration text: YAML `servers:` entries and legacy
 * `nameserver` lines.  With `fill_defaults`, an empty result becomes
 * 1.1.1.1 and 1.0.0.1.  Returns the server count. */
int __astia_resolv_parse(const char* text, uint32_t servers[ASTIA_RESOLV_MAX_SERVERS],
                         int fill_defaults);

/* Transport: resolve one IPv4 name.  Host builds link a stub. */
int __astia_resolve_ipv4(const char* name, unsigned char address[4]);

#ifdef __cplusplus
}
#endif
