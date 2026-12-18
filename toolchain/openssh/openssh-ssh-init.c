/*
 * Test-only OpenSSH client init.
 *
 * Boots as PID 1 in the client guest, configures eth0 for QEMU user-mode
 * networking, reads the server address from /etc/ssh/target (written by
 * package-openssh-initrd.sh), runs the Astia ssh client against it with the
 * throwaway test key, and reports the result on the serial console.
 */

#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TEST_ADDRESS "10.0.2.15"
#define TEST_NETMASK "255.255.255.0"
#define TEST_INTERFACE "eth0"
#define LOOPBACK_INTERFACE "lo"
#define LOOPBACK_ADDRESS "127.0.0.1"
#define LOOPBACK_NETMASK "255.0.0.0"

static int set_address(int fd, const char* name, unsigned long request,
                       const char* address) {
    struct ifreq        ifr;
    struct sockaddr_in* sin = (struct sockaddr_in*) &ifr.ifr_addr;

    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);

    sin->sin_family = AF_INET;

    if (inet_pton(AF_INET, address, &sin->sin_addr) != 1)
        return -1;

    return ioctl(fd, request, &ifr);
}

static int configure_interface(void) {
    struct ifreq ifr;

    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd < 0) {
        perror("openssh-ssh-init: socket");

        return -1;
    }

    if (set_address(fd, TEST_INTERFACE, SIOCSIFADDR, TEST_ADDRESS) < 0 ||
        set_address(fd, TEST_INTERFACE, SIOCSIFNETMASK, TEST_NETMASK) < 0) {
        perror("openssh-ssh-init: interface address");
        close(fd);

        return -1;
    }

    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, TEST_INTERFACE, IFNAMSIZ - 1);

    if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) {
        perror("openssh-ssh-init: interface flags");
        close(fd);

        return -1;
    }

    ifr.ifr_flags = (short) (ifr.ifr_flags | IFF_UP | IFF_RUNNING);

    if (ioctl(fd, SIOCSIFFLAGS, &ifr) < 0) {
        perror("openssh-ssh-init: interface up");
        close(fd);

        return -1;
    }

    close(fd);

    return 0;
}

static int configure_loopback(void) {
    struct ifreq ifr;

    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd < 0) {
        perror("openssh-ssh-init: loopback socket");

        return -1;
    }

    if (set_address(fd, LOOPBACK_INTERFACE, SIOCSIFADDR, LOOPBACK_ADDRESS) < 0 ||
        set_address(fd, LOOPBACK_INTERFACE, SIOCSIFNETMASK, LOOPBACK_NETMASK) < 0) {
        perror("openssh-ssh-init: loopback address");
        close(fd);

        return -1;
    }

    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, LOOPBACK_INTERFACE, IFNAMSIZ - 1);

    if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) {
        perror("openssh-ssh-init: loopback flags");
        close(fd);

        return -1;
    }

    ifr.ifr_flags = (short) (ifr.ifr_flags | IFF_UP | IFF_RUNNING);

    if (ioctl(fd, SIOCSIFFLAGS, &ifr) < 0) {
        perror("openssh-ssh-init: loopback up");
        close(fd);

        return -1;
    }

    close(fd);

    return 0;
}

static int read_target(char* host, char* port) {
    FILE* file = fopen("/etc/ssh/target", "r");
    if (file == NULL)
        return -1;

    const int fields = fscanf(file, "%63s %15s", host, port);

    fclose(file);

    return fields == 2 ? 0 : -1;
}

int main(void) {
    if (configure_interface() < 0) {
        puts("openssh-ssh-init: interface setup skipped; using the kernel address");
    }
    else {
        puts("openssh-ssh-init: interface configured");
    }

    if (configure_loopback() < 0)
        puts("openssh-ssh-init: loopback setup skipped");
    else
        puts("openssh-ssh-init: loopback ready");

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
