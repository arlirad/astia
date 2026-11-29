#undef NDEBUG
#include <sys/wait.h>

#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { capture_capacity = 512 };

static int fails;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            fails++;                                               \
        }                                                          \
    } while (0)

struct capture {
    char output[capture_capacity];
    char error[capture_capacity];
    long output_length;
    long error_length;
    int  status;
};

static long read_all(int fd, char* buffer, size_t capacity) {
    size_t total = 0;

    if (capacity != 0)
        buffer[0] = '\0';

    while (total + 1 < capacity) {
        long got = read(fd, buffer + total, capacity - total - 1);
        if (got < 0) {
            if (errno == EINTR)
                continue;

            break;
        }

        if (got == 0)
            break;

        total += (size_t) got;
    }

    buffer[total] = '\0';

    return (long) total;
}

static void run_capture(void (*body)(void), struct capture* result) {
    int output_fds[2];
    int error_fds[2];
    int child;

    result->output[0]     = '\0';
    result->error[0]      = '\0';
    result->output_length = 0;
    result->error_length  = 0;
    result->status        = -1;

    if (pipe(output_fds) != 0) {
        CHECK(0);

        return;
    }

    if (pipe(error_fds) != 0) {
        CHECK(0);

        close(output_fds[0]);
        close(output_fds[1]);

        return;
    }

    child = fork();
    if (child < 0) {
        CHECK(0);

        close(output_fds[0]);
        close(output_fds[1]);
        close(error_fds[0]);
        close(error_fds[1]);

        return;
    }

    if (child == 0) {
        close(output_fds[0]);
        close(error_fds[0]);

        if (dup2(output_fds[1], STDOUT_FILENO) != STDOUT_FILENO ||
            dup2(error_fds[1], STDERR_FILENO) != STDERR_FILENO)
            _Exit(1);

        if (output_fds[1] != STDOUT_FILENO)
            close(output_fds[1]);

        if (error_fds[1] != STDERR_FILENO)
            close(error_fds[1]);

        body();

        _Exit(2);
    }

    close(output_fds[1]);
    close(error_fds[1]);

    result->error_length = read_all(error_fds[0], result->error, sizeof result->error);
    result->output_length =
        read_all(output_fds[0], result->output, sizeof result->output);

    close(output_fds[0]);
    close(error_fds[0]);

    CHECK(waitpid(child, &result->status, 0) == child);
}

static int never_true(void) {
    return 0;
}

static void child_direct(void) {
    __astia_assert_fail("never_true()", "assert_test.c", 4242, "child_direct");
}

static void child_macro(void) {
    assert(never_true());
}

static int macro_message_matches(const char* message) {
    const char* suffix = ": assertion failed: never_true() (in child_macro)\n";

    size_t file_length = strlen(__FILE__);

    const char* cursor = message;

    if (strncmp(cursor, __FILE__, file_length) != 0)
        return 0;

    cursor += file_length;

    if (*cursor != ':')
        return 0;

    ++cursor;

    if (*cursor < '0' || *cursor > '9')
        return 0;

    while (*cursor >= '0' && *cursor <= '9') {
        ++cursor;
    }

    return strcmp(cursor, suffix) == 0;
}

static void test_direct_call(void) {
    static const char expected[] =
        "assert_test.c:4242: assertion failed: never_true() (in child_direct)\n";

    struct capture result;

    run_capture(child_direct, &result);

    CHECK(WIFSIGNALED(result.status) && WTERMSIG(result.status) == SIGABRT);
    CHECK(result.output_length == 0);
    CHECK(result.error_length == (long) (sizeof expected - 1));
    CHECK(strcmp(result.error, expected) == 0);
}

static void test_assert_macro(void) {
    struct capture result;

    run_capture(child_macro, &result);

    CHECK(WIFSIGNALED(result.status) && WTERMSIG(result.status) == SIGABRT);
    CHECK(result.output_length == 0);
    CHECK(macro_message_matches(result.error));
}

int main(void) {
    test_direct_call();
    test_assert_macro();

    if (fails != 0)
        printf("assert_test: %d failure(s)\n", fails);

    return fails != 0;
}
