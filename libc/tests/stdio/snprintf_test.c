#include <errno.h>
#include <float.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int fails;

static void check_fmt(const char* got, int got_ret, const char* want, int want_ret,
                      int line) {
    if (got_ret != want_ret || strcmp(got, want) != 0) {
        printf("FAIL snprintf_test:%d: got \"%s\" ret %d, "
               "want \"%s\" ret %d\n",
               line, got, got_ret, want, want_ret);
        fails++;
    }
}

/* snprintf behind a macro so every case is a compile-time-checked format */
#define CHECK_FMT(want, want_ret, ...)                        \
    do {                                                      \
        char buf_[256];                                       \
        int  ret_ = snprintf(buf_, sizeof buf_, __VA_ARGS__); \
        check_fmt(buf_, ret_, (want), (want_ret), __LINE__);  \
    } while (0)

#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            fails++;                                               \
        }                                                          \
    } while (0)

struct guarded_text {
    unsigned char front[16];
    char          text[1200];
    unsigned char back[16];
};

#define GUARD_BYTE 0x5a
#define UNWRITTEN_BYTE 0xcc
#define FLOAT_CASE_LIMIT 1000

static void check_float_precision(const char* fmt, double value, int line) {
    struct guarded_text g;

    size_t i;
    int    r;
    int    ok = 1;

    memset(g.front, GUARD_BYTE, sizeof g.front);
    memset(g.text, UNWRITTEN_BYTE, sizeof g.text);
    memset(g.back, GUARD_BYTE, sizeof g.back);

    r = snprintf(g.text, sizeof g.text, fmt, value);

    if (r < 0 || (size_t) r >= sizeof g.text || (size_t) r > FLOAT_CASE_LIMIT ||
        strlen(g.text) != (size_t) r)
        ok = 0;

    if (!ok) {
        printf("FAIL snprintf_test:%d: fmt %s ret %d\n", line, fmt, r);

        fails++;

        return;
    }

    for (i = 0; i < (size_t) r; i++) {
        if ((unsigned char) g.text[i] == UNWRITTEN_BYTE)
            ok = 0;
    }

    for (i = 0; i < sizeof g.front; i++) {
        if (g.front[i] != GUARD_BYTE)
            ok = 0;
    }

    for (i = 0; i < sizeof g.back; i++) {
        if (g.back[i] != GUARD_BYTE)
            ok = 0;
    }

    if (!ok) {
        printf("FAIL snprintf_test:%d: fmt %s out of bounds\n", line, fmt);

        fails++;
    }
}

static double double_from_bits(uint64_t bits) {
    double value;

    memcpy(&value, &bits, sizeof value);

    return value;
}

static void check_hex_value(const char* fmt, double value, double want, int line) {
    char text[300];

    char* end;

    double parsed;

    if (snprintf(text, sizeof text, fmt, value) < 0) {
        printf("FAIL snprintf_test:%d: %s formatting failed\n", line, fmt);

        fails++;

        return;
    }

    parsed = strtod(text, &end);

    if (*end != '\0' || memcmp(&parsed, &want, sizeof want) != 0) {
        printf("FAIL snprintf_test:%d: %s gave \"%s\", want ", line, fmt, text);
        printf("%.17g\n", want);

        fails++;
    }
}

static int wrap_vsnprintf(char* buf, size_t n, const char* fmt, ...) {
    va_list ap;

    int r;

    va_start(ap, fmt);

    r = vsnprintf(buf, n, fmt, ap);

    va_end(ap);

    return r;
}

static int wrap_vsprintf(char* buf, const char* fmt, ...) {
    va_list ap;

    int r;

    va_start(ap, fmt);

    r = vsprintf(buf, fmt, ap);

    va_end(ap);

    return r;
}

static void test_ints(void) {
    CHECK_FMT("42", 2, "%d", 42);
    CHECK_FMT("0", 1, "%d", 0);
    CHECK_FMT("-17", 3, "%d", -17);
    CHECK_FMT("+7", 2, "%+d", 7);
    CHECK_FMT(" 7", 2, "% d", 7);
    CHECK_FMT("4294967295", 10, "%u", 4294967295u);
    CHECK_FMT("18446744073709551615", 20, "%llu", ULLONG_MAX);
    CHECK_FMT("9223372036854775807", 19, "%lld", LLONG_MAX);
    CHECK_FMT("-9223372036854775808", 20, "%lld", LLONG_MIN);
    CHECK_FMT("123", 3, "%zu", (size_t) 123);
    CHECK_FMT("4660", 4, "%hd", 4660); /* h: value through a short */
    CHECK_FMT("44", 2, "%hhd", 300);   /* hh: through a signed char */
    CHECK_FMT("-1", 2, "%hhd", -1);
    CHECK_FMT("7", 1, "%i", 7);
}

