#define _POSIX_C_SOURCE 200809L

#include "internal/time_port.h"
#include <sys/syscall.h>
#include <sys/time.h>

#include <errno.h>
#include <stddef.h>

extern long syscall(long number, ...);
extern int* __errno_location(void);
#define HOST_ERRNO (*__errno_location())
#define HOST_SYS_GETTIMEOFDAY 96

/* Host clock IDs and tick rate, independent of the Astia ABI values: this
 * seam runs on the host kernel, whose CLOCK_* numbering differs. */
#define HOST_CLOCK_MONOTONIC 1
#define HOST_CLOCK_PROCESS_CPUTIME_ID 2
#define HOST_CLK_TCK 100
#define HOST_NSEC_PER_TICK (1000000000L / HOST_CLK_TCK)

struct host_timespec {
    long tv_sec;
    long tv_nsec;
};

static long host_clock_read(int clock_id, struct host_timespec* value) {
    if (syscall(SYS_clock_gettime, clock_id, value) == -1)
        return -HOST_ERRNO;

    return 0;
}

static uint64_t host_ticks(const struct host_timespec* value) {
    if (value->tv_sec < 0 || value->tv_nsec < 0)
        return 0;

    return (uint64_t) value->tv_sec * HOST_CLK_TCK +
           (uint64_t) value->tv_nsec / HOST_NSEC_PER_TICK;
}

int __astia_time_host_clock_id;
/* Test seam: a negative value is returned by the next clock read, letting
 * tests drive the error path of the public wrappers. */
int __astia_time_host_clock_error;

long __astia_time_clock_gettime(int clock_id, int64_t* sec, int64_t* nsec) {
    struct host_timespec clock_value;
    struct timeval       value;

    __astia_time_host_clock_id = clock_id;

    if (__astia_time_host_clock_error < 0)
        return __astia_time_host_clock_error;

    if (clock_id == CLOCK_MONOTONIC || clock_id == CLOCK_BOOTTIME) {
        long rc = host_clock_read(clock_id, &clock_value);
        if (rc < 0)
            return rc;

        *sec  = (int64_t) clock_value.tv_sec;
        *nsec = (int64_t) clock_value.tv_nsec;

        return 0;
    }

    if (clock_id != CLOCK_REALTIME)
        return -EINVAL;

    if (syscall(HOST_SYS_GETTIMEOFDAY, &value, NULL) == -1)
        return -HOST_ERRNO;

    *sec  = (int64_t) value.tv_sec;
    *nsec = (int64_t) value.tv_usec * 1000;

    return 0;
}

long __astia_time_times(astia_tms* out) {
    struct host_timespec monotonic;
    struct host_timespec process;

    long rc = host_clock_read(HOST_CLOCK_MONOTONIC, &monotonic);

    if (rc < 0)
        return rc;

    rc = host_clock_read(HOST_CLOCK_PROCESS_CPUTIME_ID, &process);
    if (rc < 0)
        return rc;

    *out               = (astia_tms){0};
    out->elapsed_ticks = host_ticks(&monotonic);
    out->utime_ticks   = host_ticks(&process);
    out->tick_hz       = HOST_CLK_TCK;

    return 0;
}

/* Mirrors the kernel contract: every ID clock_gettime accepts has a
 * resolution, CLOCK_BOOTTIME included. */
long __astia_time_clock_getres(int clock_id, int64_t* sec, int64_t* nsec) {
    __astia_time_host_clock_id = clock_id;

    if (clock_id != CLOCK_REALTIME && clock_id != CLOCK_MONOTONIC &&
        clock_id != CLOCK_BOOTTIME)
        return -EINVAL;

    *sec  = 0;
    *nsec = 1000000;

    return 0;
}
