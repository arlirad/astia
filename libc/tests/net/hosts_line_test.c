#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

#define CHECK(condition)                                                           \
    do {                                                                           \
        if (!(condition)) {                                                        \
            fprintf(stderr, "hosts check failed: %s:%d: %s\n", __FILE__, __LINE__, \
                    #condition);                                                   \
            ++failures;                                                            \
        }                                                                          \
    } while (0)

static const char* hosts_path;

const char* __astia_hosts_database_path(void) {
    return hosts_path;
}

static int create_fixture(char* path, const char* contents) {
    size_t length = strlen(contents);
    int    fd;

    strcpy(path, "/tmp/astia-hosts-XXXXXX");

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

static void test_long_line_resynchronises(void) {
    char   contents[1024];
    char   path[64];
    size_t used = 0;

    struct hostent* entry;

    memcpy(contents, "192.0.2.1 ", 10);

    used = 10;

    memset(contents + used, 'a', 500);

    used += 500;

    memcpy(contents + used,
           " 203.0.113.9 victim.example\n"
           "198.51.100.7 ok.example\n",
           sizeof " 203.0.113.9 victim.example\n"
                  "198.51.100.7 ok.example\n");

    used += sizeof " 203.0.113.9 victim.example\n"
                   "198.51.100.7 ok.example\n" -
            1;

    if (used >= sizeof contents) {
        CHECK(0);

        return;
    }

    if (create_fixture(path, contents) != 0) {
        CHECK(0);

        return;
    }

    hosts_path = path;

    CHECK(gethostbyname("victim.example") == NULL);

    entry = gethostbyname("ok.example");

    CHECK(entry != NULL);

    if (entry != NULL && entry->h_addr_list[0] != NULL) {
        struct in_addr address;

        memcpy(&address, entry->h_addr_list[0], sizeof address);

        CHECK(address.s_addr == inet_addr("198.51.100.7"));
    }

    unlink(path);
}

int main(void) {
    test_long_line_resynchronises();

    if ((unsigned int) failures != 0) {
        printf("hosts_line_test: %d failure(s)\n", failures);

        return 1;
    }

    return 0;
}