static void test_length_modifiers(void) {
    intmax_t jm;

    ptrdiff_t tn;

    CHECK_FMT("42", 2, "%jd", (intmax_t) 42);
    CHECK_FMT("-42", 3, "%jd", (intmax_t) -42);
    CHECK_FMT("9223372036854775807", 19, "%jd", INTMAX_MAX);
    CHECK_FMT("-9223372036854775808", 20, "%jd", INTMAX_MIN);
    CHECK_FMT("18446744073709551615", 20, "%ju", UINTMAX_MAX);
    CHECK_FMT("7fffffffffffffff", 16, "%jx", (uintmax_t) INTMAX_MAX);
    CHECK_FMT("ffffffffffffffff", 16, "%jx", UINTMAX_MAX);
    CHECK_FMT("0x2a", 4, "%#jx", (uintmax_t) 42);
    CHECK_FMT("+42", 3, "%+jd", (intmax_t) 42);
    CHECK_FMT("-0000042", 8, "%08jd", (intmax_t) -42);
    CHECK_FMT("00042", 5, "%.5jd", (intmax_t) 42);
    CHECK_FMT("     0042", 9, "%9.4jd", (intmax_t) 42);

    CHECK_FMT("-7", 2, "%td", (ptrdiff_t) -7);
    CHECK_FMT("9223372036854775807", 19, "%td", PTRDIFF_MAX);
    CHECK_FMT("-9223372036854775808", 20, "%td", PTRDIFF_MIN);
    CHECK_FMT("7", 1, "%tu", (size_t) 7);
    CHECK_FMT("9223372036854775807", 19, "%tu", (size_t) PTRDIFF_MAX);
    CHECK_FMT("2a", 2, "%tx", (size_t) 0x2a);
    CHECK_FMT("7fffffffffffffff", 16, "%tx", (size_t) PTRDIFF_MAX);
    CHECK_FMT("ffffffffffffffff", 16, "%tx", (size_t) -1);
    CHECK_FMT("42   ", 5, "%-5td", (ptrdiff_t) 42);

    CHECK_FMT("-123", 4, "%ld", (long) -123);
    CHECK_FMT("44", 2, "%hhd", 300);

    jm = -1;
    tn = -1;

    CHECK(snprintf(NULL, 0, "%jd%tn", (intmax_t) 42, &tn) == 2);
    CHECK(tn == 2);

    CHECK(snprintf(NULL, 0, "%jn", &jm) == 0);
    CHECK(jm == 0);
}

static void test_long_double(void) {
    CHECK_FMT("1.500000", 8, "%Lf", 1.5L);
    CHECK_FMT("-1.500000", 9, "%Lf", -1.5L);
    CHECK_FMT("1.50", 4, "%.2Lf", 1.5L);
    CHECK_FMT("    1.500000", 12, "%12Lf", 1.5L);
    CHECK_FMT("1.500000    ", 12, "%-12Lf", 1.5L);
    CHECK_FMT("00001.500000", 12, "%012Lf", 1.5L);
    CHECK_FMT("1.500000e+00", 12, "%Le", 1.5L);
    CHECK_FMT("1.50e+00", 8, "%.2Le", 1.5L);
    CHECK_FMT("1.5", 3, "%Lg", 1.5L);
    CHECK_FMT("0xcp-3", 6, "%La", 1.5L); /* x87 significand form, as glibc */
    CHECK_FMT("1.500000:42", 11, "%Lf:%d", 1.5L, 42);
}

/* glibc's snprintf through its fortify entry point: a plain call would
   reach astia's, so the comparison would be the engine against itself. */
extern int __snprintf_chk(char* str, size_t maxlen, int flag, size_t slen,
                          const char* format, ...);

#define LONG_DOUBLE_TEXT_MAX 5200

static void check_long_double_host(const char* format, long double value, size_t index) {
    char want[LONG_DOUBLE_TEXT_MAX];
    char got[LONG_DOUBLE_TEXT_MAX];
    int  want_len;
    int  got_len;

    want_len = __snprintf_chk(want, sizeof want, 0, sizeof want, format, value);
    got_len  = snprintf(got, sizeof got, format, value);

    if (got_len < 0 || got_len != want_len || strcmp(got, want) != 0) {
        printf("FAIL snprintf_test: long double case %zu %s gave %d \"%s\", "
               "glibc gives %d \"%s\"\n",
               index, format, got_len, got, want_len, want);
        fails++;
    }
}

