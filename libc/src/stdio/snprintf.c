#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/*
 * astia libc — printf-family formatting.
 *
 * One sink does all output: `len` counts the length the call *would*
 * produce (the return value), while bytes land only where they fit, with
 * a terminating NUL whenever size > 0.  size == 0 or a NULL buffer turns
 * the call into a pure length computation — the snprintf contract.
 *
 * Thread-safety: none of this touches global state — sink, cursor, and
 * parsed fields are locals, the varargs cursor belongs to the call.  Any
 * number of threads can format at once into their own buffers; a shared
 * output buffer is the caller's race, as with any write.
 *
 * Floating output is implemented locally for the decimal and hexadecimal
 * forms (%f/%e/%g/%a and their uppercase variants), including finite
 * values, infinities, NaNs, signs, width and precision.  The L modifier is
 * parsed and consumes a long double at its proper width, then narrows it to
 * double for formatting: this engine is a double formatter, so precision
 * beyond double is not rendered, but the varargs cursor stays synchronized.
 */

struct sink {
    char*  buf;
    size_t cap;
    size_t len;
};

#define FLOAT_BODY_LIMIT 1000
#define FLOAT_BODY_SIZE 1002
#define FLOAT_EXP_RESERVE 7
#define FLOAT_HEX_EXP_RESERVE 10
#define WIDE_CHAR_BUF_SIZE 8

static void sink_putc(struct sink* s, char c) {
    if (s->buf != NULL && s->len + 1 < s->cap)
        s->buf[s->len] = c;

    s->len++;
}

static void sink_finish(struct sink* s) {
    if (s->buf != NULL && s->cap > 0) {
        size_t at = (s->len < s->cap - 1) ? s->len : s->cap - 1;

        s->buf[at] = '\0';
    }
}

static void sink_pad(struct sink* s, char c, size_t n) {
    while (n--) {
        sink_putc(s, c);
    }
}

static void sink_text(struct sink* s, const char* text, size_t length, int width,
                      size_t precision, int precision_set, int left) {
    size_t pad;
    size_t i;

    if (precision_set && length > precision)
        length = precision;

    pad = ((size_t) width > length) ? (size_t) width - length : 0;

    if (!left)
        sink_pad(s, ' ', pad);

    for (i = 0; i < length; i++) {
        sink_putc(s, text[i]);
    }

    if (left)
        sink_pad(s, ' ', pad);
}

static int wide_char_encode(wchar_t wc, mbstate_t* state, char* out, size_t* length) {
    size_t n = wcrtomb(out, wc, state);

    if (n == (size_t) -1)
        return -1;

    *length = n;

    return 0;
}

static size_t wide_text_length(const wchar_t* text, size_t precision, int precision_set,
                               int* error) {
    mbstate_t state;

    size_t total = 0;

    memset(&state, 0, sizeof state);

    while (*text != L'\0') {
        char   encoded[WIDE_CHAR_BUF_SIZE];
        size_t n;

        if (precision_set && total >= precision)
            break;

        if (wide_char_encode(*text, &state, encoded, &n) != 0) {
            *error = 1;

            return 0;
        }

        if (precision_set && n > precision - total)
            break;

        total += n;

        text++;
    }

    return total;
}

static int sink_wide_char(struct sink* s, wint_t wc, int width, int left) {
    char encoded[WIDE_CHAR_BUF_SIZE];

    mbstate_t state;

    size_t n;
    size_t pad;
    size_t i;

    memset(&state, 0, sizeof state);

    if (wide_char_encode((wchar_t) wc, &state, encoded, &n) != 0)
        return -1;

    pad = (width > 0 && (size_t) width > n) ? (size_t) width - n : 0;

    if (!left)
        sink_pad(s, ' ', pad);

    for (i = 0; i < n; i++) {
        sink_putc(s, encoded[i]);
    }

    if (left)
        sink_pad(s, ' ', pad);

    return 0;
}

