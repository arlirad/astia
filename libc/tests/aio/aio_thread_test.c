#define _POSIX_C_SOURCE 200809L

#include <sys/types.h>

#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#if defined(__GNUC__)
#include_next <pthread.h>
#else
#include <pthread.h>
#endif

extern ssize_t pread(int fd, void* buffer, size_t length, off_t offset);

enum { aio_slot_count = 128 };

static int failures;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

struct submit_context {
    struct aiocb*     cb;
    pthread_barrier_t submitted;
    pthread_barrier_t queried;
    int               result;
};

static void* submit_worker(void* argument) {
    struct submit_context* context = argument;

    context->result = aio_write(context->cb);

    (void) pthread_barrier_wait(&context->submitted);
    (void) pthread_barrier_wait(&context->queried);

    return NULL;
}

enum {
    concurrent_threads = 4,
    concurrent_ops     = 24,
    concurrent_width   = 16,
};

struct concurrent_context {
    int                fd;
    int                slot;
    pthread_barrier_t* start;
    int                failures;
    unsigned char      data[concurrent_ops][concurrent_width];
};

static unsigned char pattern_byte(int slot, int operation, int index) {
    return (unsigned char) (slot * 31 + operation * 7 + index);
}

static void* concurrent_worker(void* argument) {
    struct concurrent_context* context = argument;
    struct aiocb               cbs[concurrent_ops];

    for (int operation = 0; operation < concurrent_ops; ++operation) {
        for (int index = 0; index < concurrent_width; ++index) {
            context->data[operation][index] =
                pattern_byte(context->slot, operation, index);
        }

        cbs[operation] = (struct aiocb){0};

        cbs[operation].aio_fildes = context->fd;
        cbs[operation].aio_buf    = context->data[operation];
        cbs[operation].aio_nbytes = concurrent_width;
        cbs[operation].aio_offset =
            (off_t) (context->slot * concurrent_ops + operation) * concurrent_width;
    }

    (void) pthread_barrier_wait(context->start);

    for (int operation = 0; operation < concurrent_ops; ++operation) {
        if (aio_write(&cbs[operation]) != 0)
            ++context->failures;
    }

    for (int operation = 0; operation < concurrent_ops; ++operation) {
        if (aio_error(&cbs[operation]) != 0)
            ++context->failures;

        if (aio_return(&cbs[operation]) != concurrent_width)
            ++context->failures;
    }

    return NULL;
}

static void test_concurrent_submissions(int fd) {
    struct concurrent_context contexts[concurrent_threads];
    pthread_t                 threads[concurrent_threads];
    pthread_barrier_t         start;

    CHECK(pthread_barrier_init(&start, NULL, concurrent_threads) == 0);

    for (int slot = 0; slot < concurrent_threads; ++slot) {
        contexts[slot] = (struct concurrent_context){0};

        contexts[slot].fd    = fd;
        contexts[slot].slot  = slot;
        contexts[slot].start = &start;

        CHECK(pthread_create(&threads[slot], NULL, concurrent_worker, &contexts[slot]) ==
              0);
    }

    for (int slot = 0; slot < concurrent_threads; ++slot) {
        CHECK(pthread_join(threads[slot], NULL) == 0);
    }

    for (int slot = 0; slot < concurrent_threads; ++slot) {
        CHECK(contexts[slot].failures == 0);

        for (int operation = 0; operation < concurrent_ops; ++operation) {
            unsigned char actual[concurrent_width] = {0};

            off_t offset = (off_t) (slot * concurrent_ops + operation) * concurrent_width;

            CHECK(pread(fd, actual, sizeof actual, offset) == concurrent_width);

            for (int index = 0; index < concurrent_width; ++index) {
                CHECK(actual[index] == pattern_byte(slot, operation, index));
            }
        }
    }

    CHECK(pthread_barrier_destroy(&start) == 0);
}

struct exit_context {
    struct aiocb cb;
    char         buffer[16];
    int          result;
};

static void* submit_and_exit_worker(void* argument) {
    struct exit_context* context = argument;

    context->result = aio_write(&context->cb);

    return NULL;
}

