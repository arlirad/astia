#include "internal/strerror_table.h"

#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static int fails;

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            fails++;                                               \
        }                                                          \
    } while (0)

static void test_mem(void) {
    char a[16];
    char b[16];
    char c[16];

    const char* h = "hello";

    memset(a, 0xAB, sizeof a);
    CHECK((unsigned char) a[0] == 0xAB && (unsigned char) a[15] == 0xAB);

    memcpy(a, "hello", 6); /* includes the terminator */
    CHECK(strcmp(a, "hello") == 0);
    CHECK(memcmp(a, "hello", 6) == 0);
    CHECK(memcmp("abc", "abd", 3) < 0);
    CHECK(memcmp("abd", "abc", 3) > 0);
    CHECK(memcmp("abc", "ab", 3) > 0); /* 'c' vs terminator */
    CHECK(memcmp("abc", "abc", 0) == 0);

    strcpy(b, "abcdefgh");
    memmove(b + 2, b, 6); /* overlapping, forward */
    CHECK(strcmp(b, "ababcdef") == 0);
    memmove(b, b + 2, 6); /* overlapping, backward */
    CHECK(strncmp(b, "abcdef", 6) == 0);

    strcpy(c, "xyz");
    memmove(c + 1, c, 4); /* shifts the NUL too */
    CHECK(strcmp(c, "xxyz") == 0);

    CHECK(memchr(h, 'l', 5) != NULL);
    CHECK(memchr(h, 'z', 5) == NULL);
    CHECK(memchr(h, '\0', 6) != NULL); /* terminator is findable */
    CHECK(memchr(h, 'x', 0) == NULL);
}

static void test_cstrings(void) {
    char d[16];

    const char* s = "abcabc";
    const char* hit;

    CHECK(strlen("") == 0);
    CHECK(strlen("hello") == 5);
    CHECK(strnlen("hello", 3) == 3);
    CHECK(strnlen("hi", 10) == 2);
    CHECK(strnlen("", 5) == 0);

    CHECK(strcmp("abc", "abc") == 0);
    CHECK(strcmp("abc", "abd") < 0);
    CHECK(strcmp("abd", "abc") > 0);
    CHECK(strcmp("ab", "abc") < 0);
    CHECK(strcmp("abc", "ab") > 0);
    /* byte-wise comparison must be unsigned: 0x80 > 0x01 */
    CHECK(strcmp("\x80", "\x01") > 0);

    CHECK(strncmp("abc", "abd", 2) == 0);
    CHECK(strncmp("abc", "abd", 3) < 0);
    CHECK(strncmp("abc", "abc", 10) == 0);
    CHECK(strncmp("abc", "x", 0) == 0);

    strcpy(d, "abc");
    strcat(d, "def");
    CHECK(strcmp(d, "abcdef") == 0);
    strcat(d, "");
    CHECK(strcmp(d, "abcdef") == 0);

    memset(d, '?', sizeof d);
    strncpy(d, "ab", 5); /* pads with terminators */
    CHECK(d[0] == 'a' && d[1] == 'b' && d[2] == 0 && d[3] == 0 && d[4] == 0);

    memset(d, '?', sizeof d);

    { /* variable length: the non-terminating copy is the point of the
         test, and gcc's -Wstringop-truncation would flag the constant */

        volatile size_t three = 3;

        strncpy(d, "abcdef", three);
    }

    CHECK(d[0] == 'a' && d[1] == 'b' && d[2] == 'c' && d[3] == '?');

    CHECK(strchr(s, 'b') == s + 1);
    CHECK(strchr(s, 'z') == NULL);
    CHECK(strchr(s, '\0') == s + 6); /* terminator itself */
    CHECK(strrchr(s, 'b') == s + 4);
    CHECK(strrchr(s, 'a') == s + 3);
    CHECK(strrchr(s, 'z') == NULL);

    hit = strstr("hello world", "wor");

    CHECK(hit != NULL && strcmp(hit, "world") == 0);
    CHECK(strstr("hello", "xyz") == NULL);
    CHECK(strstr(s, "") == s); /* empty needle: the haystack */

    hit = strstr("hello", "hello"); /* full match at offset 0 */

    CHECK(hit != NULL && strcmp(hit, "hello") == 0);
    CHECK(strstr("hello", "lo") != NULL);
    CHECK(strstr("ababab", "bab") != NULL);
    CHECK(strstr("aaa", "aab") == NULL); /* near-miss backtracking */

    CHECK(strspn("   abc", " ") == 3);
    CHECK(strspn("abc", " ") == 0);
    CHECK(strspn("", "abc") == 0);
    CHECK(strcspn("abc", "xyz") == 3);
    CHECK(strcspn("ab cd", " ") == 2);
    CHECK(strcspn("abc", "") == 3);

    hit = strpbrk("abc", "cx");

    CHECK(hit != NULL && *hit == 'c');
    CHECK(strpbrk("abc", "xyz") == NULL);
}