static int sink_wide_text(struct sink* s, const wchar_t* text, size_t length, int width,
                          int left) {
    mbstate_t state;

    size_t pad;
    size_t emitted = 0;

    memset(&state, 0, sizeof state);

    pad = (width > 0 && (size_t) width > length) ? (size_t) width - length : 0;

    if (!left)
        sink_pad(s, ' ', pad);

    while (*text != L'\0' && emitted < length) {
        char   encoded[WIDE_CHAR_BUF_SIZE];
        size_t n;
        size_t i;

        if (wide_char_encode(*text, &state, encoded, &n) != 0 || n > length - emitted)
            return -1;

        for (i = 0; i < n; i++) {
            sink_putc(s, encoded[i]);
        }

        emitted += n;

        text++;
    }

    if (left)
        sink_pad(s, ' ', pad);

    return 0;
}

/* Reverse-ordered digits of v; returns how many. */
static size_t uconv(char* tmp, unsigned long long v, unsigned base, int upper) {
    const char* digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";

    size_t n = 0;

    do {
        tmp[n++] = digits[v % base];
        v /= base;
    } while (v != 0);

    return n;
}

static int int_zero_precision_drops_digits(unsigned long long mag, size_t prec,
                                           int prec_set, char spec) {
    return prec_set && prec == 0 && mag == 0 && spec != 'p';
}

static void emit_reversed(struct sink* s, const char* tmp, size_t n) {
    while (n--) {
        sink_putc(s, tmp[n]);
    }
}

static int float_negative(double value) {
    uint64_t bits;

    memcpy(&bits, &value, sizeof bits);

    return (bits >> 63) != 0;
}

enum float_class {
    FLOAT_FINITE,
    FLOAT_INFINITE,
    FLOAT_NAN,
};

static enum float_class float_classify(double value) {
    uint64_t bits;
    uint64_t exponent;
    uint64_t fraction;

    memcpy(&bits, &value, sizeof bits);

    exponent = (bits >> 52) & UINT64_C(0x7ff);

    if (exponent != UINT64_C(0x7ff))
        return FLOAT_FINITE;

    fraction = bits & UINT64_C(0xfffffffffffff);

    return fraction == 0 ? FLOAT_INFINITE : FLOAT_NAN;
}

static void float_append(char* out, size_t* n, char c) {
    if (*n < FLOAT_BODY_LIMIT)
        out[(*n)++] = c;
}

static void float_round(char* digits, size_t n, int round_up) {
    size_t i = n;

    if (!round_up)
        return;

    while (i != 0) {
        i--;

        if (digits[i] != '9') {
            digits[i]++;

            return;
        }

        digits[i] = '0';
    }
}

static size_t float_exp_body(char* out, double value, size_t precision, int alternate) {
    long double x        = (long double) value;
    int         exponent = 0;
    size_t      n        = 0;
    size_t      i;
    char        digits[FLOAT_BODY_SIZE];
    int         next;

    if (precision > FLOAT_BODY_LIMIT - FLOAT_EXP_RESERVE)
        precision = FLOAT_BODY_LIMIT - FLOAT_EXP_RESERVE;

    if (x == 0.0L) {
        float_append(out, &n, '0');

        if (precision != 0 || alternate)
            float_append(out, &n, '.');

        for (i = 0; i < precision; i++) {
            float_append(out, &n, '0');
        }

        exponent = 0;
    }
    else {
        while (x >= 10.0L && exponent < 400) {
            x /= 10.0L;

            exponent++;
        }

        while (x < 1.0L && exponent > -400) {
            x *= 10.0L;

            exponent--;
        }

        digits[0] = (char) ('0' + (int) x);
        x         = (x - (long double) (digits[0] - '0')) * 10.0L;

        for (i = 1; i <= precision; i++) {
            digits[i] = (char) ('0' + (int) x);
            x         = (x - (long double) (digits[i] - '0')) * 10.0L;
        }

        next = (int) x;

        float_round(digits, precision + 1, next >= 5);

        if (digits[0] == '0') {
            digits[0] = '1';

            exponent++;
        }

        float_append(out, &n, digits[0]);

        if (precision != 0 || alternate)
            float_append(out, &n, '.');

        for (i = 1; i <= precision; i++) {
            float_append(out, &n, digits[i]);
        }
    }

    float_append(out, &n, 'e');
    float_append(out, &n, exponent < 0 ? '-' : '+');

    if (exponent < 0)
        exponent = -exponent;

    if (exponent < 10)
        float_append(out, &n, '0');

    {
        char   rev[8];
        size_t rn = 0;

        do {
            rev[rn++] = (char) ('0' + exponent % 10);
            exponent /= 10;
        } while (exponent != 0);

        while (rn != 0) {
            float_append(out, &n, rev[--rn]);
        }
    }

    out[n] = '\0';

    return n;
}

