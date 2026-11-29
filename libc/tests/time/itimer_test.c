#include <sys/time.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern int     itimer_host_set_calls;
extern int     itimer_host_get_calls;
extern int     itimer_host_alarm_calls;
extern int     itimer_host_fires;
extern int64_t itimer_host_last_value_usec;
extern int64_t itimer_host_last_interval_usec;

void itimer_host_advance_usec(int64_t usec);
int  itimer_host_fire(void);

static int fails;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++fails;                                                    \
        }                                                               \
    } while (0)

static int64_t usec(const struct timeval* value) {
    return (int64_t) value->tv_sec * 1000000 + value->tv_usec;
}

static void arm(struct itimerval* value, int64_t interval, int64_t remaining) {
    memset(value, 0, sizeof(*value));

    value->it_interval.tv_sec  = interval / 1000000;
    value->it_interval.tv_usec = interval % 1000000;
    value->it_value.tv_sec     = remaining / 1000000;
    value->it_value.tv_usec    = remaining % 1000000;
}

int main(void) {
    struct itimerval value;
    struct itimerval old;
    struct itimerval current;

    arm(&value, 0, 0);

    errno = 0;

    CHECK(setitimer(ITIMER_VIRTUAL, &value, &old) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(setitimer(ITIMER_PROF, &value, &old) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(getitimer(ITIMER_VIRTUAL, &current) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(getitimer(ITIMER_PROF, &current) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(setitimer(ITIMER_REAL, NULL, NULL) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(getitimer(ITIMER_REAL, NULL) == -1 && errno == EINVAL);

    arm(&value, 0, 0);

    value.it_value.tv_usec = 1000000;
    errno                  = 0;

    CHECK(setitimer(ITIMER_REAL, &value, NULL) == -1 && errno == EINVAL);

    arm(&value, 0, 0);

    value.it_interval.tv_usec = 1000000;
    errno                     = 0;

    CHECK(setitimer(ITIMER_REAL, &value, NULL) == -1 && errno == EINVAL);

    arm(&value, 0, -1);

    errno = 0;

    CHECK(setitimer(ITIMER_REAL, &value, NULL) == -1 && errno == EINVAL);

    arm(&value, 0, 0);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 0 && usec(&current.it_interval) == 0);

    arm(&value, 0, 0);
    CHECK(setitimer(ITIMER_REAL, &value, &old) == 0);
    CHECK(usec(&old.it_value) == 0 && usec(&old.it_interval) == 0);

    arm(&value, 0, 30000);
    CHECK(setitimer(ITIMER_REAL, &value, &old) == 0);
    CHECK(usec(&old.it_value) == 0 && usec(&old.it_interval) == 0);
    CHECK(itimer_host_last_value_usec == 30000);
    CHECK(itimer_host_last_interval_usec == 0);

    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 30000);
    CHECK(usec(&current.it_interval) == 0);

    CHECK(itimer_host_fire() == 1);
    CHECK(itimer_host_fires == 1);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 0 && usec(&current.it_interval) == 0);
    CHECK(itimer_host_fire() == 0);
    CHECK(itimer_host_fires == 1);

    arm(&value, 10000, 10000);
    CHECK(setitimer(ITIMER_REAL, &value, NULL) == 0);
    CHECK(itimer_host_last_value_usec == 10000);
    CHECK(itimer_host_last_interval_usec == 10000);

    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 10000);
    CHECK(usec(&current.it_interval) == 10000);

    CHECK(itimer_host_fire() == 1);
    CHECK(itimer_host_fires == 2);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 10000);
    CHECK(usec(&current.it_interval) == 10000);

    CHECK(itimer_host_fire() == 1);
    CHECK(itimer_host_fire() == 1);
    CHECK(itimer_host_fires == 4);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 10000);

    arm(&value, 0, 0);
    CHECK(setitimer(ITIMER_REAL, &value, &old) == 0);
    CHECK(usec(&old.it_value) == 10000 && usec(&old.it_interval) == 10000);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 0 && usec(&current.it_interval) == 0);
    CHECK(itimer_host_fire() == 0);

    arm(&value, 0, 100000);
    CHECK(setitimer(ITIMER_REAL, &value, NULL) == 0);
    itimer_host_advance_usec(40000);
    arm(&value, 20000, 50000);
    CHECK(setitimer(ITIMER_REAL, &value, &old) == 0);
    CHECK(usec(&old.it_value) == 60000);
    CHECK(usec(&old.it_interval) == 0);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 50000);
    CHECK(usec(&current.it_interval) == 20000);

    arm(&value, 40000, 100000);
    CHECK(setitimer(ITIMER_REAL, &value, NULL) == 0);
    itimer_host_advance_usec(25000);
    arm(&value, 0, 0);
    CHECK(setitimer(ITIMER_REAL, &value, &old) == 0);
    CHECK(usec(&old.it_value) == 75000);
    CHECK(usec(&old.it_interval) == 40000);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 0 && usec(&current.it_interval) == 0);

    arm(&value, 10000, 70000);
    CHECK(setitimer(ITIMER_REAL, &value, NULL) == 0);
    CHECK(alarm(2) == 1);
    CHECK(itimer_host_alarm_calls == 1);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 2000000);
    CHECK(usec(&current.it_interval) == 0);
    CHECK(alarm(0) == 2);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 0 && usec(&current.it_interval) == 0);

    arm(&value, 0, 80000);
    CHECK(setitimer(ITIMER_REAL, &value, NULL) == 0);
    CHECK(alarm(0) == 1);
    CHECK(getitimer(ITIMER_REAL, &current) == 0);
    CHECK(usec(&current.it_value) == 0 && usec(&current.it_interval) == 0);

    CHECK(itimer_host_set_calls > 0);
    CHECK(itimer_host_get_calls > 0);

    if (fails != 0)
        return 1;

    puts("setitimer tests ok");

    return 0;
}
