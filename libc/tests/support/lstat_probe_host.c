#include <stdint.h>
#include <string.h>

extern long __astia_host_fio_lstat(const char* path, void* out, uint32_t length);

enum probe_mode {
    PROBE_PASS,
    PROBE_ERROR,
    PROBE_OCCUPIED,
};

static enum probe_mode probe_mode;
static int             probe_error;
static int             probe_remaining;

static void arm_probe(enum probe_mode mode, int error, int attempts) {
    probe_mode      = mode;
    probe_error     = error;
    probe_remaining = attempts;
}

void __astia_test_lstat_fail(int error, int attempts) {
    arm_probe(PROBE_ERROR, error, attempts);
}

void __astia_test_lstat_occupied(int attempts) {
    arm_probe(PROBE_OCCUPIED, 0, attempts);
}

void __astia_test_lstat_clear(void) {
    arm_probe(PROBE_PASS, 0, 0);
}

int __astia_test_lstat_remaining(void) {
    return probe_remaining;
}

long __astia_fio_lstat(const char* path, void* out, uint32_t length) {
    if (probe_remaining > 0) {
        --probe_remaining;

        if (probe_mode == PROBE_ERROR)
            return -probe_error;

        memset(out, 0, length);

        return 0;
    }

    return __astia_host_fio_lstat(path, out, length);
}