static size_t float_fixed_body(char* out, double value, size_t precision, int alternate) {
    long double x = (long double) value;
    long double work;
    int         exponent = 0;
    size_t      n        = 0;
    size_t      i;
    size_t      integer_digits;
    size_t      zeros = 0;
    char        digits[FLOAT_BODY_SIZE];
    int         next;
    int         have_point;
    size_t      at;

    if (x == 0.0L) {
        if (precision > FLOAT_BODY_LIMIT - 2)
            precision = FLOAT_BODY_LIMIT - 2;

        float_append(out, &n, '0');

        if (precision != 0 || alternate)
            float_append(out, &n, '.');

        for (i = 0; i < precision; i++) {
            float_append(out, &n, '0');
        }

        out[n] = '\0';

        return n;
    }

    work = x;

    while (work >= 10.0L && exponent < 400) {
        work /= 10.0L;

        exponent++;
    }

    while (work < 1.0L && exponent > -400) {
        work *= 10.0L;

        exponent--;
    }

    if (exponent >= 0) {
        integer_digits = (size_t) exponent + 1;

        for (i = 0; i < integer_digits; i++) {
            digits[i] = (char) ('0' + (int) work);
            work      = (work - (long double) (digits[i] - '0')) * 10.0L;
        }
    }
    else {
        integer_digits = 1;
        digits[0]      = '0';
        zeros          = (size_t) (-exponent - 1);
    }

    have_point = precision != 0 || alternate;

    if (have_point)
        digits[integer_digits] = '.';

    at = integer_digits + (have_point ? 1 : 0);

    if (precision > FLOAT_BODY_LIMIT - 1 - at)
        precision = FLOAT_BODY_LIMIT - 1 - at;

    if (exponent < 0) {
        size_t written = zeros < precision ? zeros : precision;

        for (i = 0; i < written; i++) {
            digits[at + i] = '0';
        }

        if (zeros > precision) {
            next = 0;
        }
        else if (zeros == precision) {
            next = (int) work;
        }
        else {
            for (i = 0; written + i < precision; i++) {
                int digit = (int) work;

                digits[at + written + i] = (char) ('0' + digit);
                work                     = (work - (long double) digit) * 10.0L;
            }

            next = (int) work;
        }
    }
    else {
        for (i = 0; i < precision; i++) {
            int digit = (int) work;

            digits[at + i] = (char) ('0' + digit);
            work           = (work - (long double) digit) * 10.0L;
        }

        next = (int) work;
    }

    {
        size_t total = at + precision;
        size_t j     = total;

        if (next >= 5) {
            while (j != 0) {
                j--;

                if (digits[j] == '.')
                    continue;

                if (digits[j] != '9') {
                    digits[j]++;
                    break;
                }

                digits[j] = '0';
            }

            if (j == 0 && digits[0] == '0') {
                memmove(digits + 1, digits, total);

                digits[0] = '1';

                total++;
            }
        }

        for (i = 0; i < total; i++) {
            float_append(out, &n, digits[i]);
        }
    }

    out[n] = '\0';

    return n;
}

