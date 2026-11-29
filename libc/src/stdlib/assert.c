#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>

static void assert_write_all(const char* text, size_t length) {
    while (length != 0) {
        long written = write(STDERR_FILENO, text, length);
        if (written < 0) {
            if (errno == EINTR)
                continue;

            return;
        }

        if (written == 0)
            return;

        text += (size_t) written;
        length -= (size_t) written;
    }
}

static void assert_write_string(const char* text) {
    size_t length = 0;

    while (text[length] != '\0') {
        ++length;
    }

    assert_write_all(text, length);
}

static void assert_write_line(int line) {
    char         digits[16];
    size_t       at = sizeof digits;
    unsigned int magnitude;

    magnitude = line < 0 ? 0u - (unsigned int) line : (unsigned int) line;

    do {
        digits[--at] = (char) ('0' + magnitude % 10u);
        magnitude /= 10u;
    } while (magnitude != 0);

    if (line < 0)
        digits[--at] = '-';

    assert_write_all(digits + at, sizeof digits - at);
}

void __astia_assert_fail(const char* expr, const char* file, int line, const char* func) {
    assert_write_string(file);
    assert_write_string(":");
    assert_write_line(line);
    assert_write_string(": assertion failed: ");
    assert_write_string(expr);
    assert_write_string(" (in ");
    assert_write_string(func);
    assert_write_string(")\n");

    abort();
}
