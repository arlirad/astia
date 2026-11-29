/*
 * Test-only OpenSSH client init.
 *
 * Boots as PID 1 in the client guest, reads the server address from
 * /etc/ssh/target (written by package-openssh-initrd.sh), runs the Astia ssh
 * client against it with the throwaway test key, and reports the result on
 * the serial console.  The kernel's ip module already assigned the guest
 * address, so no interface configuration happens here.
 */

#include <sys/wait.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int read_target(char* host, char* port) {
    FILE* file = fopen("/etc/ssh/target", "r");
    if (file == NULL)
        return -1;

    const int fields = fscanf(file, "%63s %15s", host, port);

    fclose(file);

    return fields == 2 ? 0 : -1;
}

int main(void) {
    char host[64] = "10.0.2.2";
    char port[16] = "22";

    if (read_target(host, port) < 0)
        fprintf(stderr, "openssh-ssh-init: no /etc/ssh/target; using %s:%s\n", host,
                port);

    char destination[96];

    if ((size_t) snprintf(destination, sizeof destination, "user@%s", host) >=
        sizeof destination) {
        puts("openssh-ssh-init: destination too long");

        return 1;
    }

    char* const argv[] = {
        "/usr/bin/ssh",
        "-vv",
        "-T",
        "-p",
        port,
        "-F",
        "/dev/null",
        "-i",
        "/etc/ssh/test_client_key",
        "-o",
        "IdentitiesOnly=yes",
        "-o",
        "BatchMode=yes",
        "-o",
        "StrictHostKeyChecking=no",
        "-o",
        "UserKnownHostsFile=/dev/null",
        "-o",
        "PreferredAuthentications=publickey",
        "-o",
        "ConnectTimeout=15",
        destination,
        "echo astia-lan-ssh-ok",
        NULL,
    };

    printf("openssh-ssh-init: connecting to %s port %s\n", host, port);

    const pid_t pid = fork();
    if (pid < 0) {
        perror("openssh-ssh-init: fork");

        return 1;
    }

    if (pid == 0) {
        execve(argv[0], argv, environ);
        perror("openssh-ssh-init: execve ssh");

        _exit(127);
    }

    int status;

    if (waitpid(pid, &status, 0) < 0) {
        perror("openssh-ssh-init: waitpid");

        return 1;
    }

    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        puts("openssh-ssh-init: ok");

        return 0;
    }

    printf("openssh-ssh-init: failed status=%d\n", status);

    return 1;
}