static void test_long_double_host_parity(void) {
    static const struct {
        const char* format;
        long double value;
    } cases[] = {
        /* finite values outside double's range: the old narrowing printed
           inf for all of these */
        {"%Lf", 1e400L},
        {"%.0Lf", 1e400L},
        {"%.20Lf", 1e400L},
        {"%Lf", -1e400L},
        {"%Le", 1e400L},
        {"%LE", 1e400L},
        {"%.20Le", 1e400L},
        {"%Lg", 1e400L},
        {"% Lg", 1e400L},
        {"%Lf", 1e-400L},
        {"%.20Lf", 1e-400L},
        {"%Le", 1e-400L},
        {"%Lg", 1e-400L},
        {"%Lf", LDBL_MAX},
        {"%Le", LDBL_MAX},
        {"%.21Le", LDBL_MAX},
        {"%Lg", LDBL_MAX},
        {"%Lf", LDBL_MIN},
        {"%Le", LDBL_MIN},
        {"%Lg", LDBL_MIN},
        {"%Lf", LDBL_TRUE_MIN},
        {"%Le", LDBL_TRUE_MIN},
        {"%Lg", LDBL_TRUE_MIN},
        {"%.21Le", LDBL_TRUE_MIN},
        /* precision past double's 17 digits */
        {"%.18Le", 1.234567890123456789L},
        {"%.21Le", 1.234567890123456789L},
        {"%.25Le", 1.234567890123456789012345L},
        {"%.25Lg", 1.234567890123456789012345L},
        {"%.25Lf", 1.234567890123456789012345L},
        {"%.30Lf", 1.234567890123456789012345L},
        {"%.25Lf", 1.0L / 3.0L},
        {"%.25Lf", -2.0L / 3.0L},
        {"%.21Lg", 0.1L},
        /* hexadecimal: the extended significand, not a double's */
        {"%La", 1e400L},
        {"%LA", 1e400L},
        {"%La", -1e400L},
        {"%La", LDBL_MAX},
        {"%.0La", LDBL_MAX},
        {"%La", LDBL_MIN},
        {"%La", LDBL_TRUE_MIN},
        {"%.0La", LDBL_TRUE_MIN},
        {"%.16La", 0.1L},
        {"%.20La", 1.5L},
        {"%.0La", 1.5L},
        {"%#La", 1.5L},
        {"%+020La", 1.5L},
        {"%La", 0.0L},
        {"%La", -0.0L},
        /* values a double also holds, to pin the shared paths */
        {"%Lf", 1.5L},
        {"%-14Le", 1.5L},
        {"%.9Lg", 1.5L},
        {"%.17Lg", 0.1L},
        {"%La", 0.1L},
    };

    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        check_long_double_host(cases[i].format, cases[i].value, i);
    }
}

static void test_radices(void) {
    CHECK_FMT("ff", 2, "%x", 255);
    CHECK_FMT("FF", 2, "%X", 255);
    CHECK_FMT("0xff", 4, "%#x", 255);
    CHECK_FMT("0XFF", 4, "%#X", 255);
    CHECK_FMT("010", 3, "%#o", 8);
    CHECK_FMT("0", 1, "%#o", 0); /* already has its zero */
    CHECK_FMT("10", 2, "%o", 8);
    CHECK_FMT("0", 1, "%x", 0); /* no prefix on zero */
}

static void test_width_and_flags(void) {
    CHECK_FMT("   42", 5, "%5d", 42);
    CHECK_FMT("42   ", 5, "%-5d", 42);
    CHECK_FMT("00042", 5, "%05d", 42);
    CHECK_FMT("-0003", 5, "%05d", -3); /* sign before the zeros */
    CHECK_FMT("+0042", 5, "%+05d", 42);
    CHECK_FMT("  0042", 6, "%6.4d", 42); /* precision, then spaces */
    CHECK_FMT("007", 3, "%03d", 7);

    /* These two combinations are *intentionally* unusual — the standard
       says the 0 flag loses to '-' and to a precision — so the format
       goes through a variable: gcc's checker would flag the literals as
       if they were mistakes. */
    {
        const char* f_left_zero = "%-05d";
        const char* f_prec_zero = "%08.3d";

        CHECK_FMT("42   ", 5, f_left_zero, 42); /* 0 loses to - */
        /* precision kills the 0 flag: spaces pad, digits do not */
        CHECK_FMT("     007", 8, f_prec_zero, 7);
    }

    CHECK_FMT("007   ", 6, "%-6.3d", 7);

    /* star width and precision */
    CHECK_FMT("   42", 5, "%*d", 5, 42);
    CHECK_FMT("7   ", 4, "%*d", -4, 7); /* negative width = left */
    CHECK_FMT("007", 3, "%.*d", 3, 7);
    CHECK_FMT("7", 1, "%.*d", -1, 7); /* negative precision = none */
}

/* PRINTF_FIELD_MAX in snprintf.c: the saturated width for INT_MIN. */
#define FIELD_MAX 1000000

static void test_dynamic_width_limits(void) {
    char            buf[64];
    volatile size_t cap       = sizeof buf;
    volatile int    min_width = INT_MIN;
    volatile int    huge_neg  = -2000000;
    int             r;

    /* INT_MIN has no int magnitude: saturate, left-justify, never wrap */
    memset(buf, 'x', sizeof buf);

    r = snprintf(buf, cap, "%*d", min_width, 1);

    CHECK(r == FIELD_MAX);
    CHECK(buf[0] == '1' && buf[1] == ' ' && buf[63] == '\0');

    /* a negative width past the ceiling saturates the same way */
    memset(buf, 'x', sizeof buf);

    r = snprintf(buf, cap, "%*d", huge_neg, 7);

    CHECK(r == FIELD_MAX);
    CHECK(buf[0] == '7' && buf[1] == ' ' && buf[63] == '\0');

    /* a negative width that fits still left-justifies at its own size */
    CHECK_FMT("7   ", 4, "%*d", -4, 7);

    /* negative precision, INT_MIN included, is omitted */
    CHECK_FMT("1.500000", 8, "%.*f", INT_MIN, 1.5);
    CHECK_FMT("1.50", 4, "%.*f", 2, 1.5);

    /* both stars negative: clamped width, default precision */
    memset(buf, 'x', sizeof buf);

    r = snprintf(buf, cap, "%*.*f", min_width, min_width, 1.5);

    CHECK(r == FIELD_MAX);
    CHECK(buf[0] == '1' && buf[8] == ' ' && buf[63] == '\0');
}

