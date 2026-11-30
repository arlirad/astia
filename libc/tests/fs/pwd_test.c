#include <sys/types.h>

#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum {
    PASSWD_BUFFER_CAPACITY = 1024,
    PASSWD_BOUNDARY_LENGTH = PASSWD_BUFFER_CAPACITY - 1
};

static int failures;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static const char* database_path;

const char* __astia_passwd_database_path(void) {
    return database_path;
}

static void use_database(const char* path) {
    endpwent();

    database_path = path;
}

static int create_fixture(char* path, const char* contents) {
    size_t length = strlen(contents);
    int    fd;

    strcpy(path, "/tmp/astia-passwd-XXXXXX");

    fd = mkstemp(path);
    if (fd < 0)
        return -1;

    if (length != 0 && write(fd, contents, length) != (long) length) {
        close(fd);
        unlink(path);

        return -1;
    }

    if (close(fd) != 0) {
        unlink(path);

        return -1;
    }

    return 0;
}

static int append_text(char* buffer, size_t capacity, size_t* used, const char* text) {
    size_t length = strlen(text);

    if (*used + length + 1 > capacity)
        return -1;

    memcpy(buffer + *used, text, length + 1);

    *used += length;

    return 0;
}

static int append_fill(char* buffer, size_t capacity, size_t* used, char byte,
                       size_t count) {
    if (*used + count + 1 > capacity)
        return -1;

    memset(buffer + *used, byte, count);

    *used += count;
    buffer[*used] = '\0';

    return 0;
}

static int append_entry(char* buffer, size_t capacity, size_t* used, const char* name,
                        unsigned int uid, size_t line_length, int newline) {
    char head[64];
    char entry[2048];
    char tail[128];

    size_t head_length;
    size_t tail_length;
    size_t padding = 0;

    int written;

    written = snprintf(head, sizeof head, "%s::%u:%u:", name, uid, uid);

    if (written < 0 || (size_t) written >= sizeof head)
        return -1;

    head_length = (size_t) written;

    written =
        snprintf(tail, sizeof tail, ":/home/%s:/bin/sh%s", name, newline ? "\n" : "");

    if (written < 0 || (size_t) written >= sizeof tail)
        return -1;

    tail_length = (size_t) written;

    if (line_length != 0) {
        if (line_length < head_length + tail_length)
            return -1;

        padding = line_length - head_length - tail_length;
    }

    if (head_length + padding + tail_length + 1 > sizeof entry)
        return -1;

    memcpy(entry, head, head_length);
    memset(entry + head_length, 'g', padding);
    memcpy(entry + head_length + padding, tail, tail_length + 1);

    return append_text(buffer, capacity, used, entry);
}

static const char fixture[] = "root::0:0:root:/root:/bin/sh\n"
                              "nobody::65534:65534:Nobody:/:/bin/false\n"
                              "empty::1000:1000:::\n"
                              "hash:x:1001:1001:Hash:/home/hash:/bin/sh\n"
                              "bad::nope:0:Bad:/home/bad:/bin/sh\n"
                              "short::5:5:Short:/home/short\n"
                              ":x:7:7:NoName:/:/bin/sh\n"
                              "trailing::1002:1002:Trail:/home/trail:/bin/sh:\n";

static void test_empty_password(void) {
    struct passwd* entry;

    entry = getpwnam("root");

    CHECK(entry != NULL);

    if (entry != NULL) {
        CHECK(strcmp(entry->pw_name, "root") == 0);
        CHECK(strcmp(entry->pw_passwd, "") == 0);
        CHECK(entry->pw_uid == 0);
        CHECK(entry->pw_gid == 0);
        CHECK(strcmp(entry->pw_gecos, "root") == 0);
        CHECK(strcmp(entry->pw_dir, "/root") == 0);
        CHECK(strcmp(entry->pw_shell, "/bin/sh") == 0);
    }

    entry = getpwnam("nobody");

    CHECK(entry != NULL);

    if (entry != NULL) {
        CHECK(strcmp(entry->pw_passwd, "") == 0);
        CHECK(entry->pw_uid == 65534);
        CHECK(entry->pw_gid == 65534);
        CHECK(strcmp(entry->pw_gecos, "Nobody") == 0);
        CHECK(strcmp(entry->pw_dir, "/") == 0);
        CHECK(strcmp(entry->pw_shell, "/bin/false") == 0);
    }
}

static void test_empty_optional_fields(void) {
    struct passwd* entry = getpwnam("empty");

    CHECK(entry != NULL);

    if (entry != NULL) {
        CHECK(entry->pw_uid == 1000);
        CHECK(entry->pw_gid == 1000);
        CHECK(strcmp(entry->pw_gecos, "") == 0);
        CHECK(strcmp(entry->pw_dir, "") == 0);
        CHECK(strcmp(entry->pw_shell, "") == 0);
    }

    entry = getpwnam("hash");

    CHECK(entry != NULL);

    if (entry != NULL)
        CHECK(strcmp(entry->pw_passwd, "x") == 0);
}