static void test_thread_exit_with_pending(int fd) {
    struct exit_context context = {0};
    pthread_t           thread;

    memcpy(context.buffer, "thread-exit", sizeof "thread-exit");

    context.cb.aio_fildes = fd;
    context.cb.aio_buf    = context.buffer;
    context.cb.aio_nbytes = sizeof "thread-exit" - 1;
    context.cb.aio_offset = 4096;
    context.result        = -1;

    CHECK(pthread_create(&thread, NULL, submit_and_exit_worker, &context) == 0);
    CHECK(pthread_join(thread, NULL) == 0);

    CHECK(context.result == 0);
    CHECK(aio_error(&context.cb) == 0);
    CHECK(aio_return(&context.cb) == (ssize_t) (sizeof "thread-exit" - 1));
}

int main(void) {
    const char* path = "/tmp/astia_aio_thread_test.dat";

    char input[]              = "cross-thread";
    char output[sizeof input] = {0};

    struct aiocb          write_cb = {0};
    struct aiocb          bad_cb   = {0};
    struct submit_context context;

    pthread_t thread;

    int fd;

    fd = open(path, O_CREAT | O_TRUNC | O_RDWR, 0600);

    CHECK(fd >= 0);

    if (fd < 0)
        return failures != 0;

    pthread_barrier_init(&context.submitted, NULL, 2);
    pthread_barrier_init(&context.queried, NULL, 2);

    write_cb.aio_fildes = fd;
    write_cb.aio_buf    = input;
    write_cb.aio_nbytes = sizeof input - 1;

    context.cb     = &write_cb;
    context.result = -1;

    CHECK(pthread_create(&thread, NULL, submit_worker, &context) == 0);

    (void) pthread_barrier_wait(&context.submitted);

    CHECK(context.result == 0);
    CHECK(aio_error(&write_cb) == 0);
    CHECK(aio_cancel(fd, &write_cb) == AIO_ALLDONE);
    CHECK(aio_return(&write_cb) == (ssize_t) (sizeof input - 1));
    CHECK(aio_error(&write_cb) == EINVAL);

    (void) pthread_barrier_wait(&context.queried);

    CHECK(pthread_join(thread, NULL) == 0);

    bad_cb.aio_fildes = -1;
    bad_cb.aio_buf    = output;
    bad_cb.aio_nbytes = 1;

    context.cb     = &bad_cb;
    context.result = -1;

    CHECK(pthread_create(&thread, NULL, submit_worker, &context) == 0);

    (void) pthread_barrier_wait(&context.submitted);

    CHECK(context.result == 0);
    CHECK(aio_error(&bad_cb) == EBADF);
    CHECK(aio_cancel(fd, &bad_cb) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(aio_return(&bad_cb) == -1 && errno == EBADF);
    CHECK(aio_error(&bad_cb) == EINVAL);

    (void) pthread_barrier_wait(&context.queried);

    CHECK(pthread_join(thread, NULL) == 0);

    {
        struct aiocb slots[aio_slot_count];
        struct aiocb reused = {0};

        size_t i;

        for (i = 0; i < aio_slot_count; ++i) {
            slots[i] = (struct aiocb){0};

            slots[i].aio_fildes = fd;
            slots[i].aio_buf    = input;
            slots[i].aio_nbytes = 1;

            CHECK(aio_write(&slots[i]) == 0);
        }

        reused.aio_fildes = fd;
        reused.aio_buf    = input;
        reused.aio_nbytes = 1;

        errno = 0;

        CHECK(aio_write(&reused) == -1 && errno == EAGAIN);

        for (i = 0; i < aio_slot_count; ++i) {
            CHECK(aio_error(&slots[i]) == 0);
            CHECK(aio_return(&slots[i]) == 1);
        }

        CHECK(aio_write(&reused) == 0);
        CHECK(aio_error(&reused) == 0);
        CHECK(aio_return(&reused) == 1);
    }

    test_concurrent_submissions(fd);
    test_thread_exit_with_pending(fd);

    CHECK(close(fd) == 0);
    CHECK(unlink(path) == 0);

    return failures != 0;
}
