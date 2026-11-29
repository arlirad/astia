#define _POSIX_C_SOURCE 200809L

#include <sys/stat.h>
#include <sys/syscall.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static int fails;

extern long syscall(long number, ...);

#define CHECK(condition)                                                \
    do {                                                                \
        if (!(condition)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++fails;                                                    \
        }                                                               \
    } while (0)

static const char* const fifo      = "astia_mkfifo_test_fifo";
static const char* const directory = "astia_mkfifo_test_dir";
static const char* const entry     = "astia_mkfifo_test_dir/entry";

static void cleanup(void) {
    (void) chmod(directory, 0700);
    (void) unlink(fifo);
    (void) unlink(entry);
    (void) rmdir(directory);
}

static void check_creation(void) {
    struct stat status;

    CHECK(mkfifo(fifo, 0666) == 0);
    CHECK(stat(fifo, &status) == 0 && S_ISFIFO(status.st_mode));
    CHECK((status.st_mode & 07777) == 0640);

    errno = 0;

    CHECK(mkfifo(fifo, 0600) == -1 && errno == EEXIST);
}

static void check_round_trip(void) {
    struct stat status;

    char buffer[8] = {0};

    int reader = open(fifo, O_RDONLY | O_NONBLOCK);

    CHECK(reader >= 0);

    if (reader < 0)
        return;

    CHECK(fstat(reader, &status) == 0 && S_ISFIFO(status.st_mode));

    int writer = open(fifo, O_WRONLY);

    CHECK(writer >= 0);

    if (writer >= 0) {
        CHECK(write(writer, "fifo", 4) == 4);
        CHECK(close(writer) == 0);
    }

    CHECK(read(reader, buffer, sizeof buffer) == 4);
    CHECK(buffer[0] == 'f' && buffer[1] == 'i' && buffer[2] == 'f' && buffer[3] == 'o');
    CHECK(read(reader, buffer, sizeof buffer) == 0);
    CHECK(close(reader) == 0);
}

static void check_unwritable_directory(void) {
    CHECK(mkdir(directory, 0700) == 0);
    CHECK(chmod(directory, 0500) == 0);

    errno = 0;

    CHECK(mkfifo(entry, 0600) == -1 && errno == EACCES);

    CHECK(chmod(directory, 0700) == 0);
    CHECK(rmdir(directory) == 0);
}

int main(void) {
    cleanup();

    unsigned int previous = (unsigned int) syscall(SYS_umask, 0027);

    check_creation();
    check_round_trip();

    CHECK(unlink(fifo) == 0);

    if ((unsigned int) syscall(SYS_geteuid) != 0)
        check_unwritable_directory();

    (void) syscall(SYS_umask, previous);

    return fails != 0;
}
