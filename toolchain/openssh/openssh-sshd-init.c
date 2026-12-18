/*
 * Test-only OpenSSH server init.
 *
 * Configures the RTL8139 interface for QEMU user-mode networking, validates
 * the shipped sshd configuration, and then replaces itself with sshd.  The
 * kernel runs this program as /sbin/init only in the dedicated sshd test
 * initrd; normal Astia images never install it.
 */

#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define TEST_ADDRESS "10.0.2.15"
#define TEST_NETMASK "255.255.255.0"
#define TEST_INTERFACE "eth0"
#define LOOPBACK_INTERFACE "lo"
#define LOOPBACK_ADDRESS "127.0.0.1"
#define LOOPBACK_NETMASK "255.0.0.0"

static void hand_over_test_key(void) {
    struct passwd* account = getpwnam("user");

    if (account == NULL)
        return;

    // The initrd root is read-only and packs the key root-owned 0600, while a
    // nested ssh in the loopback test runs as the unprivileged test user.
    // Back /tmp with tmpfs so a readable copy can be published there.
    (void) mount("tmpfs", "/tmp", NULL);

    FILE* source = fopen("/etc/ssh/test_client_key", "r");

    if (source == NULL)
        return;

    FILE* target = fopen("/tmp/test_client_key", "w");

    if (target == NULL) {
        fclose(source);

        return;
    }

    char   buffer[512];
    size_t count;

    while ((count = fread(buffer, 1, sizeof buffer, source)) > 0)
        (void) fwrite(buffer, 1, count, target);

    fclose(source);
    fclose(target);

    (void) chmod("/tmp/test_client_key", 0600);
    (void) chown("/tmp/test_client_key", account->pw_uid, account->pw_gid);
}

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
        perror("openssh-sshd-init: socket");

        return -1;
    }

    if (set_address(fd, TEST_INTERFACE, SIOCSIFADDR, TEST_ADDRESS) < 0 ||
        set_address(fd, TEST_INTERFACE, SIOCSIFNETMASK, TEST_NETMASK) < 0) {
        perror("openssh-sshd-init: interface address");
        close(fd);

        return -1;
    }

    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, TEST_INTERFACE, IFNAMSIZ - 1);

    if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) {
        perror("openssh-sshd-init: interface flags");
        close(fd);

        return -1;
    }

    ifr.ifr_flags = (short) (ifr.ifr_flags | IFF_UP | IFF_RUNNING);

    if (ioctl(fd, SIOCSIFFLAGS, &ifr) < 0) {
        perror("openssh-sshd-init: interface up");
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
        perror("openssh-sshd-init: loopback socket");

        return -1;
    }

    if (set_address(fd, LOOPBACK_INTERFACE, SIOCSIFADDR, LOOPBACK_ADDRESS) < 0 ||
        set_address(fd, LOOPBACK_INTERFACE, SIOCSIFNETMASK, LOOPBACK_NETMASK) < 0) {
        perror("openssh-sshd-init: loopback address");
        close(fd);

        return -1;
    }

    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, LOOPBACK_INTERFACE, IFNAMSIZ - 1);

    if (ioctl(fd, SIOCGIFFLAGS, &ifr) < 0) {
        perror("openssh-sshd-init: loopback flags");
        close(fd);

        return -1;
    }

    ifr.ifr_flags = (short) (ifr.ifr_flags | IFF_UP | IFF_RUNNING);

    if (ioctl(fd, SIOCSIFFLAGS, &ifr) < 0) {
        perror("openssh-sshd-init: loopback up");
        close(fd);

        return -1;
    }

    close(fd);

    return 0;
}

static int run_command(char* const argv[]) {
    pid_t pid = fork();

    int status;

    if (pid < 0)
        return -1;

    if (pid == 0) {
        execve(argv[0], argv, environ);
        _exit(127);
    }

    if (waitpid(pid, &status, 0) < 0)
        return -1;

    return status;
}

int main(void) {
    hand_over_test_key();

    char* const test_argv[]   = {"/usr/sbin/sshd",       "-t", "-e", "-f",
                                 "/etc/ssh/sshd_config", NULL};
    char* const daemon_argv[] = {"/usr/sbin/sshd",       "-D", "-e", "-f",
                                 "/etc/ssh/sshd_config", NULL};

    int status;

    if (configure_interface() < 0)
        puts("openssh-sshd-init: interface setup skipped; using the kernel address");
    else
        puts("openssh-sshd-init: interface configured");

    if (configure_loopback() < 0)
        puts("openssh-sshd-init: loopback setup skipped");
    else
        puts("openssh-sshd-init: loopback ready");

    puts("openssh-sshd-init: network ready");

    puts("openssh-sshd-init: checking configuration");

    status = run_command(test_argv);

    if (status < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        printf("openssh-sshd-init: sshd -t failed status=%d\n", status);

        return 1;
    }

    puts("openssh-sshd-init: ready");
    execve(daemon_argv[0], daemon_argv, environ);
    perror("openssh-sshd-init: execve sshd");

    return 1;
}
