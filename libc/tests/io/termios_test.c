#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static int failures;

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static void check_speed_setters(void) {
    static const speed_t supported_speeds[] = {
        B0,    B50,   B75,   B110,  B134,  B150,   B200,   B300,   B600,
        B1200, B1800, B2400, B4800, B9600, B19200, B38400, B57600, B115200,
    };

    struct termios value;

    for (size_t i = 0; i < sizeof(supported_speeds) / sizeof(supported_speeds[0]); ++i) {
        memset(&value, 0xa5, sizeof(value));

        errno = 0;

        CHECK(cfsetispeed(&value, supported_speeds[i]) == 0);
        CHECK(cfgetispeed(&value) == supported_speeds[i]);
        CHECK(cfsetospeed(&value, supported_speeds[i]) == 0);
        CHECK(cfgetospeed(&value) == supported_speeds[i]);
        CHECK(errno == 0);
    }

    value.c_ispeed = B9600;
    value.c_ospeed = B9600;
    errno          = 0;

    CHECK(cfsetispeed(&value, (speed_t) 12345) == -1 && errno == EINVAL);
    CHECK(cfgetispeed(&value) == B9600);

    errno = 0;

    CHECK(cfsetospeed(&value, (speed_t) 12345) == -1 && errno == EINVAL);
    CHECK(cfgetospeed(&value) == B9600);

    errno = 0;

    CHECK(cfsetispeed(NULL, B9600) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(cfsetospeed(NULL, B9600) == -1 && errno == EINVAL);
}

static int open_pty_pair(int* master, int* slave) {
    char name[64];

    *master = posix_openpt(O_RDWR | O_NOCTTY);

    if (*master < 0 || grantpt(*master) != 0 || unlockpt(*master) != 0 ||
        ptsname_r(*master, name, sizeof name) != 0)
        return -1;

    *slave = open(name, O_RDWR | O_NOCTTY);

    return *slave < 0 ? -1 : 0;
}

int main(void) {
    struct termios value = {0};

    int master   = -1;
    int slave    = -1;
    int null_fd  = open("/dev/null", O_RDONLY);
    int have_pty = open_pty_pair(&master, &slave) == 0;

    check_speed_setters();

    CHECK(null_fd >= 0);

    errno = 0;

    CHECK(isatty(null_fd) == 0 && errno == ENOTTY);

    errno = 0;

    CHECK(tcflush(null_fd, TCIFLUSH) == -1 && errno == ENOTTY);

    errno = 0;

    CHECK(ioctl(null_fd, 0xdeadbeefUL, NULL) == -1 && errno == ENOTTY);

    errno = 0;

    CHECK(tcflush(null_fd, 99) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(isatty(-1) == 0 && errno == EBADF);

    errno = 0;

    CHECK(tcflush(-1, TCIFLUSH) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcflush(-1, 99) == -1 && errno == EBADF);

    errno = 0;

    CHECK(ioctl(-1, TCFLSH, NULL) == -1 && errno == EBADF);

    errno = 0;

    CHECK(ioctl(-1, 0xdeadbeefUL, NULL) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcgetattr(-1, &value) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcsetattr(-1, TCSANOW, &value) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcsetattr(null_fd, 99, &value) == -1 && errno == EINVAL);

    errno = 0;

    CHECK(tcsendbreak(null_fd, 0) == -1 && errno == ENOTTY);

    errno = 0;

    CHECK(tcdrain(null_fd) == -1 && errno == ENOTTY);

    errno = 0;

    CHECK(tcflow(null_fd, TCOOFF) == -1 && errno == ENOTTY);

    errno = 0;

    CHECK(tcsendbreak(-1, 0) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcdrain(-1) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcflow(-1, TCOOFF) == -1 && errno == EBADF);

    errno = 0;

    CHECK(tcflow(-1, 99) == -1 && errno == EBADF);

    if (have_pty) {
        errno = 0;

        CHECK(isatty(slave) == 1);

        errno = 0;

        CHECK(tcflush(slave, TCIFLUSH) == 0);

        errno = 0;

        CHECK(tcflush(slave, TCOFLUSH) == 0);

        errno = 0;

        CHECK(tcflush(slave, TCIOFLUSH) == 0);

        errno = 0;

        CHECK(tcflush(slave, 99) == -1 && errno == EINVAL);

        errno = 0;

        CHECK(ioctl(slave, TCFLSH, NULL) == -1 && errno == EFAULT);

        errno = 0;

        CHECK(isatty(-1) == 0 && errno == EBADF);

        errno = 0;

        CHECK(tcdrain(slave) == 0);

        char drained[8] = {0};

        CHECK(write(slave, "drain", 5) == 5);
        CHECK(tcdrain(slave) == 0);
        CHECK(read(master, drained, sizeof drained) == 5);
        CHECK(memcmp(drained, "drain", 5) == 0);

        errno = 0;

        CHECK(tcflow(slave, TCOOFF) == 0);
        CHECK(tcflow(slave, TCOON) == 0);
        CHECK(tcflow(slave, TCIOFF) == 0);
        CHECK(tcflow(slave, TCION) == 0);

        errno = 0;

        CHECK(tcflow(slave, 99) == -1 && errno == EINVAL);

        errno = 0;

        CHECK(tcflow(slave, -1) == -1 && errno == EINVAL);

        errno = 0;

        CHECK(tcsendbreak(slave, 0) == -1 && errno == ENOTSUP);

        errno = 0;

        CHECK(tcsendbreak(slave, 5) == -1 && errno == ENOTSUP);

        CHECK(write(slave, "ok", 2) == 2);

        char intact[4] = {0};

        CHECK(read(master, intact, sizeof intact) == 2);
        CHECK(memcmp(intact, "ok", 2) == 0);

        if (close(slave) != 0 || close(master) != 0)
            ++failures;
    }
    else {
        printf("SKIP host pty: %s\n", strerror(errno));
    }

    if (close(null_fd) != 0)
        ++failures;

    return failures != 0;
}