static size_t float_hex_body(char* out, double value, size_t precision, int precision_set,
                             int alternate) {
    uint64_t bits;
    uint64_t fraction;
    uint64_t sig;

    unsigned exponent_bits;
    int      exponent;
    unsigned int_digit;
    size_t   n = 0;
    size_t   digits;
    size_t   i;
    unsigned nibble[13];

    memcpy(&bits, &value, sizeof bits);

    fraction      = bits & UINT64_C(0xfffffffffffff);
    exponent_bits = (unsigned) ((bits >> 52) & UINT64_C(0x7ff));

    if (exponent_bits == 0) {
        exponent  = fraction == 0 ? 0 : -1022;
        int_digit = 0;
    }
    else {
        exponent  = (int) exponent_bits - 1023;
        int_digit = 1;
    }

    sig = ((uint64_t) int_digit << 52) | fraction;

    for (i = 0; i < 13; i++) {
        nibble[i] = (unsigned) ((fraction >> (48U - 4U * (unsigned) i)) & 0xfU);
    }

    if (precision_set) {
        if (precision > FLOAT_BODY_LIMIT - FLOAT_HEX_EXP_RESERVE)
            precision = FLOAT_BODY_LIMIT - FLOAT_HEX_EXP_RESERVE;

        digits = precision;
        if (digits < 13) {
            unsigned drop = (unsigned) (52 - 4 * digits);

            uint64_t kept = sig >> drop;
            uint64_t half = UINT64_C(1) << (drop - 1);
            uint64_t rest = sig & ((UINT64_C(1) << drop) - 1);

            if (rest > half || (rest == half && (kept & 1U) != 0))
                kept++;

            int_digit = (unsigned) (kept >> (4 * digits));

            for (i = 0; i < digits; i++) {
                nibble[i] = (unsigned) ((kept >> (4 * (digits - 1 - i))) & 0xfU);
            }
        }
    }
    else {
        digits = 13;
    }

    float_append(out, &n, '0');
    float_append(out, &n, 'x');
    float_append(out, &n, "0123456789abcdef"[int_digit]);

    if (precision_set) {
        if (digits != 0 || alternate)
            float_append(out, &n, '.');

        for (i = 0; i < digits; i++) {
            unsigned digit = i < 13 ? nibble[i] : 0U;

            float_append(out, &n, "0123456789abcdef"[digit]);
        }
    }
    else {
        size_t last = 13;

        while (last != 0 && nibble[last - 1] == 0) {
            last--;
        }

        if (last != 0 || alternate) {
            float_append(out, &n, '.');

            for (i = 0; i < last; i++) {
                float_append(out, &n, "0123456789abcdef"[nibble[i]]);
            }
        }
    }

    float_append(out, &n, 'p');
    float_append(out, &n, exponent < 0 ? '-' : '+');

    if (exponent < 0)
        exponent = -exponent;

    {
        char   rev[8];
        size_t rn = 0;

        do {
            rev[rn++] = (char) ('0' + exponent % 10);
            exponent /= 10;
        } while (exponent != 0);

        while (rn != 0) {
            float_append(out, &n, rev[--rn]);
        }
    }

    out[n] = '\0';

    return n;
}

static size_t trim_general_exponent(char* out, size_t n) {
    size_t exponent_at = n;
    size_t point_at    = n;
    size_t mantissa_end;
    size_t i;

    for (i = 0; i < n; i++) {
        if (out[i] == 'e' || out[i] == 'E') {
            exponent_at = i;

            break;
        }
    }

    for (i = 0; i < exponent_at; i++) {
        if (out[i] == '.') {
            point_at = i;

            break;
        }
    }

    if (point_at == exponent_at) {
        out[n] = '\0';

        return n;
    }

    mantissa_end = exponent_at;

    while (mantissa_end > point_at + 1 && out[mantissa_end - 1] == '0') {
        mantissa_end--;
    }

    if (mantissa_end == point_at + 1)
        mantissa_end = point_at;

    if (exponent_at != n) {
        memmove(out + mantissa_end, out + exponent_at, n - exponent_at);

        n = mantissa_end + n - exponent_at;
    }
    else {
        n = mantissa_end;
    }

    out[n] = '\0';

    return n;
}

static int float_general_exponent(const char* text, size_t length) {
    int    exponent = 0;
    int    negative = 0;
    size_t i        = 0;

    while (i < length && text[i] != 'e' && text[i] != 'E') {
        i++;
    }

    if (i == length)
        return 0;

    i++;

    if (i < length && (text[i] == '-' || text[i] == '+')) {
        negative = text[i] == '-';

        i++;
    }

    while (i < length && text[i] >= '0' && text[i] <= '9') {
        exponent = exponent * 10 + (text[i] - '0');

        i++;
    }

    return negative ? -exponent : exponent;
}