static void test_lookup_and_enumeration(void) {
    static const char* expected[] = {"root", "nobody", "empty", "hash"};

    struct passwd* entry;

    size_t index = 0;

    entry = getpwuid(65534);

    CHECK(entry != NULL);

    if (entry != NULL)
        CHECK(strcmp(entry->pw_name, "nobody") == 0);

    CHECK(getpwnam("bad") == NULL);
    CHECK(getpwnam("short") == NULL);
    CHECK(getpwnam("") == NULL);
    CHECK(getpwnam("trailing") == NULL);
    CHECK(getpwuid(7) == NULL);

    setpwent();

    while ((entry = getpwent()) != NULL) {
        CHECK(index < sizeof expected / sizeof expected[0]);

        if (index < sizeof expected / sizeof expected[0])
            CHECK(strcmp(entry->pw_name, expected[index]) == 0);

        ++index;
    }

    endpwent();
    CHECK(index == sizeof expected / sizeof expected[0]);
}

static void expect_uid(const char* name, unsigned int uid) {
    struct passwd* entry = getpwnam(name);

    CHECK(entry != NULL);

    if (entry != NULL)
        CHECK(entry->pw_uid == (uid_t) uid);
}

static void test_long_line_resynchronises(void) {
    char   contents[8192];
    char   path[64];
    size_t used = 0;

    contents[0] = '\0';

    CHECK(append_fill(contents, sizeof contents, &used, 'A', 1023) == 0);
    CHECK(append_entry(contents, sizeof contents, &used, "victim", 1003, 0, 1) == 0);
    CHECK(append_entry(contents, sizeof contents, &used, "after", 1004, 0, 1) == 0);
    CHECK(append_entry(contents, sizeof contents, &used, "edge", 1005,
                       PASSWD_BOUNDARY_LENGTH, 1) == 0);
    CHECK(append_entry(contents, sizeof contents, &used, "wide", 1006,
                       PASSWD_BUFFER_CAPACITY, 1) == 0);
    CHECK(append_fill(contents, sizeof contents, &used, 'B', 1023) == 0);
    CHECK(append_entry(contents, sizeof contents, &used, "ghost", 1007, 0, 0) == 0);

    if (create_fixture(path, contents) != 0) {
        CHECK(0);

        return;
    }

    use_database(path);

    CHECK(getpwnam("victim") == NULL);
    CHECK(getpwuid(1003) == NULL);
    CHECK(getpwnam("ghost") == NULL);
    CHECK(getpwuid(1007) == NULL);

    expect_uid("after", 1004);
    expect_uid("edge", 1005);
    expect_uid("wide", 1006);

    setpwent();

    CHECK(getpwent() != NULL);
    CHECK(getpwent() != NULL);
    CHECK(getpwent() != NULL);
    CHECK(getpwent() == NULL);

    endpwent();
    unlink(path);
}

static void test_unterminated_final_line(void) {
    char   contents[2048];
    char   path[64];
    size_t used = 0;

    contents[0] = '\0';

    CHECK(append_entry(contents, sizeof contents, &used, "tail", 1008, 0, 0) == 0);

    if (create_fixture(path, contents) != 0) {
        CHECK(0);

        return;
    }

    use_database(path);
    expect_uid("tail", 1008);
    unlink(path);

    used        = 0;
    contents[0] = '\0';

    CHECK(append_entry(contents, sizeof contents, &used, "last", 1009,
                       PASSWD_BOUNDARY_LENGTH, 0) == 0);

    if (create_fixture(path, contents) != 0) {
        CHECK(0);

        return;
    }

    use_database(path);
    expect_uid("last", 1009);
    unlink(path);
}

static void test_database_failures(void) {
    char missing[64];

    strcpy(missing, "/tmp/astia-passwd-missing-XXXXXX");

    int fd = mkstemp(missing);

    CHECK(fd >= 0);

    if (fd >= 0)
        close(fd);

    unlink(missing);
    use_database(missing);
    CHECK(getpwnam("root") == NULL);
    CHECK(getpwent() == NULL);
}

int main(void) {
    char path[64];

    if (create_fixture(path, fixture) != 0) {
        CHECK(0);

        return failures != 0;
    }

    use_database(path);
    test_empty_password();
    test_empty_optional_fields();
    test_lookup_and_enumeration();
    test_long_line_resynchronises();
    test_unterminated_final_line();
    test_database_failures();
    unlink(path);

    return failures != 0;
}
