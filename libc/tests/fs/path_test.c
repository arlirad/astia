#include "internal/path.h"
#include <sys/stat.h>

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            fails++;                                               \
        }                                                          \
    } while (0)

enum { canary_size = 16 };

struct guarded_path {
    char path[PATH_MAX];
    char canary[canary_size];
};

struct deep_tree {
    char base[64];
    char directory[PATH_MAX];
    char file[PATH_MAX];
    char renamed[PATH_MAX];
    int  depth;
};

static char fake_cwd[PATH_MAX] = "/";

long __astia_getcwd_call(char* buffer, unsigned long length) {
    size_t needed = strlen(fake_cwd) + 1;
    if (needed > length)
        return -ERANGE;

    memcpy(buffer, fake_cwd, needed);

    return (long) needed;
}

static void set_fake_cwd(const char* path) {
    snprintf(fake_cwd, sizeof fake_cwd, "%s", path);
}

static void guard_init(struct guarded_path* guarded) {
    memset(guarded->path, 0xA5, sizeof guarded->path);
    memset(guarded->canary, 0x5A, sizeof guarded->canary);

    guarded->path[0] = '\0';
}

static int ends_with(const char* text, const char* suffix) {
    size_t text_length   = strlen(text);
    size_t suffix_length = strlen(suffix);

    return text_length >= suffix_length &&
           strcmp(text + text_length - suffix_length, suffix) == 0;
}

static int guard_intact(const struct guarded_path* guarded) {
    for (size_t i = 0; i < sizeof guarded->canary; ++i) {
        if (guarded->canary[i] != (char) 0x5A)
            return 0;
    }

    return 1;
}