static size_t float_body(char* out, double value, char spec, size_t precision,
                         int precision_set, int alternate) {
    size_t i;
    size_t n;
    int    classify;

    classify = float_classify(value);

    if (classify != FLOAT_FINITE) {
        const char* text =
            classify == FLOAT_NAN
                ? (spec == 'F' || spec == 'E' || spec == 'G' ? "NAN" : "nan")
                : (spec == 'F' || spec == 'E' || spec == 'G' ? "INF" : "inf");

        memcpy(out, text, 4);

        out[3] = '\0';

        return 3;
    }

    if (!precision_set)
        precision = 6;

    if (spec == 'a' || spec == 'A')
        return float_hex_body(out, value, precision, precision_set, alternate);

    if (spec == 'f' || spec == 'F')
        return float_fixed_body(out, value, precision, alternate);

    if (spec == 'e' || spec == 'E') {
        n = float_exp_body(out, value, precision, alternate);

        if (spec == 'E') {
            for (i = 0; i < n; i++) {
                if (out[i] == 'e')
                    out[i] = 'E';
            }
        }

        return n;
    }

    if (precision == 0)
        precision = 1;

    {
        char   exp_buf[FLOAT_BODY_SIZE];
        size_t exp_len  = float_exp_body(exp_buf, value, precision - 1, alternate);
        int    exponent = float_general_exponent(exp_buf, exp_len);

        if (exponent < -4 || exponent >= (int) precision) {
            memcpy(out, exp_buf, exp_len + 1);

            n = exp_len;
        }
        else {
            size_t fixed_precision = 0;

            if (exponent + 1 < (int) precision)
                fixed_precision = precision - (size_t) (exponent + 1);

            n = float_fixed_body(out, value, fixed_precision, alternate);
        }

        if (!alternate)
            n = trim_general_exponent(out, n);

        return n;
    }
}

