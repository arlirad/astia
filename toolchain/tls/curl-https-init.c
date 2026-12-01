/*
 * Test-only curl init.
 *
 * Boots as PID 1, reads the URL from /etc/tls/url and exercises HTTPS twice:
 * once trusting the test CA, once trusting a different CA.  The first request
 * must succeed and return the expected body; the second must fail certificate
 * verification.  Results go to the serial console for the host runner.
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

static int set_address(int fd, unsigned long request, const char* text) {
    struct ifreq        request_value;
    struct sockaddr_in* address = (struct sockaddr_in*) &request_value.ifr_addr;

    memset(&request_value, 0, sizeof request_value);
    strncpy(request_value.ifr_name, TEST_INTERFACE, IFNAMSIZ - 1);

    address->sin_family = AF_INET;

    if (inet_pton(AF_INET, text, &address->sin_addr) != 1)
        return -1;

    return ioctl(fd, request, &request_value);
}

static int configure_interface(void) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return -1;

    struct ifreq flags;

    memset(&flags, 0, sizeof flags);
    strncpy(flags.ifr_name, TEST_INTERFACE, IFNAMSIZ - 1);

    /* Bring the link up before assigning the address, the order netctl uses:
       the address then installs the subnet route on an interface that is
       already running. */
    int rc = ioctl(fd, SIOCGIFFLAGS, &flags);
    if (rc == 0) {
        flags.ifr_flags = (short) (flags.ifr_flags | IFF_UP | IFF_RUNNING);
        rc              = (int) ioctl(fd, SIOCSIFFLAGS, &flags);
    }

    if (rc == 0)
        rc = set_address(fd, SIOCSIFADDR, TEST_ADDRESS);

    if (rc == 0)
        rc = set_address(fd, SIOCSIFNETMASK, TEST_NETMASK);

    close(fd);

    return rc;
}

static int read_url(char* url, size_t size) {
    FILE* file = fopen("/etc/tls/url", "r");
    if (file == NULL)
        return -1;

    const int fields = fscanf(file, "%255s", url);

    fclose(file);

    return fields == 1 ? 0 : -1;
}

static int run(char* const argv[]) {
    const pid_t pid = fork();
    if (pid < 0)
        return -1;

    if (pid == 0) {
        execv(argv[0], argv);
        perror("tls-curl-init: execv");
        _exit(127);
    }

    int status = 0;

    if (waitpid(pid, &status, 0) < 0)
        return -1;

    if (WIFEXITED(status))
        return WEXITSTATUS(status);

    return -1;
}

static int body_matches(const char* path) {
    char body[64];

    FILE* file = fopen(path, "r");

    size_t got;

    if (file == NULL)
        return 0;

    got = fread(body, 1, sizeof body - 1, file);

    fclose(file);

    body[got] = '\0';

    return strcmp(body, "astia-tls-ok\n") == 0;
}

int main(void) {
    if (configure_interface() < 0)
        puts("tls-curl-init: interface configuration failed");

    char url[256];

    if (read_url(url, sizeof url) < 0) {
        puts("tls-curl-init: no /etc/tls/url");

        return 1;
    }

    printf("tls-curl-init: fetching %s\n", url);

    /* No --cacert: the build's default CA file must be the trust store. */
    char* const good[] = {
        "/bin/curl", "-fsS", "--max-time", "30", "-o", "/tmp/tls-body", url, NULL,
    };

    /* The rtl8139 link needs a moment after the driver brings the interface
       up: the first ARP for the gateway can be lost, and connect() then fails
       with EHOSTUNREACH.  Retry the trusted request instead of failing the
       boot on that race. */
    int good_status = 0;

    for (int attempt = 0; attempt < 15; ++attempt) {
        good_status = run(good);
        if (good_status == 0)
            break;

        sleep(1);
    }

    if (good_status != 0) {
        printf("tls-curl-init: trusted request failed with %d\n", good_status);

        return 1;
    }

    if (!body_matches("/tmp/tls-body")) {
        puts("tls-curl-init: unexpected response body");

        return 1;
    }

    char* const bad[] = {
        "/bin/curl", "-fsS",      "--max-time", "30", "--cacert", "/etc/tls/wrong-ca.pem",
        "-o",        "/dev/null", url,          NULL,
    };

    const int bad_status = run(bad);

    if (bad_status == 0) {
        puts("tls-curl-init: request with an untrusted CA succeeded");

        return 1;
    }

    printf("tls-curl-init: untrusted CA rejected with %d\n", bad_status);
    puts("tls-curl-init: ok");

    return 0;
}
