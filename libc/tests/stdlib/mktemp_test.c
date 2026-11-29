#include <sys/stat.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SUFFIX_LENGTH 6
#define ATTEMPTS 100

static int fails;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            fails++;                                               \
        }                                                          \
    } while (0)

static const char temp_alphabet[] = "0123456789abcdefghijklmnopqrstuvwxyz";

static void make_suffix(char* suffix, unsigned long value) {
    for (int i = SUFFIX_LENGTH - 1; i >= 0; --i) {
        suffix[i] = temp_alphabet[value % (sizeof temp_alphabet - 1)];
        value /= sizeof temp_alphabet - 1;
    }

    suffix[SUFFIX_LENGTH] = '\0';
}

static void make_name(char* out, size_t size, const char* prefix, unsigned long value) {
    char suffix[SUFFIX_LENGTH + 1];

    make_suffix(suffix, value);
    snprintf(out, size, "%s%s", prefix, suffix);
}

static int file_exists(const char* path) {
    struct stat status;

    return lstat(path, &status) == 0;
}

static int create_file(const char* path) {
    int fd = open(path, O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (fd < 0)
        return -1;

    return close(fd);
}

extern void __astia_test_lstat_fail(int error, int attempts);
extern void __astia_test_lstat_occupied(int attempts);
extern void __astia_test_lstat_clear(void);
extern int  __astia_test_lstat_remaining(void);

static void test_invalid_templates(void) {
    char short_name[] = "abc";
    char five[]       = "abcXXXXX";
    char middle[]     = "abcXXXXXXdef";

    errno = 0;

    CHECK(mktemp(NULL) == NULL);
    CHECK(errno == EINVAL);

    errno = 0;

    CHECK(mktemp(short_name) == NULL);
    CHECK(errno == EINVAL);

    errno = 0;

    CHECK(mktemp(five) == NULL);
    CHECK(errno == EINVAL);

    errno = 0;

    CHECK(mktemp(middle) == NULL);
    CHECK(errno == EINVAL);
}

static void test_success_and_no_reservation(void) {
    static const char prefix[] = "/tmp/astia-mktemp-success-";
    char              template_name[64];
    int               saved_errno;

    char* result;

    int fd;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);

    errno       = EDOM;
    result      = mktemp(template_name);
    saved_errno = errno;

    CHECK(result == template_name);
    CHECK(saved_errno == EDOM);
    CHECK(strlen(template_name) == sizeof prefix - 1 + SUFFIX_LENGTH);
    CHECK(memcmp(template_name, prefix, sizeof prefix - 1) == 0);

    for (int i = 0; i < SUFFIX_LENGTH; ++i) {
        CHECK(strchr(temp_alphabet, template_name[sizeof prefix - 1 + i]) != NULL);
    }

    CHECK(!file_exists(template_name));
    CHECK(errno == ENOENT);

    fd = open(template_name, O_CREAT | O_EXCL | O_WRONLY, 0600);

    CHECK(fd >= 0);

    if (fd >= 0) {
        CHECK(close(fd) == 0);
        CHECK(unlink(template_name) == 0);
    }
}

static void test_collision_skip(void) {
    static const char prefix[] = "/tmp/astia-mktemp-collision-";
    unsigned long     seed     = (unsigned long) getpid() ^ 2;
    char              template_name[64];
    char              occupied[64];
    char              expected[64];
    int               saved_errno;

    char* result;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);
    make_name(occupied, sizeof occupied, prefix, seed);
    make_name(expected, sizeof expected, prefix, seed + 1);
    CHECK(create_file(occupied) == 0);

    errno       = ERANGE;
    result      = mktemp(template_name);
    saved_errno = errno;

    CHECK(result == template_name);
    CHECK(saved_errno == ERANGE);
    CHECK(strcmp(template_name, expected) == 0);
    CHECK(file_exists(occupied));
    CHECK(!file_exists(expected));
    unlink(occupied);
}

static void test_exhaustion(void) {
    static const char prefix[]          = "/tmp/astia-mktemp-exhaust-";
    unsigned long     seed              = (unsigned long) getpid() ^ 3;
    char              template_name[64] = {0};
    char              original[64];
    char              candidate[64];

    char* result;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);
    memcpy(original, template_name, sizeof original);

    for (int i = 0; i < ATTEMPTS; ++i) {
        make_name(candidate, sizeof candidate, prefix, seed + (unsigned long) i);
        CHECK(create_file(candidate) == 0);
    }

    errno  = 0;
    result = mktemp(template_name);

    CHECK(result == NULL);
    CHECK(errno == EEXIST);
    CHECK(memcmp(template_name, original, sizeof template_name) == 0);

    for (int i = 0; i < ATTEMPTS; ++i) {
        make_name(candidate, sizeof candidate, prefix, seed + (unsigned long) i);
        unlink(candidate);
    }
}

