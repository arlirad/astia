/*
 * getlogin_r() is the reentrant login-name lookup: it must resolve the name
 * into the caller's buffer without touching process-global passwd state.  The
 * churn worker keeps the non-reentrant getpwnam() path busy in parallel, so
 * the old getpwuid()-based implementation would copy a name from another
 * account (and TSan would see the race on passwd_result).
 */
/* This test deliberately uses the host's pthread implementation as a
 * thread source.  The shipping libc now has its own <pthread.h>, so
 * skip that public header here and retain the host ABI for this test. */
#if defined(__GNUC__)
#include_next <pthread.h>
#else
#include <pthread.h>
#endif

#include <errno.h>
#include <pwd.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char* database_path;

const char* __astia_passwd_database_path(void) {
    return database_path;
}

static int failures;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

enum {
    login_thread_count = 2,
    thread_count       = 4,
    iterations         = 2000,
    login_buffer_size  = 64,
};

static const char login_name[] = "astia-login";

static _Atomic int start_flag;
static _Atomic int thread_failures;

static void fail(void) {
    atomic_fetch_add_explicit(&thread_failures, 1, memory_order_relaxed);
}

static void await_start(void) {
    while (!atomic_load_explicit(&start_flag, memory_order_acquire)) {
    }
}

static int buffer_untouched(const char* buffer, size_t size, unsigned char value) {
    for (size_t i = 0; i < size; ++i) {
        if ((unsigned char) buffer[i] != value)
            return 0;
    }

    return 1;
}

