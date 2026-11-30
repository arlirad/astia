#include "internal/account_fields.h"
#include "internal/database_line.h"

#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { PASSWD_FIELD_COUNT = 7, PASSWD_LINE_CAPACITY = 1024 };

enum { PASSWD_READER_EOF = -1, PASSWD_READER_ERROR = -2 };

static FILE*         passwd_file;
static char          passwd_line[PASSWD_LINE_CAPACITY];
static char          passwd_fields[PASSWD_FIELD_COUNT][256];
static struct passwd passwd_result;

__attribute__((weak, noinline)) const char* __astia_passwd_database_path(void) {
    return "/etc/passwd";
}

static int parse_passwd_fields(char* line, char* fields[PASSWD_FIELD_COUNT],
                               unsigned long values[2]) {
    char* end;

    size_t count;

    if (line[0] == '#' || line[0] == '\n' || line[0] == '\0')
        return -1;

    count = __astia_account_field_split(line, ':', fields, PASSWD_FIELD_COUNT);
    if (count != PASSWD_FIELD_COUNT)
        return -1;

    if (fields[0][0] == '\0' || fields[2][0] == '\0' || fields[3][0] == '\0')
        return -1;

    values[0] = strtoul(fields[2], &end, 10);

    if (*end != '\0')
        return -1;

    values[1] = strtoul(fields[3], &end, 10);

    if (*end != '\0')
        return -1;

    return 0;
}

static struct passwd* parse_passwd(char* line) {
    char* fields[PASSWD_FIELD_COUNT];

    unsigned long values[2];
    int           i;

    if (parse_passwd_fields(line, fields, values) != 0)
        return NULL;

    for (i = 0; i < PASSWD_FIELD_COUNT; ++i) {
        strncpy(passwd_fields[i], fields[i], sizeof passwd_fields[i] - 1);

        passwd_fields[i][sizeof passwd_fields[i] - 1] = '\0';
    }

    passwd_result.pw_name   = passwd_fields[0];
    passwd_result.pw_passwd = passwd_fields[1];
    passwd_result.pw_uid    = (uid_t) values[0];
    passwd_result.pw_gid    = (gid_t) values[1];
    passwd_result.pw_gecos  = passwd_fields[4];
    passwd_result.pw_dir    = passwd_fields[5];
    passwd_result.pw_shell  = passwd_fields[6];

    return &passwd_result;
}

struct passwd_reader {
    int    fd;
    size_t begin;
    size_t end;
    char   data[PASSWD_LINE_CAPACITY];
};

static int passwd_reader_open(struct passwd_reader* reader) {
    reader->fd    = open(__astia_passwd_database_path(), O_RDONLY);
    reader->begin = 0;
    reader->end   = 0;

    return reader->fd < 0 ? -1 : 0;
}

static int passwd_reader_byte(struct passwd_reader* reader) {
    if (reader->begin == reader->end) {
        long count = read(reader->fd, reader->data, sizeof reader->data);
        if (count < 0)
            return PASSWD_READER_ERROR;

        if (count == 0)
            return PASSWD_READER_EOF;

        reader->begin = 0;
        reader->end   = (size_t) count;
    }

    return (unsigned char) reader->data[reader->begin++];
}

static enum database_line_status passwd_reader_line(struct passwd_reader* reader,
                                                    char* line, size_t capacity) {
    size_t length = 0;
    int    byte;

    if (capacity < 2)
        return DATABASE_LINE_ERROR;

    for (;;) {
        byte = passwd_reader_byte(reader);
        if (byte == PASSWD_READER_ERROR)
            return DATABASE_LINE_ERROR;

        if (byte == PASSWD_READER_EOF) {
            line[length] = '\0';

            return length == 0 ? DATABASE_LINE_EOF : DATABASE_LINE_READY;
        }

        if (byte == '\n') {
            line[length] = '\0';

            return DATABASE_LINE_READY;
        }

        if (length + 1 < capacity) {
            line[length++] = (char) byte;

            continue;
        }

        line[length] = '\0';

        while (byte != PASSWD_READER_EOF && byte != PASSWD_READER_ERROR && byte != '\n') {
            byte = passwd_reader_byte(reader);
        }

        return byte == PASSWD_READER_ERROR ? DATABASE_LINE_ERROR
                                           : DATABASE_LINE_TRUNCATED;
    }
}