static void test_strtok(void) {
    char t[] = ",,a,b,,c,";

    /* leading and repeated delimiters are skipped; empty fields vanish */
    CHECK(strcmp(strtok(t, ","), "a") == 0);
    CHECK(strcmp(strtok(NULL, ","), "b") == 0);
    CHECK(strcmp(strtok(NULL, ","), "c") == 0);
    CHECK(strtok(NULL, ",") == NULL);
    CHECK(strtok(NULL, ",") == NULL); /* stays exhausted */
}

static void test_strings_aliases(void) {
    char buffer[8] = "abc";

    const char* value = "abc";

    CHECK(bcmp(buffer, "abc", 3) == 0);
    bcopy("xyz", buffer, 4);
    CHECK(strcmp(buffer, "xyz") == 0);
    bzero(buffer, sizeof buffer);
    CHECK(buffer[0] == 0 && buffer[7] == 0);
    CHECK(ffs(0) == 0 && ffs(1) == 1 && ffs(0x10) == 5);
    CHECK(index(value, 'b') == value + 1);
    CHECK(rindex("abca", 'a') != NULL && rindex("abca", 'a')[1] == '\0');
}

static void test_strerror(void) {
    CHECK(strerror(ENOENT) != NULL);
    CHECK(strcmp(strerror(ENOENT), "No such file or directory") == 0);
    CHECK(strcmp(strerror(ERANGE), "Numerical result out of range") == 0);
    CHECK(strcmp(strerror(EDOM), "Numerical argument out of domain") == 0);
    CHECK(strcmp(strerror(ENOTTY), "Inappropriate ioctl for device") == 0);
    CHECK(strcmp(strerror(0), "Success") == 0);
    CHECK(strcmp(strerror(123456), "Unknown error") == 0);
    CHECK(strerror(123456) == strerror(123456));
    CHECK(strcmp(strerror(INT_MAX), "Unknown error") == 0);
    CHECK(strerror(INT_MAX) != NULL);

    CHECK(strcmp(strerror(E2BIG), "Argument list too long") == 0);
    CHECK(strcmp(strerror(ENOEXEC), "Exec format error") == 0);
    CHECK(strcmp(strerror(EFAULT), "Bad address") == 0);
    CHECK(strcmp(strerror(EBUSY), "Device or resource busy") == 0);
    CHECK(strcmp(strerror(EXDEV), "Invalid cross-device link") == 0);
    CHECK(strcmp(strerror(ENFILE), "Too many open files in system") == 0);
    CHECK(strcmp(strerror(EFBIG), "File too large") == 0);
    CHECK(strcmp(strerror(ESPIPE), "Illegal seek") == 0);
    CHECK(strcmp(strerror(EROFS), "Read-only file system") == 0);
    CHECK(strcmp(strerror(EMLINK), "Too many links") == 0);
    CHECK(strcmp(strerror(EDEADLK), "Resource deadlock avoided") == 0);
    CHECK(strcmp(strerror(ENAMETOOLONG), "File name too long") == 0);
    CHECK(strcmp(strerror(ENOTEMPTY), "Directory not empty") == 0);
    CHECK(strcmp(strerror(ELOOP), "Too many levels of symbolic links") == 0);
    CHECK(strcmp(strerror(EOVERFLOW), "Value too large for defined data type") == 0);
    CHECK(strcmp(strerror(ECONNREFUSED), "Connection refused") == 0);
    CHECK(strcmp(strerror(EADDRINUSE), "Address already in use") == 0);
    CHECK(strcmp(strerror(ENETUNREACH), "Network is unreachable") == 0);
    CHECK(strcmp(strerror(EPROTONOSUPPORT), "Protocol not supported") == 0);
    CHECK(strcmp(strerror(ENOTSUP), "Operation not supported") == 0);
    CHECK(strcmp(strerror(EWOULDBLOCK), strerror(EAGAIN)) == 0);
    CHECK(strcmp(strerror(EOPNOTSUPP), strerror(ENOTSUP)) == 0);
}

