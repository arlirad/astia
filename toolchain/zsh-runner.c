#include <sys/wait.h>

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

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
    const int daemond = start_daemond();

    /* Monitor mode off: a parked AIO console read is resumed in another
     * process's context, so zsh's foreground pgrp check would fail and the
     * read would return EIO.  Keep the shell in the inherited process group
     * until the AIO context is fixed. */
    char* argv[] = {(char*) "/bin/zsh", (char*) "-f", (char*) "-i", (char*) "+m", NULL};
    char* envp[] = {(char*) "HOME=/", (char*) "PATH=/bin", (char*) "TERM=xterm", NULL};

    const int child = spawnve("/bin/zsh", argv, envp);
    if (child < 0)
        return 10;

    int status = 0;

    if (waitpid(child, &status, 0) != child)
        return 11;

    if (daemond > 0) {
        (void) kill(daemond, SIGTERM);

        int daemon_status = 0;

        while (waitpid(daemond, &daemon_status, 0) < 0 && errno == EINTR) {
        }
    }

    return status;
}
