#include "internal/resolv.h"
#include <arpa/inet.h>
#include <netinet/in.h>

#include <resolv.h>
#include <string.h>

static uint16_t read_be16(const unsigned char* value) {
    return (uint16_t) ((uint16_t) value[0] << 8 | value[1]);
}

static char* trim(char* text) {
    while (*text == ' ' || *text == '\t' || *text == '\r') {
        ++text;
    }

    char* end = text + strlen(text);

    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) {
        --end;
    }

    *end = '\0';

    return text;
}

static int parse_ipv4(const char* text, uint32_t* out) {
    struct in_addr address;

    if (inet_pton(AF_INET, text, &address) != 1)
        return 0;

    memcpy(out, &address.s_addr, 4);

    return 1;
}

int __astia_dns_encode_name(const char* name, unsigned char* out, size_t capacity) {
    if (name == NULL || out == NULL)
        return -1;

    if (name[0] == '\0' || strcmp(name, ".") == 0) {
        if (capacity < 1)
            return -1;

        out[0] = 0;

        return 1;
    }

    size_t written = 0;

    const char* label = name;

    while (*label != '\0') {
        const char*  dot  = strchr(label, '.');

        const size_t size = dot != NULL ? (size_t) (dot - label) : strlen(label);

        if (size == 0 || size > 63 || written + 1 + size + 1 > capacity)
            return -1;

        out[written++] = (unsigned char) size;

        memcpy(out + written, label, size);

        written += size;

        if (dot == NULL)
            break;

        label = dot + 1;

        if (*label == '\0')
            break;
    }

    if (written + 1 > capacity)
        return -1;

    out[written++] = 0;

    return (int) written;
}

int __astia_dns_decode_name(const unsigned char* message, size_t length, size_t offset,
                            char* out, size_t capacity, size_t* next) {
    if (message == NULL || out == NULL || capacity == 0 || offset >= length)
        return -1;

    size_t position    = offset;
    size_t written     = 0;
    size_t next_offset = offset;
    int    jumped      = 0;
    int    jumps       = 0;

    while (position < length) {
        const unsigned char label = message[position];

        if ((label & 0xc0) == 0xc0) {
            if (position + 1 >= length)
                return -1;

            const size_t pointer = ((size_t) (label & 0x3f) << 8) | message[position + 1];

            if (!jumped)
                next_offset = position + 2;

            jumped = 1;

            if (++jumps > 32 || pointer >= length)
                return -1;

            position = pointer;

            continue;
        }

        if ((label & 0xc0) != 0)
            return -1;

        if (label == 0) {
            if (!jumped)
                next_offset = position + 1;

            if (next != NULL)
                *next = next_offset;

            out[written] = '\0';

            return 0;
        }

        if (position + 1 + label > length)
            return -1;

        const size_t separator = written != 0 ? 1 : 0;

        if (written + separator + label + 1 > capacity)
            return -1;

        if (separator != 0)
            out[written++] = '.';

        memcpy(out + written, message + position + 1, label);

        written += label;
        position += 1 + label;
    }

    return -1;
}

int __astia_dns_build_query(const char* name, uint16_t type, uint16_t dns_class,
                            uint16_t id, unsigned char* out, size_t capacity,
                            size_t* length) {
    if (name == NULL || out == NULL || length == NULL || capacity < 12)
        return -1;

    memset(out, 0, 12);

    out[0] = (unsigned char) (id >> 8);
    out[1] = (unsigned char) id;
    out[2] = 0x01; /* recursion desired */
    out[3] = 0x00;
    out[4] = 0x00;
    out[5] = 0x01; /* one question */

    const int encoded = __astia_dns_encode_name(name, out + 12, capacity - 12);
    if (encoded < 0)
        return -1;

    size_t offset = 12 + (size_t) encoded;

    if (offset + 4 > capacity)
        return -1;

    out[offset++] = (unsigned char) (type >> 8);
    out[offset++] = (unsigned char) type;
    out[offset++] = (unsigned char) (dns_class >> 8);
    out[offset++] = (unsigned char) dns_class;

    *length = offset;

    return 0;
}