static void test_zero_precision(void) {
    CHECK_FMT("", 0, "%.0d", 0);
    CHECK_FMT("", 0, "%.0i", 0);
    CHECK_FMT("", 0, "%.0u", 0);
    CHECK_FMT("", 0, "%.0x", 0);
    CHECK_FMT("", 0, "%.0X", 0);
    CHECK_FMT("", 0, "%.0o", 0);
    CHECK_FMT("0", 1, "%#.0o", 0);
    CHECK_FMT("", 0, "%#.0x", 0);
    CHECK_FMT("", 0, "%#.0X", 0);

    CHECK_FMT("5", 1, "%.0d", 5);
    CHECK_FMT("-5", 2, "%.0d", -5);
    CHECK_FMT("5", 1, "%.0i", 5);
    CHECK_FMT("5", 1, "%.0u", 5);
    CHECK_FMT("ff", 2, "%.0x", 255);
    CHECK_FMT("FF", 2, "%.0X", 255);
    CHECK_FMT("10", 2, "%.0o", 8);
    CHECK_FMT("010", 3, "%#.0o", 8);

    CHECK_FMT("+", 1, "%+.0d", 0);
    CHECK_FMT(" ", 1, "% .0d", 0);
    CHECK_FMT("     ", 5, "%5.0d", 0);
    CHECK_FMT("     ", 5, "%-5.0d", 0);
    CHECK_FMT("  0", 3, "%#3.0o", 0);
    CHECK_FMT("7", 1, "%.*d", 0, 7);
    CHECK_FMT("", 0, "%.*d", 0, 0);

    {
        const char* f_prec_zero_pad = "%05.0d";

        CHECK_FMT("     ", 5, f_prec_zero_pad, 0);
    }
}

static void test_chars_and_strings(void) {
    CHECK_FMT("A", 1, "%c", 'A');
    CHECK_FMT("   A", 4, "%4c", 'A');
    CHECK_FMT("A   ", 4, "%-4c", 'A');
    CHECK_FMT("100%", 4, "100%%");
    CHECK_FMT("hello", 5, "%s", "hello");
    CHECK_FMT("abc", 3, "%.3s", "abcdef");
    CHECK_FMT("ab", 2, "%.2s", "abcdef");
    CHECK_FMT("", 0, "%.0s", "x");
    CHECK_FMT("abcdef  ", 8, "%-8s", "abcdef");
    CHECK_FMT("  abcdef", 8, "%8s", "abcdef");

    {
        const char* nil = NULL;

        CHECK_FMT("(null)", 6, "%s", nil);
    }
}

static void test_pointers(void) {
    CHECK_FMT("0x1234", 6, "%p", (void*) 0x1234); /* astia form, always 0x */
    CHECK_FMT("0x0", 3, "%p", (void*) 0);
}

static void test_wide_chars_and_strings(void) {
    char buf[256];
    int  r;

    CHECK_FMT("A", 1, "%lc", (wint_t) L'A');
    CHECK_FMT("   A", 4, "%4lc", (wint_t) L'A');
    CHECK_FMT("A   ", 4, "%-4lc", (wint_t) L'A');
    CHECK_FMT("xAy", 3, "x%lcy", (wint_t) L'A');

    CHECK_FMT("abc", 3, "%ls", L"abc");
    CHECK_FMT("  abc", 5, "%5ls", L"abc");
    CHECK_FMT("abc  ", 5, "%-5ls", L"abc");
    CHECK_FMT("xabcy", 5, "x%lsy", L"abc");
    CHECK_FMT("ab", 2, "%.2ls", L"abcdef");
    CHECK_FMT("", 0, "%.0ls", L"abcdef");
    CHECK_FMT("abcdef", 6, "%.20ls", L"abcdef");
    CHECK_FMT("   ab", 5, "%5.2ls", L"abcdef");
    CHECK_FMT("ab   ", 5, "%-5.2ls", L"abcdef");
    CHECK_FMT("   ", 3, "%3.0ls", L"abcdef");

    {
        const wchar_t* wide_nil = NULL;

        CHECK_FMT("(null)", 6, "%ls", wide_nil);
    }

    {
        char            small[4];
        volatile size_t cap_4 = 4;

        r = snprintf(small, cap_4, "%ls", L"abcdef");

        CHECK(r == 6 && strcmp(small, "abc") == 0);
    }

    errno = 0;

    r = snprintf(buf, sizeof buf, "%lc", (wint_t) 0xe9);

    CHECK(r == -1 && errno == EILSEQ && buf[0] == '\0');

    errno = 0;

    r = snprintf(buf, sizeof buf, "%ls", L"caf\u00e9");

    CHECK(r == -1 && errno == EILSEQ && buf[0] == '\0');

    errno = 0;

    r = snprintf(buf, sizeof buf, "%.0ls", L"\u00e9");

    CHECK(r == 0 && errno == 0 && buf[0] == '\0');
}

