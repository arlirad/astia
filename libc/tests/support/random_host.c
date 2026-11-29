#define _GNU_SOURCE

#include <sys/syscall.h>
#include <sys/types.h>

extern long syscall(long number, ...);

enum { HOST_GETRANDOM_MAX = 1024 * 1024, HOST_GETRANDOM_CHUNK = 64 * 1024 };

ssize_t getrandom(void* buffer, size_t length, unsigned flags) {
    if (flags != 0 || length > HOST_GETRANDOM_MAX)
        return -1;

    const size_t chunk = length < HOST_GETRANDOM_CHUNK ? length : HOST_GETRANDOM_CHUNK;

    return (ssize_t) syscall(SYS_getrandom, buffer, chunk, 0);
}