static int store_passwd(char* fields[PASSWD_FIELD_COUNT], const unsigned long values[2],
                        struct passwd* entry, char* buffer, size_t size) {
    char* stored[PASSWD_FIELD_COUNT];
    char* cursor = buffer;

    size_t needed = 0;

    for (int i = 0; i < PASSWD_FIELD_COUNT; ++i) {
        needed += strlen(fields[i]) + 1;
    }

    if (needed > size)
        return ERANGE;

    for (int i = 0; i < PASSWD_FIELD_COUNT; ++i) {
        size_t length = strlen(fields[i]) + 1;

        memcpy(cursor, fields[i], length);

        stored[i] = cursor;
        cursor += length;
    }

    entry->pw_name   = stored[0];
    entry->pw_passwd = stored[1];
    entry->pw_uid    = (uid_t) values[0];
    entry->pw_gid    = (gid_t) values[1];
    entry->pw_gecos  = stored[4];
    entry->pw_dir    = stored[5];
    entry->pw_shell  = stored[6];

    return 0;
}

static int passwd_lookup(int by_uid, uid_t uid, const char* name, struct passwd* entry,
                         char* buffer, size_t size, struct passwd** result) {
    struct passwd_reader reader;

    char line[PASSWD_LINE_CAPACITY];

    char* fields[PASSWD_FIELD_COUNT];

    unsigned long values[2];

    enum database_line_status line_status;

    int matched = 0;
    int status  = 0;

    if (entry == NULL || result == NULL || buffer == NULL)
        return EINVAL;

    *result = NULL;

    if (passwd_reader_open(&reader) != 0)
        return 0;

    for (;;) {
        line_status = passwd_reader_line(&reader, line, sizeof line);

        if (line_status == DATABASE_LINE_EOF || line_status == DATABASE_LINE_ERROR)
            break;

        if (line_status == DATABASE_LINE_TRUNCATED)
            continue;

        if (parse_passwd_fields(line, fields, values) != 0)
            continue;

        if (by_uid ? (uid_t) values[0] != uid : strcmp(fields[0], name) != 0)
            continue;

        matched = 1;
        status  = store_passwd(fields, values, entry, buffer, size);

        break;
    }

    close(reader.fd);

    if (status != 0)
        return status;

    if (matched)
        *result = entry;

    return 0;
}

int getpwnam_r(const char* name, struct passwd* pwd, char* buffer, size_t buflen,
               struct passwd** result) {
    if (name == NULL) {
        if (result != NULL)
            *result = NULL;

        return EINVAL;
    }

    return passwd_lookup(0, 0, name, pwd, buffer, buflen, result);
}

int getpwuid_r(uid_t uid, struct passwd* pwd, char* buffer, size_t buflen,
               struct passwd** result) {
    return passwd_lookup(1, uid, NULL, pwd, buffer, buflen, result);
}

void setpwent(void) {
    if (passwd_file == NULL)
        passwd_file = fopen(__astia_passwd_database_path(), "r");
    else
        rewind(passwd_file);
}

void endpwent(void) {
    if (passwd_file != NULL) {
        fclose(passwd_file);

        passwd_file = NULL;
    }
}

struct passwd* getpwent(void) {
    enum database_line_status line_status;
    struct passwd*            result;

    if (passwd_file == NULL)
        setpwent();

    while (passwd_file != NULL) {
        line_status =
            __astia_database_line_read(passwd_file, passwd_line, sizeof passwd_line);

        if (line_status == DATABASE_LINE_EOF || line_status == DATABASE_LINE_ERROR)
            break;

        if (line_status == DATABASE_LINE_TRUNCATED)
            continue;

        result = parse_passwd(passwd_line);
        if (result != NULL)
            return result;
    }

    /* Do not leave an exhausted database descriptor in the process.  Apart
     * from leaking a descriptor, an open native FILE is copied by fork and
     * can keep an unrelated child-side I/O object alive.  setpwent() will
     * reopen it on the next enumeration. */
    endpwent();

    return NULL;
}

struct passwd* getpwnam(const char* name) {
    struct passwd* result;

    if (name == NULL)
        return NULL;

    setpwent();

    while ((result = getpwent()) != NULL) {
        if (strcmp(result->pw_name, name) == 0) {
            endpwent();

            return result;
        }
    }

    endpwent();

    return NULL;
}

struct passwd* getpwuid(uid_t uid) {
    struct passwd* result;

    setpwent();

    while ((result = getpwent()) != NULL) {
        if (result->pw_uid == uid) {
            endpwent();

            return result;
        }
    }

    endpwent();

    return NULL;
}