int vsnprintf(char* str, size_t size, const char* fmt, va_list ap) {
    struct sink s;
    const char* p = fmt;

    int failed = 0;

    s.buf = str;
    s.cap = size;
    s.len = 0;

    while (*p != '\0') {
        char   tmp[64];
        size_t ndig = 0;

        const char* prefix = "";

        size_t             plen     = 0;
        size_t             prec     = (size_t) -1;
        int                prec_set = 0;
        int                left     = 0;
        int                zero     = 0;
        int                alt      = 0;
        int                sign     = 0; /* '+', ' ', or none */
        int                width    = 0;
        int                len_mod  = 0; /* 0, h=1, hh=2, l=3, ll=4, z=5, j=6, t=7, L=8 */
        unsigned long long mag      = 0;
        unsigned           base     = 10;
        char               spec;

        if (*p != '%') {
            sink_putc(&s, *p++);
            continue;
        }

        p++;

        if (*p == '%') {
            sink_putc(&s, '%');
            p++;
            continue;
        }

        if (*p == '\0') {
            sink_putc(&s, '%');
            break;
        }

        for (;;) { /* flags */
            if (*p == '-') {
                left = 1;
            }
            else if (*p == '0') {
                zero = 1;
            }
            else if (*p == '+') {
                sign = '+';
            }
            else if (*p == ' ') {
                if (!sign)
                    sign = ' ';
            }
            else if (*p == '#') {
                alt = 1;
            }
            else {
                break;
            }

            p++;
        }

        if (*p == '*') { /* width */
            width = va_arg(ap, int);

            p++;

            if (width < 0) {
                left  = 1;
                width = -width;
            }
        }
        else {
            while (isdigit((unsigned char) *p)) {
                if (width <= 100000)
                    width = width * 10 + (*p - '0');

                p++;
            }
        }

        if (*p == '.') { /* precision */
            p++;

            if (*p == '*') {
                int pv = va_arg(ap, int);

                p++;

                if (pv >= 0) {
                    prec     = (size_t) pv;
                    prec_set = 1;
                }
            }
            else {
                prec     = 0;
                prec_set = 1;

                while (isdigit((unsigned char) *p)) {
                    if (prec <= 100000)
                        prec = prec * 10 + (size_t) (*p - '0');

                    p++;
                }
            }
        }

        if (*p == 'h') { /* length modifiers */
            p++;

            if (*p == 'h') {
                p++;

                len_mod = 2;
            }
            else {
                len_mod = 1;
            }
        }
        else if (*p == 'l') {
            p++;

            if (*p == 'l') {
                p++;

                len_mod = 4;
            }
            else {
                len_mod = 3;
            }
        }
        else if (*p == 'z') {
            p++;

            len_mod = 5;
        }
        else if (*p == 'j') {
            p++;

            len_mod = 6;
        }
        else if (*p == 't') {
            p++;

            len_mod = 7;
        }
        else if (*p == 'L') {
            p++;

            len_mod = 8;
        }

        spec = *p;
        if (spec == '\0') {
            sink_putc(&s, '%');
            break;
        }

        p++;

        if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'o' || spec == 'x' ||
            spec == 'X' || spec == 'p') {
            if (spec == 'd' || spec == 'i') {
                long long v;

                switch (len_mod) {
                case 1:
                    v = (short) va_arg(ap, int);

                    break;
                case 2:
                    v = (signed char) va_arg(ap, int);

                    break;
                case 3:
                    v = va_arg(ap, long);

                    break;
                case 4:
                    v = va_arg(ap, long long);

                    break;
                case 5:
                    v = va_arg(ap, long);

                    break;
                case 6:
                    v = va_arg(ap, intmax_t);

                    break;
                case 7:
                    v = va_arg(ap, ptrdiff_t);

                    break;
                default:
                    v = va_arg(ap, int);

                    break;
                }

                if (v < 0) {
                    sign = '-';
                    /* -(v+1)+1 avoids the LONG_MIN overflow */
                    mag = (unsigned long long) (-(v + 1)) + 1;
                }
                else {
                    mag = (unsigned long long) v;
                }
            }
            else if (spec == 'p') {
                mag  = (unsigned long long) (uintptr_t) va_arg(ap, void*);
                base = 16;
            }
            else {
                unsigned long long v;

                switch (len_mod) {
                case 1:
                    v = (unsigned short) va_arg(ap, unsigned);

                    break;
                case 2:
                    v = (unsigned char) va_arg(ap, unsigned);

                    break;
                case 3:
                    v = va_arg(ap, unsigned long);

                    break;
                case 4:
                    v = va_arg(ap, unsigned long long);

                    break;
                case 5:
                    v = va_arg(ap, size_t);

                    break;
                case 6:
                    v = va_arg(ap, uintmax_t);

                    break;
                case 7:
                    v = va_arg(ap, size_t);

                    break;
                default:
                    v = va_arg(ap, unsigned);

                    break;
                }

                sign = 0; /* %+u is a contradiction */
                mag  = v;

                if (spec == 'o')
                    base = 8;
                else if (spec == 'x' || spec == 'X')
                    base = 16;
            }

            ndig = int_zero_precision_drops_digits(mag, prec, prec_set, spec)
                       ? 0
                       : uconv(tmp, mag, base, spec == 'X');

            if (spec == 'p') {
                prefix = "0x";
                plen   = 2;
            }
            else if (alt && spec == 'x' && mag != 0) {
                prefix = "0x";
                plen   = 2;
            }
            else if (alt && spec == 'X' && mag != 0) {
                prefix = "0X";
                plen   = 2;
            }
            else if (alt && spec == 'o' && (ndig == 0 || tmp[ndig - 1] != '0')) {
                prefix = "0";
                plen   = 1;
            }

            {
                char   pfx[4];
                size_t pn    = 0;
                size_t zeros = 0;
                size_t body;
                size_t pad;
                int    pad_zero;
                size_t i;

                if (sign)
                    pfx[pn++] = (char) sign;

                memcpy(pfx + pn, prefix, plen);

                pn += plen;

                if (prec_set && prec > ndig)
                    zeros = prec - ndig;

                body     = pn + zeros + ndig;
                pad      = ((size_t) width > body) ? (size_t) width - body : 0;
                pad_zero = zero && !left && !prec_set;

                if (!left && !pad_zero)
                    sink_pad(&s, ' ', pad);

                for (i = 0; i < pn; i++) {
                    sink_putc(&s, pfx[i]);
                }

                if (pad_zero)
                    sink_pad(&s, '0', pad);

                sink_pad(&s, '0', zeros);
                emit_reversed(&s, tmp, ndig);

                if (left)
                    sink_pad(&s, ' ', pad);
            }
        }
        else if (spec == 'n') {
            switch (len_mod) {
            case 1:
                *va_arg(ap, short*) = (short) s.len;

                break;
            case 2:
                *va_arg(ap, signed char*) = (signed char) s.len;

                break;
            case 3:
                *va_arg(ap, long*) = (long) s.len;

                break;
            case 4:
                *va_arg(ap, long long*) = (long long) s.len;

                break;
            case 5:
                *va_arg(ap, ptrdiff_t*) = (ptrdiff_t) s.len;

                break;
            case 6:
                *va_arg(ap, intmax_t*) = (intmax_t) s.len;

                break;
            case 7:
                *va_arg(ap, ptrdiff_t*) = (ptrdiff_t) s.len;

                break;
            default:
                *va_arg(ap, int*) = (int) s.len;

                break;
            }
        }
        else if (spec == 'c') {
            if (len_mod == 3) {
                if (sink_wide_char(&s, va_arg(ap, wint_t), width, left) != 0) {
                    failed = 1;

                    break;
                }
            }
            else {
                char   c   = (char) va_arg(ap, int);
                size_t pad = (width > 1) ? (size_t) width - 1 : 0;

                if (!left)
                    sink_pad(&s, ' ', pad);

                sink_putc(&s, c);

                if (left)
                    sink_pad(&s, ' ', pad);
            }
        }
        else if (spec == 's') {
            if (len_mod == 3) {
                const wchar_t* wstrarg = va_arg(ap, const wchar_t*);

                int    error = 0;
                size_t length;

                if (wstrarg == NULL)
                    wstrarg = L"(null)";

                length = wide_text_length(wstrarg, prec, prec_set, &error);

                if (error || sink_wide_text(&s, wstrarg, length, width, left) != 0) {
                    failed = 1;

                    break;
                }
            }
            else {
                const char* strarg = va_arg(ap, const char*);
                if (strarg == NULL)
                    strarg = "(null)";

                sink_text(&s, strarg, strlen(strarg), width, prec, prec_set, left);
            }
        }
        else if (spec == 'm') {
            const char* message = strerror(errno);

            sink_text(&s, message, strlen(message), width, prec, prec_set, left);
        }
        else if (spec == 'a' || spec == 'A' || spec == 'e' || spec == 'E' ||
                 spec == 'f' || spec == 'F' || spec == 'g' || spec == 'G') {
            char   body_buf[FLOAT_BODY_SIZE];
            double value;
            size_t body_len;
            size_t prefix_len;
            size_t body_pad;
            size_t i;
            int    negative;
            int    upper;
            int    zero_pad;
            int    pad_after_prefix;

            if (len_mod == 8)
                value = (double) va_arg(ap, long double);
            else
                value = va_arg(ap, double);

            negative = float_negative(value);
            upper    = spec == 'A' || spec == 'E' || spec == 'F' || spec == 'G';

            if (negative)
                value = -value;

            body_len   = float_body(body_buf, value, spec, prec, prec_set, alt);
            prefix_len = (negative || sign != 0) ? 1 : 0;
            body_pad   = ((size_t) width > prefix_len + body_len)
                             ? (size_t) width - prefix_len - body_len
                             : 0;
            /* inf/nan have no zero-extendable significand: pad with spaces */
            zero_pad         = !left && zero && float_classify(value) == FLOAT_FINITE;
            pad_after_prefix = zero_pad && body_len > 2 && body_buf[0] == '0' &&
                               (body_buf[1] == 'x' || body_buf[1] == 'X');

            if (!left && !zero_pad)
                sink_pad(&s, ' ', body_pad);

            if (negative)
                sink_putc(&s, '-');
            else if (sign != 0)
                sink_putc(&s, (char) sign);

            if (zero_pad && !pad_after_prefix)
                sink_pad(&s, '0', body_pad);

            for (i = 0; i < body_len; i++) {
                char c = body_buf[i];

                if (pad_after_prefix && i == 2)
                    sink_pad(&s, '0', body_pad);

                if (upper && c >= 'a' && c <= 'z')
                    c = (char) (c - 'a' + 'A');

                sink_putc(&s, c);
            }

            if (left)
                sink_pad(&s, ' ', body_pad);
        }
        else {
            sink_putc(&s, '%');
            sink_putc(&s, spec);
        }
    }

    sink_finish(&s);

    return failed ? -1 : (int) s.len;
}

int snprintf(char* str, size_t size, const char* format, ...) {
    va_list ap;

    int r;

    va_start(ap, format);

    r = vsnprintf(str, size, format, ap);

    va_end(ap);

    return r;
}

int sprintf(char* str, const char* format, ...) {
    va_list ap;

    int r;

    va_start(ap, format);

    /* "unbounded": INT_MAX is what the int return value can report, so
       the bound stays honest to the contract and analyzable */
    r = vsnprintf(str, (size_t) INT_MAX, format, ap);

    va_end(ap);

    return r;
}

int vsprintf(char* str, const char* format, va_list ap) {
    return vsnprintf(str, (size_t) INT_MAX, format, ap);
}
