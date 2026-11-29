#include <astia/api/syscalls.h>

#include "internal/process_port.h"

#include <stdint.h>

static int64_t remaining_usec;
static int64_t interval_usec;

int     itimer_host_set_calls;
int     itimer_host_get_calls;
int     itimer_host_alarm_calls;
int     itimer_host_fires;
int64_t itimer_host_last_value_usec;
int64_t itimer_host_last_interval_usec;

static int64_t timeval_usec(const astia_timeval* value) {
    return value->tv_sec * 1000000 + value->tv_usec;
}

static void fill_itimerval(astia_itimerval* value, int64_t remaining, int64_t interval) {
    value->it_interval.tv_sec  = interval / 1000000;
    value->it_interval.tv_usec = interval % 1000000;
    value->it_value.tv_sec     = remaining / 1000000;
    value->it_value.tv_usec    = remaining % 1000000;
}

long __astia_process_alarm(unsigned int seconds) {
    const int64_t previous = remaining_usec;

    ++itimer_host_alarm_calls;

    interval_usec = 0;

    if (seconds == 0)
        remaining_usec = 0;
    else
        remaining_usec = (int64_t) seconds * 1000000;

    if (previous == 0)
        return 0;

    return (long) (previous / 1000000 + (previous % 1000000 != 0));
}

long __astia_process_setitimer(int which, const struct astia_itimerval* value,
                               struct astia_itimerval* old_value) {
    if (which != ASTIA_ITIMER_REAL)
        return -EINVAL;

    ++itimer_host_set_calls;

    if (old_value != NULL)
        fill_itimerval(old_value, remaining_usec, interval_usec);

    itimer_host_last_value_usec    = timeval_usec(&value->it_value);
    itimer_host_last_interval_usec = timeval_usec(&value->it_interval);

    if (itimer_host_last_value_usec == 0) {
        remaining_usec = 0;
        interval_usec  = 0;
    }
    else {
        remaining_usec = itimer_host_last_value_usec;
        interval_usec  = itimer_host_last_interval_usec;
    }

    return 0;
}

long __astia_process_getitimer(int which, struct astia_itimerval* value) {
    if (which != ASTIA_ITIMER_REAL)
        return -EINVAL;

    ++itimer_host_get_calls;

    fill_itimerval(value, remaining_usec, interval_usec);

    return 0;
}

void itimer_host_advance_usec(int64_t usec) {
    remaining_usec -= usec;
    if (remaining_usec < 0)
        remaining_usec = 0;
}

int itimer_host_fire(void) {
    if (remaining_usec <= 0)
        return 0;

    ++itimer_host_fires;

    if (interval_usec == 0)
        remaining_usec = 0;
    else
        remaining_usec = interval_usec;

    return 1;
}