static void test_strerror_all_errnos(void) {
    static const struct {
        int         code;
        const char* message;
    } expected[] = {
#define ASTIA_STRERROR_EXPECT(name, message) {name, message},
        ASTIA_STRERROR_TABLE(ASTIA_STRERROR_EXPECT)
#undef ASTIA_STRERROR_EXPECT
    };

    char buffer[64];

    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++) {
        const char* message = strerror(expected[i].code);

        CHECK(message != NULL);
        CHECK(strcmp(message, "Unknown error") != 0);
        CHECK(expected[i].message != NULL && expected[i].message[0] != '\0');
        CHECK(strcmp(message, expected[i].message) == 0);
        CHECK(strerror_r(expected[i].code, buffer, sizeof buffer) == 0);
        CHECK(strcmp(buffer, expected[i].message) == 0);
    }
}

static void test_strerror_r(void) {
    char buffer[64];
    char canary[16] = "0123456789abcde";
    int  saved_errno;

    CHECK(strerror_r(ENOENT, buffer, sizeof buffer) == 0);
    CHECK(strcmp(buffer, "No such file or directory") == 0);
    CHECK(strcmp(buffer, strerror(ENOENT)) == 0);
    CHECK(strerror_r(ERANGE, buffer, sizeof buffer) == 0);
    CHECK(strcmp(buffer, "Numerical result out of range") == 0);
    CHECK(strerror_r(0, buffer, sizeof buffer) == 0);
    CHECK(strcmp(buffer, "Success") == 0);
    CHECK(strerror_r(123456, buffer, sizeof buffer) == 0);
    CHECK(strcmp(buffer, "Unknown error") == 0);

    /* buflen counts the terminator: six characters fit in seven bytes */
    CHECK(strerror_r(ENOENT, buffer, 7) == ERANGE);
    CHECK(strcmp(buffer, "No suc") == 0);
    /* the exact fit succeeds; one byte short is a truncated ERANGE */
    CHECK(strerror_r(ENOENT, buffer, sizeof "No such file or directory") == 0);
    CHECK(strcmp(buffer, "No such file or directory") == 0);
    CHECK(strerror_r(ENOENT, buffer, sizeof "No such file or directory" - 1) == ERANGE);
    CHECK(strcmp(buffer, "No such file or director") == 0);

    saved_errno = errno;
    errno       = 424242;

    CHECK(strerror_r(ENOENT, NULL, 0) == ERANGE);
    CHECK(strerror_r(ENOENT, canary, 0) == ERANGE);
    CHECK(strcmp(canary, "0123456789abcde") == 0);
    CHECK(errno == 424242);

    CHECK(strerror_r(ENOENT, canary, 7) == ERANGE);
    CHECK(strcmp(canary, "No suc") == 0);
    CHECK(canary[7] == '7');
    CHECK(canary[8] == '8');
    CHECK(canary[14] == 'e');
    CHECK(canary[15] == '\0');

    errno = 424242;

    CHECK(strerror_r(ENOENT, buffer, sizeof buffer) == 0);
    CHECK(errno == 424242);
    CHECK(strerror_r(ENOENT, buffer, 1) == ERANGE);
    CHECK(errno == 424242);
    CHECK(strerror_r(0, buffer, sizeof buffer) == 0);
    CHECK(errno == 424242);
    CHECK(strerror_r(123456, buffer, sizeof buffer) == 0);
    CHECK(errno == 424242);

    errno = saved_errno;
}

int main(void) {
    assert(1 == 1); /* header and fail-path link at least resolve */

    test_mem();
    test_cstrings();
    test_strtok();
    test_strings_aliases();
    test_strerror();
    test_strerror_all_errnos();
    test_strerror_r();

    if (fails)
        printf("string_test: %d failure(s)\n", fails);

    return fails != 0;
}
