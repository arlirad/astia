/*
 * Test-only curl init.
 *
 * Boots as PID 1, reads the URL from /etc/tls/url and exercises HTTPS twice:
 * once trusting the test CA, once trusting a different CA.  The first request
 * must succeed and return the expected body; the second must fail certificate
 * verification.  Results go to the serial console for the host runner.
 */

#include <sys/wait.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

    const int good_status = run(good);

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
