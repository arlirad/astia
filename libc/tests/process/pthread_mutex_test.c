/*
 * pthread_mutex_timedlock absolute deadline handling.  The shipping
 * src/process/pthread.c is compiled into this binary (hyphenated: host
 * pthreads are the thread source only), with support/pthread_host.c
 * putting the process futex seam on the host kernel.
 *
 * A deadline in the past must be "already expired": the lock is tried once
 * and the caller gets ETIMEDOUT without arithmetic wrapping into a huge
 * future interval.  A deadline two seconds out must still acquire once the
 * holder releases.  The error-check and recursive variants keep their
 * ownership semantics, and a future deadline that cannot be represented
 * in CLOCK_MONOTONIC is rejected instead of wrapping into the past.
 */

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

enum { past_deadline_bound_ns = 250 * 1000 * 1000 };

static int fails;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++fails;                                                    \
        }                                                               \
    } while (0)

struct timed_call {
    pthread_mutex_t* mutex;
    struct timespec  deadline;
    int              result;
    int64_t          elapsed_ns;
    int              release;
    int              unlock_on_success;
};

static int64_t monotonic_now_ns(void) {
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return -1;

    return (int64_t) now.tv_sec * 1000000000LL + now.tv_nsec;
}

static void* timed_worker(void* argument) {
    struct timed_call* call  = argument;
    const int64_t      start = monotonic_now_ns();

    call->result = pthread_mutex_timedlock(call->mutex, &call->deadline);

    call->elapsed_ns = monotonic_now_ns() - start;

    if (call->result == 0 && call->unlock_on_success)
        CHECK(pthread_mutex_unlock(call->mutex) == 0);

    return NULL;
}

static int run_timed_call(pthread_mutex_t* mutex, const struct timespec* deadline,
                          int release, int unlock_on_success, int64_t* elapsed_ns) {
    struct timed_call call = {
        .mutex             = mutex,
        .deadline          = *deadline,
        .release           = release,
        .unlock_on_success = unlock_on_success,
    };

    pthread_t worker;

    if (pthread_create(&worker, NULL, timed_worker, &call) != 0)
        return -1;

    if (release)
        CHECK(pthread_mutex_unlock(mutex) == 0);

    if (pthread_join(worker, NULL) != 0)
        return -1;

    if (elapsed_ns != NULL)
        *elapsed_ns = call.elapsed_ns;

    return call.result;
}

static int init_typed_mutex(pthread_mutex_t* mutex, int type) {
    pthread_mutexattr_t attr;

    int result;

    if (pthread_mutexattr_init(&attr) != 0)
        return -1;

    if (pthread_mutexattr_settype(&attr, type) != 0) {
        CHECK(pthread_mutexattr_destroy(&attr) == 0);

        return -1;
    }

    result = pthread_mutex_init(mutex, &attr);

    CHECK(pthread_mutexattr_destroy(&attr) == 0);

    return result;
}

static void check_past_deadline_while_held(int64_t* worst_ns) {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    struct timespec past  = {INT64_MIN, 0};
    int64_t         elapsed_ns;

    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(run_timed_call(&mutex, &past, 0, 0, &elapsed_ns) == ETIMEDOUT);
    CHECK(elapsed_ns >= 0 && elapsed_ns < past_deadline_bound_ns);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_destroy(&mutex) == 0);

    if (elapsed_ns > *worst_ns)
        *worst_ns = elapsed_ns;
}

static void check_future_deadline_with_release(void) {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    struct timespec deadline;
    int64_t         elapsed_ns;

    CHECK(clock_gettime(CLOCK_REALTIME, &deadline) == 0);

    deadline.tv_sec += 2;

    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(run_timed_call(&mutex, &deadline, 1, 1, &elapsed_ns) == 0);
    CHECK(elapsed_ns < 2 * 1000000000LL);
    CHECK(pthread_mutex_trylock(&mutex) == 0);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_destroy(&mutex) == 0);
}

static void check_errorcheck_unchanged(void) {
    pthread_mutex_t mutex;
    struct timespec past = {INT64_MIN, 0};
    struct timespec future;
    int64_t         elapsed_ns;

    CHECK(init_typed_mutex(&mutex, PTHREAD_MUTEX_ERRORCHECK) == 0);
    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(pthread_mutex_timedlock(&mutex, &past) == EDEADLK);

    CHECK(clock_gettime(CLOCK_REALTIME, &future) == 0);

    future.tv_sec += 1;

    CHECK(pthread_mutex_timedlock(&mutex, &future) == EDEADLK);
    CHECK(run_timed_call(&mutex, &past, 0, 0, &elapsed_ns) == ETIMEDOUT);
    CHECK(elapsed_ns >= 0 && elapsed_ns < past_deadline_bound_ns);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_destroy(&mutex) == 0);
}

static void check_recursive_unchanged(void) {
    pthread_mutex_t mutex;
    struct timespec past = {INT64_MIN, 0};
    int64_t         elapsed_ns;

    CHECK(init_typed_mutex(&mutex, PTHREAD_MUTEX_RECURSIVE) == 0);
    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(pthread_mutex_timedlock(&mutex, &past) == 0);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_destroy(&mutex) == 0);

    CHECK(init_typed_mutex(&mutex, PTHREAD_MUTEX_RECURSIVE) == 0);
    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(run_timed_call(&mutex, &past, 0, 0, &elapsed_ns) == ETIMEDOUT);
    CHECK(elapsed_ns >= 0 && elapsed_ns < past_deadline_bound_ns);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_destroy(&mutex) == 0);
}

static void check_huge_future_deadline(void) {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    struct timespec huge  = {INT64_MAX, 0};
    int64_t         elapsed_ns;

    CHECK(pthread_mutex_lock(&mutex) == 0);
    CHECK(run_timed_call(&mutex, &huge, 0, 0, &elapsed_ns) == EINVAL);
    CHECK(elapsed_ns >= 0 && elapsed_ns < past_deadline_bound_ns);
    CHECK(pthread_mutex_trylock(&mutex) == EBUSY);
    CHECK(pthread_mutex_unlock(&mutex) == 0);
    CHECK(pthread_mutex_destroy(&mutex) == 0);
}

int main(void) {
    int64_t worst_past_ns = 0;

    CHECK(pthread_mutex_timedlock(NULL, &(struct timespec){0, 0}) == EINVAL);

    check_past_deadline_while_held(&worst_past_ns);
    check_future_deadline_with_release();
    check_errorcheck_unchanged();
    check_recursive_unchanged();
    check_huge_future_deadline();

    if (fails == 0)
        printf("past deadline returned ETIMEDOUT in %lld ns\n",
               (long long) worst_past_ns);

    return fails == 0 ? 0 : 1;
}