static int create_fixture(char* path, const char* contents) {
    size_t length = strlen(contents);
    int    fd;

    strcpy(path, "/tmp/astia-passwd-r-XXXXXX");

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

static void use_database(const char* path) {
    endpwent();

    database_path = path;
}

static unsigned int other_uid(unsigned int uid) {
    return uid == 0xffffffffu ? 1u : uid + 1u;
}

static uid_t absent_uid(unsigned int uid, unsigned int other) {
    unsigned int candidate = 12345;

    while (candidate == uid || candidate == other) {
        ++candidate;
    }

    return (uid_t) candidate;
}

static void* login_worker(void* argument) {
    (void) argument;

    await_start();

    for (int i = 0; i < iterations; ++i) {
        char buffer[login_buffer_size];

        memset(buffer, 0xA5, sizeof buffer);

        if (getlogin_r(buffer, sizeof buffer) != 0 || strcmp(buffer, login_name) != 0)
            fail();
    }

    return NULL;
}

static void* churn_worker(void* argument) {
    (void) argument;

    await_start();

    for (int i = 0; i < iterations; ++i) {
        struct passwd* entry = getpwnam("other");

        if (entry == NULL || strcmp(entry->pw_name, "other") != 0)
            fail();
    }

    return NULL;
}

static void* reentrant_worker(void* argument) {
    (void) argument;

    await_start();

    for (int i = 0; i < iterations; ++i) {
        struct passwd  entry;
        struct passwd* result = (struct passwd*) (uintptr_t) 1;

        char buffer[256];

        uid_t uid = (uid_t) geteuid();

        if (getpwuid_r(uid, &entry, buffer, sizeof buffer, &result) != 0 ||
            result != &entry || entry.pw_uid != uid ||
            strcmp(entry.pw_name, login_name) != 0)
            fail();
    }

    return NULL;
}

static void test_getlogin_r_contract(void) {
    char   buffer[login_buffer_size];
    size_t length = strlen(login_name);

    CHECK(getlogin_r(NULL, sizeof buffer) == EINVAL);
    CHECK(getlogin_r(buffer, 0) == EINVAL);

    memset(buffer, 0xA5, sizeof buffer);
    CHECK(getlogin_r(buffer, length) == ERANGE);
    CHECK(buffer_untouched(buffer, sizeof buffer, 0xA5));

    memset(buffer, 0x5A, sizeof buffer);
    CHECK(getlogin_r(buffer, length + 1) == 0);
    CHECK(strcmp(buffer, login_name) == 0);
    CHECK(buffer[length] == '\0');
}

static void test_getlogin(void) {
    char* name = getlogin();

    CHECK(name != NULL);

    if (name != NULL)
        CHECK(strcmp(name, login_name) == 0);
}

static void test_reentrant_lookup(unsigned int uid, unsigned int gid) {
    struct passwd  entry;
    struct passwd* result;

    char   buffer[256];
    size_t length = strlen(login_name);

    memset(&entry, 0, sizeof entry);

    result = (struct passwd*) (uintptr_t) 1;

    CHECK(getpwnam_r(login_name, &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == &entry);
    CHECK(entry.pw_uid == (uid_t) uid);
    CHECK(entry.pw_gid == (gid_t) gid);
    CHECK(strcmp(entry.pw_name, login_name) == 0);
    CHECK(strcmp(entry.pw_passwd, "") == 0);
    CHECK(strcmp(entry.pw_gecos, "Astia Login") == 0);
    CHECK(strcmp(entry.pw_dir, "/home/astia") == 0);
    CHECK(strcmp(entry.pw_shell, "/bin/sh") == 0);

    memset(buffer, 0xA5, sizeof buffer);

    result = (struct passwd*) (uintptr_t) 1;

    CHECK(getpwnam_r(login_name, &entry, buffer, length, &result) == ERANGE);
    CHECK(result == NULL);
    CHECK(buffer_untouched(buffer, sizeof buffer, 0xA5));

    memset(&entry, 0, sizeof entry);

    result = (struct passwd*) (uintptr_t) 1;

    CHECK(getpwuid_r((uid_t) uid, &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == &entry);
    CHECK(strcmp(entry.pw_name, login_name) == 0);

    result = (struct passwd*) (uintptr_t) 1;

    CHECK(getpwuid_r((uid_t) absent_uid(uid, other_uid(uid)), &entry, buffer,
                     sizeof buffer, &result) == 0);
    CHECK(result == NULL);

    result = (struct passwd*) (uintptr_t) 1;

    CHECK(getpwnam_r("absent", &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == NULL);

    CHECK(getpwnam_r(NULL, &entry, buffer, sizeof buffer, &result) == EINVAL);
}

static int spawn(pthread_t* thread, void* (*worker)(void*) ) {
    if (pthread_create(thread, NULL, worker, NULL) != 0) {
        CHECK(0);

        return 0;
    }

    return 1;
}

static void test_concurrency(void) {
    pthread_t threads[thread_count];

    int created = 0;

    atomic_store_explicit(&start_flag, 0, memory_order_relaxed);
    atomic_store_explicit(&thread_failures, 0, memory_order_relaxed);

    for (int i = 0; i < login_thread_count; ++i) {
        created += spawn(&threads[created], login_worker);
    }

    created += spawn(&threads[created], churn_worker);
    created += spawn(&threads[created], reentrant_worker);

    atomic_store_explicit(&start_flag, 1, memory_order_release);

    for (int i = 0; i < created; ++i) {
        pthread_join(threads[i], NULL);
    }

    CHECK(atomic_load_explicit(&thread_failures, memory_order_relaxed) == 0);
}

static void test_missing_login(void) {
    char path[64];
    char contents[160];
    char buffer[login_buffer_size];
    int  written;

    unsigned int uid   = (unsigned int) geteuid();
    unsigned int group = (unsigned int) getegid();

    written =
        snprintf(contents, sizeof contents, "other::%u:%u:Other:/home/other:/bin/false\n",
                 other_uid(uid), group);

    if (written <= 0 || (size_t) written >= sizeof contents) {
        CHECK(0);

        return;
    }

    if (create_fixture(path, contents) != 0) {
        CHECK(0);

        return;
    }

    use_database(path);

    errno = 0;

    CHECK(getlogin_r(buffer, sizeof buffer) == ENXIO);
    CHECK(getlogin() == NULL);
    CHECK(errno == ENXIO);

    unlink(path);
}

static void expect_reentrant_name(const char* name, unsigned int uid) {
    struct passwd  entry;
    struct passwd* result = NULL;

    char buffer[2048];

    CHECK(getpwnam_r(name, &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == &entry);

    if (result == &entry)
        CHECK(entry.pw_uid == (uid_t) uid);
}

static void test_long_lines(void) {
    static const char   head[]          = "edge::1902:1902:";
    static const char   tail[]          = ":/home/edge:/bin/sh\n";
    static const char   ghost[]         = "ghost::1903:1903:Ghost:/home/ghost:/bin/sh";
    static const size_t boundary_length = 1023;

    char   path[64];
    char   contents[4096];
    size_t used    = 0;
    size_t padding = boundary_length - (sizeof head - 1) - (sizeof tail - 1);

    struct passwd  entry;
    struct passwd* result = NULL;

    char buffer[256];

    memset(contents, 'A', 1023);

    used = 1023;

    memcpy(contents + used,
           "victim::1900:1900:Victim:/home/victim:/bin/sh\n"
           "after::1901:1901:After:/home/after:/bin/sh\n",
           sizeof("victim::1900:1900:Victim:/home/victim:/bin/sh\n"
                  "after::1901:1901:After:/home/after:/bin/sh\n"));

    used += sizeof("victim::1900:1900:Victim:/home/victim:/bin/sh\n"
                   "after::1901:1901:After:/home/after:/bin/sh\n") -
            1;

    memcpy(contents + used, head, sizeof head - 1);

    used += sizeof head - 1;

    memset(contents + used, 'g', padding);

    used += padding;

    memcpy(contents + used, tail, sizeof tail);

    used += sizeof tail - 1;

    memset(contents + used, 'B', 1023);

    used += 1023;

    memcpy(contents + used, ghost, sizeof ghost);

    used += sizeof ghost - 1;

    if (used >= sizeof contents) {
        CHECK(0);

        return;
    }

    if (create_fixture(path, contents) != 0) {
        CHECK(0);

        return;
    }

    use_database(path);

    CHECK(getpwnam_r("victim", &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == NULL);
    CHECK(getpwuid_r(1900, &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == NULL);
    CHECK(getpwnam_r("ghost", &entry, buffer, sizeof buffer, &result) == 0);
    CHECK(result == NULL);

    expect_reentrant_name("after", 1901);
    expect_reentrant_name("edge", 1902);

    unlink(path);
}

int main(void) {
    char path[64];
    char fixture[256];
    int  written;

    unsigned int uid   = (unsigned int) geteuid();
    unsigned int group = (unsigned int) getegid();

    written = snprintf(fixture, sizeof fixture,
                       "%s::%u:%u:Astia Login:/home/astia:/bin/sh\n"
                       "other::%u:%u:Other:/home/other:/bin/false\n",
                       login_name, uid, group, other_uid(uid), group);

    if (written <= 0 || (size_t) written >= sizeof fixture) {
        CHECK(0);

        return 1;
    }

    if (create_fixture(path, fixture) != 0) {
        CHECK(0);

        return 1;
    }

    use_database(path);

    test_getlogin_r_contract();
    test_getlogin();
    test_reentrant_lookup(uid, group);
    test_concurrency();
    test_missing_login();
    test_long_lines();

    unlink(path);

    if ((unsigned int) failures != 0) {
        printf("pwd_r_test: %d failure(s)\n", failures);

        return 1;
    }

    return 0;
}
