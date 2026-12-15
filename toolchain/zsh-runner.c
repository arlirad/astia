#include <sys/wait.h>

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static int run_mountd(void) {
    char* argv[] = {(char*) "/sbin/mountd", NULL};

    const int child = spawnve("/sbin/mountd", argv, NULL);
    if (child < 0) {
        fprintf(stderr, "init: cannot start /sbin/mountd: errno=%d\n", errno);

        return -1;
    }

    int status = 0;

    while (waitpid(child, &status, 0) < 0) {
        if (errno == EINTR)
            continue;

        return -1;
    }

    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int start_dbusd(void) {
    char* argv[] = {(char*) "/sbin/dbusd", (char*) "--config",
                    (char*) "/etc/dbusd/bus.yaml", NULL};

    const int child = spawnve("/sbin/dbusd", argv, NULL);
    if (child < 0) {
        fprintf(stderr, "init: cannot start /sbin/dbusd: errno=%d\n", errno);

        return -1;
    }

    return child;
}

static int start_daemond(void) {
    char* argv[] = {(char*) "/sbin/daemond", NULL};

    const int child = spawnve("/sbin/daemond", argv, NULL);
    if (child < 0) {
        fprintf(stderr, "init: cannot start /sbin/daemond: errno=%d\n", errno);

        return -1;
    }

    return child;
}

int main(void) {
    const int mountd = run_mountd();

    if (mountd != 0)
        fprintf(stderr, "init: mountd status=%d\n", mountd);

    const int dbusd   = start_dbusd();
    const int daemond = start_daemond();

    (void) dbusd;
    (void) daemond;

    /* The ttys are served by getty units, so init keeps reaping children
     * instead of starting a shell on the console. */
    for (;;) {
        int status = 0;

        if (waitpid(-1, &status, 0) < 0 && errno != EINTR)
            return 9;
    }
}