int __astia_dns_parse_a(const unsigned char* message, size_t length, uint16_t id,
                        unsigned char address[4]) {
    if (message == NULL || address == NULL || length < 12)
        return -1;

    if (read_be16(message) != id)
        return -1;

    const uint16_t flags = read_be16(message + 2);

    if ((flags & 0x8000) == 0 || (flags & 0x000f) != 0)
        return -1;

    const uint16_t questions = read_be16(message + 4);
    const uint16_t answers   = read_be16(message + 6);

    size_t offset = 12;

    for (uint16_t i = 0; i < questions; ++i) {
        char   name[256];
        size_t next = 0;

        if (__astia_dns_decode_name(message, length, offset, name, sizeof name, &next) <
            0)
            return -1;

        offset = next;

        if (offset + 4 > length)
            return -1;

        offset += 4;
    }

    for (uint16_t i = 0; i < answers; ++i) {
        char   name[256];
        size_t next = 0;

        if (__astia_dns_decode_name(message, length, offset, name, sizeof name, &next) <
            0)
            return -1;

        offset = next;

        if (offset + 10 > length)
            return -1;

        const uint16_t type        = read_be16(message + offset);
        const uint16_t klass       = read_be16(message + offset + 2);
        const uint16_t data_length = read_be16(message + offset + 8);

        offset += 10;

        if (offset + data_length > length)
            return -1;

        if (type == 1 && klass == 1 && data_length == 4) {
            memcpy(address, message + offset, 4);

            return 0;
        }

        offset += data_length;
    }

    return -1;
}

int dn_expand(const unsigned char* message, const unsigned char* message_end,
              const unsigned char* compressed, char* destination,
              int destination_length) {
    if (message == NULL || message_end == NULL || compressed == NULL ||
        compressed < message || compressed >= message_end || destination_length <= 0)
        return -1;

    size_t next = 0;

    if (__astia_dns_decode_name(message, (size_t) (message_end - message),
                                (size_t) (compressed - message), destination,
                                (size_t) destination_length, &next) < 0)
        return -1;

    return (int) (next - (size_t) (compressed - message));
}

int __astia_resolv_parse(const char* text, uint32_t servers[ASTIA_RESOLV_MAX_SERVERS],
                         int fill_defaults) {
    if (text == NULL || servers == NULL)
        return 0;

    int         count      = 0;
    int         in_servers = 0;

    const char* cursor     = text;

    while (*cursor != '\0') {
        const char* end    = strchr(cursor, '\n');

        size_t      length = end != NULL ? (size_t) (end - cursor) : strlen(cursor);

        if (length >= 255)
            length = 255;

        char line[256];

        memcpy(line, cursor, length);

        line[length] = '\0';

        cursor = end != NULL ? end + 1 : cursor + length;

        char* entry = trim(line);

        if (*entry == '\0' || *entry == '#')
            continue;

        if (strncmp(entry, "nameserver", 10) == 0 &&
            (entry[10] == ' ' || entry[10] == '\t')) {
            char* value = trim(entry + 10);

            if (count < ASTIA_RESOLV_MAX_SERVERS && parse_ipv4(value, &servers[count]))
                ++count;

            continue;
        }

        if (entry[0] != '-') {
            char* colon = strchr(entry, ':');
            if (colon != NULL) {
                *colon = '\0';

                char* key = trim(entry);

                in_servers =
                    strcmp(key, "servers") == 0 || strcmp(key, "nameservers") == 0;
            }

            continue;
        }

        if (!in_servers)
            continue;

        char*        value        = trim(entry + 1);

        const size_t value_length = strlen(value);

        if (value_length >= 2 &&
            ((value[0] == '"' && value[value_length - 1] == '"') ||
             (value[0] == '\'' && value[value_length - 1] == '\''))) {
            value[value_length - 1] = '\0';

            ++value;
        }

        if (count < ASTIA_RESOLV_MAX_SERVERS && parse_ipv4(value, &servers[count]))
            ++count;
    }

    if (count == 0 && fill_defaults) {
        static const unsigned char defaults[][4] = {{1, 1, 1, 1}, {1, 0, 0, 1}};

        for (size_t i = 0;
             i < sizeof defaults / sizeof defaults[0] && count < ASTIA_RESOLV_MAX_SERVERS;
             ++i) {
            memcpy(&servers[count], defaults[i], 4);

            ++count;
        }
    }

    return count;
}
