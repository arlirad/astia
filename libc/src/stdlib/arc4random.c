#include <sys/random.h>

#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

enum { ARC4RANDOM_CHUNK = 1024 * 1024 };

void arc4random_buf(void* buffer, size_t length) {
    unsigned char* out = buffer;

    while (length != 0) {
        const size_t  chunk = length < ARC4RANDOM_CHUNK ? length : ARC4RANDOM_CHUNK;
        const ssize_t count = getrandom(out, chunk, 0);

        if (count <= 0)
            abort();

        out += (size_t) count;
        length -= (size_t) count;
    }
}

uint32_t arc4random(void) {
    uint32_t value = 0;

    arc4random_buf(&value, sizeof value);

    return value;
}

uint32_t arc4random_uniform(uint32_t upper_bound) {
    if (upper_bound < 2)
        return 0;

    const uint32_t minimum = (uint32_t) (-upper_bound) % upper_bound;

    for (;;) {
        const uint32_t value = arc4random();
        if (value >= minimum)
            return value % upper_bound;
    }
}
