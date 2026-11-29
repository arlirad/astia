#include "internal/time_port.h"
#include <sys/time.h>

#include <errno.h>
#include <time.h>

static clock_t ticks_to_clock(uint64_t ticks, uint32_t tick_hz) {
    if (tick_hz == 0)
        return 0;

    return (clock_t) (ticks * (uint64_t) CLK_TCK / tick_hz);
}

clock_t times(struct tms* result) {
    astia_tms value;

    long rc = __astia_time_times(&value);

    if (rc < 0) {
        errno = (int) -rc;

        return (clock_t) -1;
    }

    if (value.tick_hz == 0) {
        errno = EIO;

        return (clock_t) -1;
    }

    if (result != 0) {
        result->tms_utime  = ticks_to_clock(value.utime_ticks, value.tick_hz);
        result->tms_stime  = ticks_to_clock(value.stime_ticks, value.tick_hz);
        result->tms_cutime = ticks_to_clock(value.cutime_ticks, value.tick_hz);
        result->tms_cstime = ticks_to_clock(value.cstime_ticks, value.tick_hz);
    }

    return ticks_to_clock(value.elapsed_ticks, value.tick_hz);
}

clock_t clock(void) {
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) < 0)
        return (clock_t) -1;

    return (clock_t) value.tv_sec * CLOCKS_PER_SEC +
           (clock_t) (value.tv_nsec / (1000000000L / CLOCKS_PER_SEC));
}