static void test_percent_n(void) {
    char      text[32];
    int       n;
    ptrdiff_t z;

    n = -1;

    CHECK(snprintf(text, sizeof text, "abc%nxyz", &n) == 6);
    CHECK(strcmp(text, "abcxyz") == 0 && n == 3);

    n = -1;

    CHECK(snprintf(text, sizeof text, "%n %d", &n, 42) == 3);
    CHECK(strcmp(text, " 42") == 0 && n == 0);

    {
        char            small[4];
        volatile size_t cap_4 = 4;

        n = -1;

        CHECK(snprintf(small, cap_4, "abcdef%n", &n) == 6);
        CHECK(strcmp(small, "abc") == 0 && n == 6);

        n = -1;

        CHECK(snprintf(NULL, 0, "abc%n", &n) == 3 && n == 3);
    }

    {
        signed char hh = -1;
        short       h  = -1;
        long        l  = -1;
        long long   ll = -1;

        CHECK(snprintf(text, sizeof text, "ab%hhn", &hh) == 2 && hh == 2);
        CHECK(snprintf(text, sizeof text, "ab%hn", &h) == 2 && h == 2);
        CHECK(snprintf(text, sizeof text, "ab%ln", &l) == 2 && l == 2);
        CHECK(snprintf(text, sizeof text, "ab%lln", &ll) == 2 && ll == 2);

        z = -1;

        CHECK(snprintf(text, sizeof text, "ab%zn", &z) == 2 && z == 2);
    }
}

static void test_unsupported(void) {
    CHECK_FMT("1.500000", 8, "%f", 1.5);
    CHECK_FMT("2.500000 42", 11, "%f %d", 2.5, 42);
    CHECK_FMT("1.50", 4, "%.2f", 1.5);
    CHECK_FMT("1.25e+00", 8, "%.2e", 1.25);
    CHECK_FMT("1.25", 4, "%.3g", 1.25);
}

static void test_general_floats(void) {
    double inf = double_from_bits(UINT64_C(0x7ff0000000000000));
    double nan = double_from_bits(UINT64_C(0x7ff8000000000000));

    CHECK_FMT("100000", 6, "%g", 100000.0);
    CHECK_FMT("100", 3, "%.3g", 100.0);
    CHECK_FMT("50", 2, "%.2g", 50.0);
    CHECK_FMT("1200", 4, "%.4g", 1200.0);
    CHECK_FMT("1", 1, "%g", 1.0);
    CHECK_FMT("123456", 6, "%g", 123456.0);
    CHECK_FMT("0.0001", 6, "%g", 0.0001);
    CHECK_FMT("1e-05", 5, "%g", 0.00001);
    CHECK_FMT("0.00123", 7, "%.3g", 0.00123);
    CHECK_FMT("0.00012", 7, "%.2g", 0.000123);
    CHECK_FMT("0.0001", 6, "%.5g", 0.0001);
    CHECK_FMT("100000.", 7, "%#g", 100000.0);
    CHECK_FMT("1.00000", 7, "%#g", 1.0);
    CHECK_FMT("100.", 4, "%#.3g", 100.0);
    CHECK_FMT("1E-05", 5, "%G", 0.00001);
    CHECK_FMT("100000", 6, "%G", 100000.0);
    CHECK_FMT("0", 1, "%g", 0.0);
    CHECK_FMT("0.00000", 7, "%#g", 0.0);
    CHECK_FMT("-100000", 7, "%g", -100000.0);
    CHECK_FMT("-100", 4, "%.3g", -100.0);
    CHECK_FMT("-0", 2, "%g", -0.0);
    CHECK_FMT("-inf", 4, "%g", -inf);
    CHECK_FMT("1e+03", 5, "%.3g", 999.9);
    CHECK_FMT("10", 2, "%.4g", 9.9999);
    CHECK_FMT("10", 2, "%.2g", 9.99);
    CHECK_FMT("0.0001", 6, "%.3g", 0.000099999);
    CHECK_FMT("1.2e+03", 7, "%.3g", 1200.0);
    CHECK_FMT("1.235", 5, "%.4g", 1.23456);
    CHECK_FMT("1234", 4, "%.4g", 1234.5);
    CHECK_FMT("1e+02", 5, "%.0g", 123.0);
    CHECK_FMT("1", 1, "%.0g", 1.2);
    CHECK_FMT("4.94066e-324", 12, "%g", DBL_TRUE_MIN);
    CHECK_FMT("1.79769e+308", 12, "%g", DBL_MAX);
    CHECK_FMT("inf", 3, "%g", inf);
    CHECK_FMT("NAN", 3, "%G", nan);
}

