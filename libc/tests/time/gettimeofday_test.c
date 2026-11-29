#include <sys/time.h>

#include <errno.h>
#include <stdio.h>

extern int __astia_time_host_clock_error;
extern int __astia_time_host_clock_id;

static int fails;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++fails;                                                    \
        }                                                               \
    } while (0)

int main(void) {
    struct timeval  value = {7, 8};
    struct timezone zone  = {1, 2};

    __astia_time_host_clock_error = 0;

    errno = 0;

    CHECK(gettimeofday(NULL, NULL) == 0);
    CHECK(__astia_time_host_clock_id == CLOCK_REALTIME);

    __astia_time_host_clock_id = -1;

    CHECK(gettimeofday(NULL, &zone) == 0);
    CHECK(__astia_time_host_clock_id == CLOCK_REALTIME);
    CHECK(zone.tz_minuteswest == 1 && zone.tz_dsttime == 2);

    errno = 0;

    CHECK(gettimeofday(&value, NULL) == 0);
    CHECK(value.tv_sec > 0);
    CHECK(value.tv_usec >= 0 && value.tv_usec < 1000000);

    value = (struct timeval){7, 8};

    CHECK(gettimeofday(&value, &zone) == 0);
    CHECK(value.tv_sec > 0);
    CHECK(value.tv_usec >= 0 && value.tv_usec < 1000000);
    CHECK(zone.tz_minuteswest == 1 && zone.tz_dsttime == 2);

    __astia_time_host_clock_error = -EFAULT;

    value = (struct timeval){7, 8};

    /* A clock failure is reported and never masked by a null timeval; the
     * caller's buffer stays untouched. */
    errno = 0;

    CHECK(gettimeofday(NULL, NULL) == -1 && errno == EFAULT);

    errno = 0;

    CHECK(gettimeofday(&value, NULL) == -1 && errno == EFAULT);
    CHECK(value.tv_sec == 7 && value.tv_usec == 8);

    __astia_time_host_clock_error = 0;

    puts("gettimeofday tests ok");

    return fails != 0;
}
