#include "internal/path.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { chdir_canary = 'C' };

static int  failures;
static int  chdir_calls;
static long chdir_result;
static char chdir_path[astia_path_buffer_capacity + 1];
static char fake_cwd[astia_path_buffer_capacity] = "/bin";

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

long __astia_getcwd_call(char* buffer, unsigned long length) {
    const size_t needed = strlen(fake_cwd) + 1;
    if (needed > length)
        return -ERANGE;

    memcpy(buffer, fake_cwd, needed);

    return (long) needed;
}

long __astia_chdir_call(const char* path) {
    ++chdir_calls;

    size_t length = strlen(path);
    if (length < astia_path_buffer_capacity)
        memcpy(chdir_path, path, length + 1);

    return chdir_result;
}

static int canary_intact(void) {
    return chdir_path[astia_path_buffer_capacity] == chdir_canary;
}

static void reset(const char* cwd) {
    snprintf(fake_cwd, sizeof fake_cwd, "%s", cwd);

    chdir_calls  = 0;
    chdir_result = 0;

    memset(chdir_path, 0, sizeof chdir_path);

    chdir_path[astia_path_buffer_capacity] = chdir_canary;
}

static void test_empty_path_does_not_change_the_cwd(void) {
    char cwd[64];

    reset("/bin");

    errno = 0;

    CHECK(chdir("") == -1);
    CHECK(errno == ENOENT);
    CHECK(chdir_calls == 0);

    CHECK(getcwd(cwd, sizeof cwd) == cwd);
    CHECK(strcmp(cwd, "/bin") == 0);
}

static void test_dot_resolves_to_the_cwd(void) {
    reset("/bin");

    CHECK(chdir(".") == 0);
    CHECK(chdir_calls == 1);
    CHECK(strcmp(chdir_path, "/bin") == 0);
}

static void test_relative_path_is_composed_from_the_cwd(void) {
    reset("/usr/local");

    CHECK(chdir("bin") == 0);
    CHECK(chdir_calls == 1);
    CHECK(strcmp(chdir_path, "/usr/local/bin") == 0);
}

static void fill_path(char* out, size_t length, int absolute) {
    size_t at = 0;

    if (absolute != 0)
        out[at++] = '/';

    while (at < length) {
        size_t count = length - at > 10 ? 10 : length - at;

        for (size_t i = 0; i < count; ++i) {
            out[at++] = 'a';
        }

        if (at < length)
            out[at++] = '/';
    }

    out[length] = '\0';
}

static void test_long_absolute_paths(void) {
    char path[astia_path_buffer_capacity + 2];

    reset("/bin");

    fill_path(path, 300, 1);
    CHECK(chdir(path) == 0);
    CHECK(chdir_calls == 1);
    CHECK(strcmp(chdir_path, path) == 0);
    CHECK(canary_intact());

    reset("/bin");

    fill_path(path, astia_path_buffer_capacity - 1, 1);
    CHECK(chdir(path) == 0);
    CHECK(chdir_calls == 1);
    CHECK(strcmp(chdir_path, path) == 0);
    CHECK(canary_intact());

    reset("/bin");

    fill_path(path, astia_path_buffer_capacity, 1);

    errno = 0;

    CHECK(chdir(path) == -1);
    CHECK(errno == ENAMETOOLONG);
    CHECK(chdir_calls == 0);
    CHECK(canary_intact());

    fill_path(path, astia_path_buffer_capacity + 1, 1);

    errno = 0;

    CHECK(chdir(path) == -1);
    CHECK(errno == ENAMETOOLONG);
    CHECK(chdir_calls == 0);
    CHECK(canary_intact());
}

static void test_long_relative_paths(void) {
    char path[astia_path_buffer_capacity + 2];
    char expected[astia_path_buffer_capacity + 2];

    reset("/base");

    fill_path(path, 300, 0);
    snprintf(expected, sizeof expected, "/base/%s", path);
    CHECK(chdir(path) == 0);
    CHECK(chdir_calls == 1);
    CHECK(strcmp(chdir_path, expected) == 0);
    CHECK(canary_intact());

    reset("/bcde");

    fill_path(path, astia_path_buffer_capacity - 7, 0);
    snprintf(expected, sizeof expected, "/bcde/%s", path);
    CHECK(strlen(expected) == astia_path_buffer_capacity - 1);
    CHECK(chdir(path) == 0);
    CHECK(chdir_calls == 1);
    CHECK(strcmp(chdir_path, expected) == 0);
    CHECK(canary_intact());

    reset("/bcde");

    fill_path(path, astia_path_buffer_capacity - 6, 0);

    errno = 0;

    CHECK(chdir(path) == -1);
    CHECK(errno == ENAMETOOLONG);
    CHECK(chdir_calls == 0);
    CHECK(canary_intact());
}

static void test_kernel_nametoolong_is_propagated(void) {
    reset("/bin");

    chdir_result = -ENAMETOOLONG;

    errno = 0;

    CHECK(chdir("bin") == -1);
    CHECK(errno == ENAMETOOLONG);
    CHECK(chdir_calls == 1);
}

int main(void) {
    test_empty_path_does_not_change_the_cwd();
    test_dot_resolves_to_the_cwd();
    test_relative_path_is_composed_from_the_cwd();
    test_long_absolute_paths();
    test_long_relative_paths();
    test_kernel_nametoolong_is_propagated();

    if (failures != 0) {
        printf("%d failure(s)\n", failures);

        return 1;
    }

    printf("chdir: all checks passed\n");

    return 0;
}