static void test_float_precision(void) {
    check_float_precision("%.2000f", 1.0, __LINE__);
    check_float_precision("%.2000e", 1.0, __LINE__);
    check_float_precision("%.2000g", 1.0e300, __LINE__);
    check_float_precision("%.2000f", DBL_TRUE_MIN, __LINE__);
    check_float_precision("%.2000e", DBL_TRUE_MIN, __LINE__);
    check_float_precision("%.2000g", DBL_TRUE_MIN, __LINE__);
    check_float_precision("%.2000f", DBL_MAX, __LINE__);
    check_float_precision("%.2000e", DBL_MAX, __LINE__);
    check_float_precision("%.2000g", DBL_MAX, __LINE__);
    check_float_precision("%.2000a", 1.0, __LINE__);
    check_float_precision("%.2000a", DBL_TRUE_MIN, __LINE__);
    check_float_precision("%.2000a", DBL_MAX, __LINE__);
}

static void test_hex_floats(void) {
    double almost_two = double_from_bits(UINT64_C(0x3fffffffffffffff));
    double inf        = double_from_bits(UINT64_C(0x7ff0000000000000));
    double nan        = double_from_bits(UINT64_C(0x7ff8000000000000));
    double wide       = double_from_bits(UINT64_C(0x409123456789abcd));

    CHECK_FMT("0x1.8p+0", 8, "%a", 1.5);
    CHECK_FMT("0x1p+0", 6, "%a", 1.0);
    CHECK_FMT("0x1.0000000000001p+0", 20, "%a", 1.0 + DBL_EPSILON);
    CHECK_FMT("0x2p+0", 6, "%.0a", 1.75);
    CHECK_FMT("0x1.cp+0", 8, "%.1a", 1.75);
    CHECK_FMT("0x1.8000000000000p+0", 20, "%.13a", 1.5);
    CHECK_FMT("0x1p+0", 6, "%.0a", 1.25);
    CHECK_FMT("0x2p+0", 6, "%.0a", 1.5);
    CHECK_FMT("0x2p+0", 6, "%.0a", almost_two);
    CHECK_FMT("0x2.0p+0", 8, "%.1a", almost_two);
    CHECK_FMT("0x2p+1023", 9, "%.0a", DBL_MAX);
    CHECK_FMT("0x1.p+0", 7, "%#a", 1.0);
    CHECK_FMT("0x0p+0", 6, "%a", 0.0);
    CHECK_FMT("0x0.000p+0", 10, "%.3a", 0.0);
    CHECK_FMT("0x0.p+0", 7, "%#.0a", 0.0);
    CHECK_FMT("-0x1.8p+0", 9, "%a", -1.5);
    CHECK_FMT("0x0.0000000000001p-1022", 23, "%a", DBL_TRUE_MIN);
    CHECK_FMT("0x0p-1022", 9, "%.0a", DBL_TRUE_MIN);
    CHECK_FMT("0x0.0000000000001p-1022", 23, "%.13a", DBL_TRUE_MIN);
    CHECK_FMT("0x1.fffffffffffffp+1023", 23, "%a", DBL_MAX);
    CHECK_FMT("0X1.8P+0", 8, "%A", 1.5);
    CHECK_FMT("inf", 3, "%a", inf);
    CHECK_FMT("nan", 3, "%a", nan);

    check_hex_value("%a", 0.1, 0.1, __LINE__);
    check_hex_value("%a", 1.0 + DBL_EPSILON, 1.0 + DBL_EPSILON, __LINE__);
    check_hex_value("%a", DBL_MAX, DBL_MAX, __LINE__);
    check_hex_value("%.13a", 0.1, 0.1, __LINE__);
    check_hex_value("%.13a", wide, wide, __LINE__);
    check_hex_value("%.1a", 1.75, 1.75, __LINE__);
    check_hex_value("%.0a", 1.75, 2.0, __LINE__);
    check_hex_value("%.0a", almost_two, 2.0, __LINE__);
    check_hex_value("%.0a", 1.25, 1.0, __LINE__);
    check_hex_value("%a", DBL_TRUE_MIN, DBL_TRUE_MIN, __LINE__);
    check_hex_value("%a", double_from_bits(UINT64_C(0x0000000000000002)),
                    double_from_bits(UINT64_C(0x0000000000000002)), __LINE__);
    check_hex_value("%a", double_from_bits(UINT64_C(0x0008000000000000)),
                    double_from_bits(UINT64_C(0x0008000000000000)), __LINE__);
    check_hex_value("%a", double_from_bits(UINT64_C(0x000fffffffffffff)),
                    double_from_bits(UINT64_C(0x000fffffffffffff)), __LINE__);
}