static void fill_components(char* out, size_t length, int absolute) {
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

static void fill_dot_walk(char* out, size_t length) {
    out[0] = '/';

    for (size_t i = 1; i < length; ++i) {
        out[i] = (i % 2 == 1) ? '.' : '/';
    }

    out[length] = '\0';
}

static void check_resolution(const char* path, const char* expected) {
    struct guarded_path guarded;

    guard_init(&guarded);

    errno = 0;

    CHECK(__astia_resolve_path(path, guarded.path, sizeof guarded.path) == 0);
    CHECK(strcmp(guarded.path, expected) == 0);
    CHECK(strlen(guarded.path) == strlen(expected));
    CHECK(guard_intact(&guarded));
}

static void check_rejection(const char* path, int error) {
    struct guarded_path guarded;

    guard_init(&guarded);

    errno = 0;

    CHECK(__astia_resolve_path(path, guarded.path, sizeof guarded.path) == -1);
    CHECK(errno == error);
    CHECK(guard_intact(&guarded));
}

static void test_absolute_paths(void) {
    char path[PATH_MAX + 2];

    fill_components(path, 300, 1);
    check_resolution(path, path);

    fill_components(path, PATH_MAX - 1, 1);
    check_resolution(path, path);

    fill_components(path, PATH_MAX, 1);
    check_rejection(path, ENAMETOOLONG);

    fill_components(path, PATH_MAX + 1, 1);
    check_rejection(path, ENAMETOOLONG);
}

static void test_relative_paths(void) {
    char path[PATH_MAX + 2];
    char expected[PATH_MAX + 2];

    set_fake_cwd("/base");

    fill_components(path, 300, 0);
    snprintf(expected, sizeof expected, "/base/%s", path);
    check_resolution(path, expected);

    set_fake_cwd("/");

    fill_components(path, 300, 0);
    snprintf(expected, sizeof expected, "/%s", path);
    check_resolution(path, expected);

    set_fake_cwd("/bcde");

    fill_components(path, PATH_MAX - 7, 0);
    snprintf(expected, sizeof expected, "/bcde/%s", path);
    CHECK(strlen(expected) == PATH_MAX - 1);
    check_resolution(path, expected);

    fill_components(path, PATH_MAX - 6, 0);
    check_rejection(path, ENAMETOOLONG);

    set_fake_cwd("/usr/local");
    check_resolution(".", "/usr/local");
}

static void test_arguments(void) {
    struct guarded_path guarded;

    guard_init(&guarded);

    errno = 0;

    CHECK(__astia_resolve_path(NULL, guarded.path, sizeof guarded.path) == -1);
    CHECK(errno == EINVAL);

    errno = 0;

    CHECK(__astia_resolve_path("x", NULL, sizeof guarded.path) == -1);
    CHECK(errno == EINVAL);

    errno = 0;

    CHECK(__astia_resolve_path("x", guarded.path, 0) == -1);
    CHECK(errno == EINVAL);

    errno = 0;

    CHECK(__astia_resolve_path("", guarded.path, sizeof guarded.path) == -1);
    CHECK(errno == ENOENT);
    CHECK(guard_intact(&guarded));
}

static void test_realpath_limits(void) {
    char path[PATH_MAX + 2];

    struct guarded_path guarded;

    fill_dot_walk(path, PATH_MAX - 1);
    guard_init(&guarded);

    errno = 0;

    CHECK(realpath(path, guarded.path) == guarded.path);
    CHECK(strcmp(guarded.path, "/") == 0);
    CHECK(guard_intact(&guarded));

    fill_dot_walk(path, PATH_MAX);

    errno = 0;

    CHECK(realpath(path, guarded.path) == NULL);
    CHECK(errno == ENAMETOOLONG);

    fill_dot_walk(path, PATH_MAX + 1);

    errno = 0;

    CHECK(realpath(path, guarded.path) == NULL);
    CHECK(errno == ENAMETOOLONG);
    CHECK(guard_intact(&guarded));
}

static void test_realpath_normalisation(void) {
    char buffer[PATH_MAX];

    set_fake_cwd("/base/nested");

    CHECK(realpath(".", buffer) == buffer);
    CHECK(strcmp(buffer, "/base/nested") == 0);

    CHECK(realpath("..", buffer) == buffer);
    CHECK(strcmp(buffer, "/base") == 0);

    CHECK(realpath("./../.", buffer) == buffer);
    CHECK(strcmp(buffer, "/base") == 0);

    CHECK(realpath("/.././..", buffer) == buffer);
    CHECK(strcmp(buffer, "/") == 0);

    CHECK(realpath("///", buffer) == buffer);
    CHECK(strcmp(buffer, "/") == 0);
}

static int create_component(char* directory, size_t* length) {
    static const char component[] = "abcdefghij";

    if (*length + 1 + (sizeof component - 1) >= PATH_MAX)
        return -1;

    directory[(*length)++] = '/';

    memcpy(directory + *length, component, sizeof component - 1);

    *length += sizeof component - 1;
    directory[*length] = '\0';

    return mkdir(directory, 0755);
}

static int create_deep_tree(struct deep_tree* tree) {
    size_t length;

    memset(tree, 0, sizeof *tree);

    snprintf(tree->base, sizeof tree->base, "/tmp/astia-path-%d", (int) getpid());

    (void) rmdir(tree->base);

    if (mkdir(tree->base, 0755) != 0)
        return -1;

    snprintf(tree->directory, sizeof tree->directory, "%s", tree->base);

    length      = strlen(tree->directory);
    tree->depth = 0;

    for (int i = 0; i < 26; ++i) {
        if (create_component(tree->directory, &length) != 0)
            return -1;

        ++tree->depth;
    }

    snprintf(tree->file, sizeof tree->file, "%s/file", tree->directory);
    snprintf(tree->renamed, sizeof tree->renamed, "%s/renamed", tree->directory);

    return 0;
}

static void remove_deep_tree(struct deep_tree* tree) {
    (void) unlink(tree->file);
    (void) unlink(tree->renamed);

    while (tree->depth > 0) {
        char* slash;

        if (rmdir(tree->directory) != 0)
            break;

        --tree->depth;

        slash = strrchr(tree->directory, '/');
        if (slash == NULL)
            break;

        *slash = '\0';
    }

    (void) rmdir(tree->base);
}

static void test_filesystem_helpers(void) {
    struct deep_tree    tree;
    struct guarded_path canonical;
    struct stat         status;
    FILE*               file;

    if (create_deep_tree(&tree) != 0) {
        CHECK(0);
        remove_deep_tree(&tree);

        return;
    }

    CHECK(strlen(tree.file) > 300);

    file = fopen(tree.file, "w");

    CHECK(file != NULL);

    if (file != NULL) {
        CHECK(fputs("path\n", file) >= 0);
        CHECK(fclose(file) == 0);
    }

    guard_init(&canonical);

    errno = 0;

    CHECK(realpath(tree.file, canonical.path) == canonical.path);
    CHECK(guard_intact(&canonical));
    CHECK(strlen(canonical.path) > 300);
    CHECK(ends_with(canonical.path, "/file"));

    CHECK(rename(tree.file, tree.renamed) == 0);
    CHECK(stat(tree.file, &status) != 0);
    CHECK(stat(tree.renamed, &status) == 0);

    remove_deep_tree(&tree);
}

int main(void) {
    test_absolute_paths();
    test_relative_paths();
    test_arguments();
    test_realpath_limits();
    test_realpath_normalisation();
    test_filesystem_helpers();

    if (fails != 0) {
        printf("%d path checks failed\n", fails);

        return 1;
    }

    return 0;
}