static void test_minimum_template(void) {
    char template_name[] = "XXXXXX";
    int  saved_errno;

    char* result;

    errno       = ECHILD;
    result      = mktemp(template_name);
    saved_errno = errno;

    CHECK(result == template_name);
    CHECK(saved_errno == ECHILD);
    CHECK(strlen(template_name) == SUFFIX_LENGTH);

    for (int i = 0; i < SUFFIX_LENGTH; ++i) {
        CHECK(strchr(temp_alphabet, template_name[i]) != NULL);
    }

    CHECK(!file_exists(template_name));
    CHECK(errno == ENOENT);
}

static void test_probe_enoent_succeeds(void) {
    static const char prefix[]          = "/tmp/astia-mktemp-enoent-";
    char              template_name[64] = {0};
    int               remaining;

    char* result;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);

    __astia_test_lstat_fail(ENOENT, ATTEMPTS);

    errno  = 0;
    result = mktemp(template_name);

    remaining = __astia_test_lstat_remaining();

    __astia_test_lstat_clear();

    CHECK(result == template_name);
    CHECK(errno == 0);
    CHECK(remaining == ATTEMPTS - 1);
    CHECK(!file_exists(template_name));
}

static void test_retry_after_collisions(void) {
    static const char prefix[]          = "/tmp/astia-mktemp-retry-";
    char              template_name[64] = {0};
    int               remaining;

    char* result;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);

    __astia_test_lstat_occupied(2);

    errno  = 0;
    result = mktemp(template_name);

    remaining = __astia_test_lstat_remaining();

    __astia_test_lstat_clear();

    CHECK(result == template_name);
    CHECK(remaining == 0);
    CHECK(!file_exists(template_name));
}

static void test_probe_eacces(void) {
    static const char prefix[]          = "/tmp/astia-mktemp-eacces-";
    char              template_name[64] = {0};
    char              original[64];
    int               remaining;

    char* result;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);
    memcpy(original, template_name, sizeof original);

    __astia_test_lstat_fail(EACCES, ATTEMPTS);

    errno  = 0;
    result = mktemp(template_name);

    remaining = __astia_test_lstat_remaining();

    __astia_test_lstat_clear();

    CHECK(result == NULL);
    CHECK(errno == EACCES);
    CHECK(remaining == ATTEMPTS - 1);
    CHECK(memcmp(template_name, original, sizeof template_name) == 0);
}

static void test_all_probes_occupied(void) {
    static const char prefix[]          = "/tmp/astia-mktemp-occupied-";
    char              template_name[64] = {0};
    char              original[64];
    int               remaining;

    char* result;

    snprintf(template_name, sizeof template_name, "%sXXXXXX", prefix);
    memcpy(original, template_name, sizeof original);

    __astia_test_lstat_occupied(ATTEMPTS);

    errno  = 0;
    result = mktemp(template_name);

    remaining = __astia_test_lstat_remaining();

    __astia_test_lstat_clear();

    CHECK(result == NULL);
    CHECK(errno == EEXIST);
    CHECK(remaining == 0);
    CHECK(memcmp(template_name, original, sizeof template_name) == 0);
}

static void test_mkstemp_probe_error(void) {
    static const char base_prefix[] = "/tmp/astia-mkstemp-notdir-";
    char              base[64];
    char              template_name[80];

    snprintf(base, sizeof base, "%s%ld", base_prefix, (long) getpid());
    unlink(base);
    CHECK(create_file(base) == 0);
    snprintf(template_name, sizeof template_name, "%s/XXXXXX", base);

    errno = 0;

    CHECK(mkstemp(template_name) == -1);
    CHECK(errno == ENOTDIR);

    unlink(base);
}

static void test_mkdtemp_probe_error(void) {
    static const char base_prefix[] = "/tmp/astia-mkdtemp-notdir-";
    char              base[64];
    char              template_name[80];

    snprintf(base, sizeof base, "%s%ld", base_prefix, (long) getpid());
    unlink(base);
    CHECK(create_file(base) == 0);
    snprintf(template_name, sizeof template_name, "%s/XXXXXX", base);

    errno = 0;

    CHECK(mkdtemp(template_name) == NULL);
    CHECK(errno == ENOTDIR);

    unlink(base);
}

int main(void) {
    test_invalid_templates();
    test_success_and_no_reservation();
    test_collision_skip();
    test_exhaustion();
    test_minimum_template();
    test_probe_enoent_succeeds();
    test_retry_after_collisions();
    test_probe_eacces();
    test_all_probes_occupied();
    test_mkstemp_probe_error();
    test_mkdtemp_probe_error();

    return fails == 0 ? 0 : 1;
}