static void test_hex_float_glibc_parity(void) {
    double max_subnormal   = double_from_bits(UINT64_C(0x000fffffffffffff));
    double min_normal_next = double_from_bits(UINT64_C(0x0010000000000001));

    const struct {
        const char* fmt;
        double      value;
        const char* want;
    } cases[] = {
        {"%a", 0.0, "0x0p+0"},
        {"%a", -0.0, "-0x0p+0"},
        {"%.0a", 0.0, "0x0p+0"},
        {"%.0a", -0.0, "-0x0p+0"},
        {"%.1a", 0.0, "0x0.0p+0"},
        {"%.1a", -0.0, "-0x0.0p+0"},
        {"%.3a", 0.0, "0x0.000p+0"},
        {"%.3a", -0.0, "-0x0.000p+0"},
        {"%.13a", 0.0, "0x0.0000000000000p+0"},
        {"%.13a", -0.0, "-0x0.0000000000000p+0"},
        {"%.20a", 0.0, "0x0.00000000000000000000p+0"},
        {"%#a", 0.0, "0x0.p+0"},
        {"%#a", -0.0, "-0x0.p+0"},
        {"%#.0a", 0.0, "0x0.p+0"},
        {"%#.3a", -0.0, "-0x0.000p+0"},
        {"%+a", 0.0, "+0x0p+0"},
        {"% a", -0.0, "-0x0p+0"},
        {"%A", 0.0, "0X0P+0"},
        {"%#.0A", 0.0, "0X0.P+0"},
        {"%a", DBL_MIN, "0x1p-1022"},
        {"%.0a", DBL_MIN, "0x1p-1022"},
        {"%.1a", DBL_MIN, "0x1.0p-1022"},
        {"%.3a", DBL_MIN, "0x1.000p-1022"},
        {"%.13a", DBL_MIN, "0x1.0000000000000p-1022"},
        {"%#a", DBL_MIN, "0x1.p-1022"},
        {"%a", DBL_TRUE_MIN, "0x0.0000000000001p-1022"},
        {"%.0a", DBL_TRUE_MIN, "0x0p-1022"},
        {"%.1a", DBL_TRUE_MIN, "0x0.0p-1022"},
        {"%.3a", DBL_TRUE_MIN, "0x0.000p-1022"},
        {"%.13a", DBL_TRUE_MIN, "0x0.0000000000001p-1022"},
        {"%.20a", DBL_TRUE_MIN, "0x0.00000000000010000000p-1022"},
        {"%#.0a", DBL_TRUE_MIN, "0x0.p-1022"},
        {"%a", -DBL_TRUE_MIN, "-0x0.0000000000001p-1022"},
        {"%a", max_subnormal, "0x0.fffffffffffffp-1022"},
        {"%.0a", max_subnormal, "0x1p-1022"},
        {"%a", min_normal_next, "0x1.0000000000001p-1022"},
        {"%020a", 1.0, "0x000000000000001p+0"},
        {"%+020a", 1.0, "+0x00000000000001p+0"},
        {"%+020a", -1.5, "-0x000000000001.8p+0"},
        {"%#020a", 1.0, "0x00000000000001.p+0"},
        {"%020A", 1.0, "0X000000000000001P+0"},
        {"%020A", -1.5, "-0X000000000001.8P+0"},
        {"%-20a", 1.0, "0x1p+0              "},
        {"%-020a", 1.5, "0x1.8p+0            "},
        {"%020.3a", 1.0, "0x00000000001.000p+0"},
        {"%020.3A", -1.5, "-0X0000000001.800P+0"},
        {"%020.0a", 1.5, "0x000000000000002p+0"},
        {"%020.13a", 1.5, "0x1.8000000000000p+0"},
        {"%020a", -1.5, "-0x000000000001.8p+0"},
        {"%020a", 0.0, "0x000000000000000p+0"},
        {"%020a", -0.0, "-0x00000000000000p+0"},
        {"% 020a", 1.5, " 0x000000000001.8p+0"},
        {"%#020a", 0.0, "0x00000000000000.p+0"},
        {"%020.3a", 0.0, "0x00000000000.000p+0"},
        {"%020a", DBL_TRUE_MIN, "0x0.0000000000001p-1022"},
        {"%020a", max_subnormal, "0x0.fffffffffffffp-1022"},
    };

    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char buf[64];

        int ret = snprintf(buf, sizeof buf, cases[i].fmt, cases[i].value);

        check_fmt(buf, ret, cases[i].want, (int) strlen(cases[i].want), __LINE__);
    }
}

