#include <sys/wait.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static int fails;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            fails++;                                               \
        }                                                          \
    } while (0)

static int64_t wall_ticks(const struct timespec* start, const struct timespec* end) {
    const int64_t seconds = (int64_t) end->tv_sec - (int64_t) start->tv_sec;
    const int64_t nanos   = (int64_t) end->tv_nsec - (int64_t) start->tv_nsec;

    return (seconds * 1000000000LL + nanos) * (int64_t) CLK_TCK / 1000000000LL;
}

static clock_t burn_ticks(clock_t ticks) {
    struct tms now;

    volatile unsigned long sink = 0;

    const clock_t start = times(&now);

    if (start < 0)
        return start;

    while (times(&now) - start < ticks) {
        for (unsigned long i = 0; i < 10000; ++i) {
            sink += i;
        }
    }

    (void) sink;

    return times(&now);
}

int main(void) {
    struct tms      first;
    struct tms      second;
    struct tms      before;
    struct tms      after;
    struct tms      parent_before;
    struct tms      parent_after;
    struct timespec wall_before;
    struct timespec wall_after;

    errno = 0;

    const clock_t start = times(&first);

    CHECK(start >= 0);
    CHECK(errno == 0);
    CHECK(first.tms_utime >= 0);
    CHECK(first.tms_stime >= 0);
    CHECK(first.tms_cutime == 0);
    CHECK(first.tms_cstime == 0);
    CHECK(times(NULL) >= start);
    CHECK(times(&second) >= start);
    CHECK(second.tms_utime >= first.tms_utime);
    CHECK(second.tms_stime >= first.tms_stime);

    const clock_t cpu_start = times(&before);

    CHECK(cpu_start >= 0);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &wall_before) == 0);

    const clock_t burn_end = burn_ticks(8);
    const clock_t cpu_end  = times(&after);

    CHECK(burn_end >= cpu_start);
    CHECK(cpu_end >= burn_end);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &wall_after) == 0);
    CHECK(after.tms_utime + after.tms_stime > before.tms_utime + before.tms_stime);

    const int64_t elapsed_delta = (int64_t) cpu_end - (int64_t) cpu_start;
    const int64_t wall_delta    = wall_ticks(&wall_before, &wall_after);

    CHECK(elapsed_delta >= 8);
    CHECK(elapsed_delta - wall_delta <= 5);
    CHECK(wall_delta - elapsed_delta <= 5);

    const clock_t parent_start = times(&parent_before);

    CHECK(parent_start >= 0);

    const pid_t child = fork();

    CHECK(child >= 0);

    if (child == 0) {
        const clock_t end = burn_ticks(40);

        _Exit(end >= 0 ? 0 : 1);
    }

    int status = -1;

    CHECK(waitpid(child, &status, 0) == child);
    CHECK((status >> 8) == 0);

    const clock_t parent_end = times(&parent_after);

    CHECK(parent_end >= parent_start);
    CHECK((int64_t) parent_end - (int64_t) parent_start >= 30);
    CHECK(parent_after.tms_utime - parent_before.tms_utime < 15);
    CHECK(parent_after.tms_stime - parent_before.tms_stime < 15);

    if (fails != 0)
        return 1;

    printf("times tests ok\n");

    return 0;
}