static void test_float_special_padding(void) {
    double inf  = double_from_bits(UINT64_C(0x7ff0000000000000));
    double ninf = double_from_bits(UINT64_C(0xfff0000000000000));
    double nan  = double_from_bits(UINT64_C(0x7ff8000000000000));
    double nnan = double_from_bits(UINT64_C(0xfff8000000000000));

    const struct {
        const char* fmt;
        double      value;
        const char* want;
    } cases[] = {
        /* glibc ignores the 0 flag for inf/nan: spaces, sign, width only */
        {"%08f", inf, "     inf"},
        {"%08f", ninf, "    -inf"},
        {"%08f", nan, "     nan"},
        {"%08f", nnan, "    -nan"},
        {"%+08f", inf, "    +inf"},
        {"%+08f", ninf, "    -inf"},
        {"%+08f", nan, "    +nan"},
        {"%+08f", nnan, "    -nan"},
        {"% 08f", inf, "     inf"},
        {"% 08f", ninf, "    -inf"},
        {"% 08f", nan, "     nan"},
        {"%-08f", inf, "inf     "},
        {"%-08f", ninf, "-inf    "},
        {"%-08f", nan, "nan     "},
        {"%08.2f", inf, "     inf"},
        {"%08.2f", ninf, "    -inf"},
        {"%08.2f", nan, "     nan"},
        {"%+08.0f", ninf, "    -inf"},
        {"%12.3f", inf, "         inf"},
        {"%08e", inf, "     inf"},
        {"%08e", ninf, "    -inf"},
        {"%08e", nan, "     nan"},
        {"%08E", nan, "     NAN"},
        {"%08g", inf, "     inf"},
        {"%08g", ninf, "    -inf"},
        {"%08g", nan, "     nan"},
        {"%08G", ninf, "    -INF"},
        {"%08a", inf, "     inf"},
        {"%08a", ninf, "    -inf"},
        {"%08a", nan, "     nan"},
        {"%08a", nnan, "    -nan"},
        {"%08A", inf, "     INF"},
        {"%08A", ninf, "    -INF"},
        {"%08A", nan, "     NAN"},
        {"%08F", inf, "     INF"},
        {"%+012.3a", nan, "        +nan"},

        /* finite values keep zero padding, including after a 0x prefix */
        {"%08.2f", 1.5, "00001.50"},
        {"%08.2f", -1.5, "-0001.50"},
        {"%08f", 1.5, "1.500000"},
        {"%08g", 1.5, "000001.5"},
        {"%08a", 1.5, "0x1.8p+0"},
        {"%08a", -0.0, "-0x00p+0"},
        {"%010a", 1.5, "0x001.8p+0"},
        {"%012a", 1.5, "0x00001.8p+0"},
        {"%020a", 1.0, "0x000000000000001p+0"},
    };

    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        char buf[64];

        int ret = snprintf(buf, sizeof buf, cases[i].fmt, cases[i].value);

        check_fmt(buf, ret, cases[i].want, (int) strlen(cases[i].want), __LINE__);
    }
}

static void test_truncation(void) {
    char            small[5];
    volatile size_t cap_5 = 5; /* bounds via variables: truncation is
                                  exactly what gcc's -Wformat-
                                  truncation would warn about */
    volatile size_t cap_1 = 1;
    volatile size_t cap_0 = 0;
    int             r;

    r = snprintf(small, cap_5, "%s", "hello");

    CHECK(r == 5);                     /* would-be length */
    CHECK(strcmp(small, "hell") == 0); /* truncated, terminated */

    r = snprintf(small, cap_1, "%s", "hi");

    CHECK(r == 2 && small[0] == '\0'); /* only the terminator fits */

    r = snprintf(small, cap_0, "%s", "hi");

    CHECK(r == 2); /* nothing may be written */

    r = snprintf(NULL, 0, "%d", 12345);

    CHECK(r == 5); /* pure length computation */

    r = snprintf(small, cap_5, "%.100d", 7);

    CHECK(r == 100);
    CHECK(strcmp(small, "0000") == 0); /* first bytes of the zeros */
}

static void test_entry_points(void) {
    char b[64];
    int  r;

    r = sprintf(b, "%03d/%s", 7, "x");

    CHECK(r == 5 && strcmp(b, "007/x") == 0);

    r = wrap_vsprintf(b, "%s!", "ok"); /* the va_list entry point */

    CHECK(r == 3 && strcmp(b, "ok!") == 0);

    r = wrap_vsnprintf(b, sizeof b, "%d-%s", 9, "z");

    CHECK(r == 3 && strcmp(b, "9-z") == 0);

    {
        const char* empty_fmt = ""; /* via a variable: an empty
   literal at a call site is a -Wformat-zero-length mistake
   signal, and here it is the case under test */
        CHECK(snprintf(NULL, 0, empty_fmt) == 0);
    }
}

static void test_long(void) {
    char big[512];
    int  r;

    r = snprintf(big, sizeof big, "%s-%d-%s", "tag", -7, "end");

    CHECK(r == 10 && strcmp(big, "tag--7-end") == 0);

    /* 400 digits-worth of padding must count toward the return */
    r = snprintf(big, sizeof big, "%400d", 1);

    CHECK(r == 400);
    CHECK(big[0] == ' ' && big[399] == '1' && big[400] == '\0');
}

int main(void) {
    test_ints();
    test_length_modifiers();
    test_long_double();
    test_long_double_host_parity();
    test_radices();
    test_width_and_flags();
    test_dynamic_width_limits();
    test_zero_precision();
    test_chars_and_strings();
    test_pointers();
    test_wide_chars_and_strings();
    test_unsupported();
    test_general_floats();
    test_float_precision();
    test_hex_floats();
    test_hex_float_glibc_parity();
    test_float_special_padding();
    test_truncation();
    test_entry_points();
    test_percent_n();
    test_long();

    if (fails)
        printf("snprintf_test: %d failure(s)\n", fails);

    return fails != 0;
}
