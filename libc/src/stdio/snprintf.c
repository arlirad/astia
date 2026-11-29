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
 * values, infinities, NaNs, signs, width and precision.  The L modifier
 * formats the long double itself, at its own precision and range.
 */

struct sink {
    char*  buf;
    size_t cap;
    size_t len;
};

#define WIDE_CHAR_BUF_SIZE 8

/* Ceiling for a field width or precision, literal or dynamic.  Dynamic
   values arrive as int, and a negative width means '-' plus its magnitude;
   INT_MIN has no int magnitude, so instead of wrapping it saturates here
   and left-justifies at PRINTF_FIELD_MAX.  Padding therefore stays finite
   for every legal argument. */
#define PRINTF_FIELD_MAX 1000000

static size_t field_clamp(size_t value) {
    return value > PRINTF_FIELD_MAX ? PRINTF_FIELD_MAX : value;
}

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

/*
 * Floating output is exact: the magnitude is split into a 64-bit
 * significand and a power of two, and the decimal expansion of that
 * fraction is generated with small integer bignums — base 1e9 for the
 * integer part, base 2^32 for the fraction.  The L modifier formats the
 * long double itself: its own 64-bit significand (19 significant digits)
 * and its full 1e-4951..1e4932 range, with no narrowing step.  %a/%A read
 * the significand directly, so a long double prints the x87 4-bit-aligned
 * form (0xcp-3 for 1.5L), matching glibc.
 */

#define FLOAT_BODY_LIMIT 1000
#define FLOAT_BODY_SLACK 8
#define FLOAT_LDBL_BODY_LIMIT 5100
#define FLOAT_BODY_SIZE (FLOAT_LDBL_BODY_LIMIT + FLOAT_BODY_SLACK)
#define FLOAT_EXP_RESERVE 7
#define FLOAT_HEX_EXP_RESERVE 10
#define FLOAT_DEC_BASE 1000000000U
#define FLOAT_HEX_NIBBLES ((LDBL_MANT_DIG - 4) / 4)

/* Decimal limbs for the integer part: every digit a long double can reach
   (LDBL_MAX has 4933 of them) fits, with slack for the carry limb. */
#define FLOAT_DEC_LIMBS ((FLOAT_LDBL_BODY_LIMIT / 9) + 4)

/* Binary words for the fraction: a long double's smallest subnormal sits
   LDBL_MANT_DIG bits below the minimum exponent, plus a word of slack. */
#define FLOAT_FRACTION_BITS (-(LDBL_MIN_EXP - LDBL_MANT_DIG) + LDBL_MANT_DIG + 32)
#define FLOAT_FRACTION_WORDS ((FLOAT_FRACTION_BITS + 31) / 32)

struct float_number {
    size_t length;
    int    exponent;
    int    sticky;
};

static int float_negative(long double value) {
    if (value < 0.0L)
        return 1;

    if (value > 0.0L)
        return 0;

    return __builtin_signbit(value) != 0;
}

enum float_class {
    FLOAT_FINITE,
    FLOAT_INFINITE,
    FLOAT_NAN,
};

static enum float_class float_classify(long double value) {
    if (value != value)
        return FLOAT_NAN;

    if (value > LDBL_MAX || value < -LDBL_MAX)
        return FLOAT_INFINITE;

    return FLOAT_FINITE;
}

static void float_append(char* out, size_t* n, size_t limit, char c) {
    if (*n < limit)
        out[(*n)++] = c;
}

/* value = sig * 2^(exponent - 63) with sig in [2^63, 2^64).  Scaling by
   powers of two is exact, so the split loses nothing. */
static void float_split(long double magnitude, uint64_t* sig, int* exponent) {
    long double work = magnitude;
    int         e    = 0;

    while (work >= 0x1p64L) {
        work *= 0x1p-64L;
        e += 64;
    }

    while (work < 0x1p-64L) {
        work *= 0x1p64L;
        e -= 64;
    }

    while (work >= 2.0L) {
        work *= 0.5L;

        e++;
    }

    while (work < 1.0L) {
        work *= 2.0L;

        e--;
    }

    *sig      = (uint64_t) (work * 0x1p63L);
    *exponent = e;
}

static size_t decimal_mul_add(uint32_t* limb, size_t count, unsigned factor) {
    uint64_t carry = 0;

    size_t i;

    for (i = 0; i < count; i++) {
        uint64_t part = (uint64_t) limb[i] * factor + carry;

        limb[i] = (uint32_t) (part % FLOAT_DEC_BASE);
        carry   = part / FLOAT_DEC_BASE;
    }

    if (carry != 0)
        limb[count++] = (uint32_t) carry;

    return count;
}

static void decimal_emit(char* out, size_t* n, size_t cap, uint64_t value,
                         unsigned width) {
    char     rev[20];
    unsigned digits = 0;
    size_t   i;

    do {
        rev[digits++] = (char) ('0' + (int) (value % 10));
        value /= 10;
    } while (value != 0);

    for (i = digits; i < width; i++) {
        if (*n < cap)
            out[(*n)++] = '0';
    }

    while (digits != 0) {
        digits--;

        if (*n < cap)
            out[(*n)++] = rev[digits];
    }
}

/* Fraction `rest / 2^bits` as a base-2^32 fixed-point array, low word first. */
static void fraction_load(uint32_t* word, size_t words, uint64_t rest, unsigned bits) {
    size_t   offset = words * 32 - bits;
    unsigned k;

    for (k = 0; k < 64; k++) {
        if (((rest >> k) & UINT64_C(1)) != 0) {
            size_t   index = (offset + k) / 32;
            unsigned bit   = (unsigned) ((offset + k) % 32);

            if (index < words)
                word[index] |= (uint32_t) 1U << bit;
        }
    }
}

static int fraction_zero(const uint32_t* word, size_t words) {
    size_t i;

    for (i = 0; i < words; i++) {
        if (word[i] != 0)
            return 0;
    }

    return 1;
}

static unsigned fraction_digit(uint32_t* word, size_t words) {
    uint64_t carry = 0;

    size_t i;

    for (i = 0; i < words; i++) {
        uint64_t part = (uint64_t) word[i] * 10 + carry;

        word[i] = (uint32_t) part;
        carry   = part >> 32;
    }

    return (unsigned) carry;
}

/* Exact decimal digits of a nonzero magnitude: `length` significant digits
   in `out` (leading fraction zeros are counted, not stored) and the decimal
   exponent of the first digit.  Sticky marks digits left unrendered. */
static void float_expand(char* out, size_t cap, long double magnitude,
                         struct float_number* num) {
    union {
        uint32_t limb[FLOAT_DEC_LIMBS];
        uint32_t word[FLOAT_FRACTION_WORDS];
    } work;

    uint64_t sig;

    int    e;
    int    binary;
    size_t n = 0;

    float_split(magnitude, &sig, &e);

    num->length = 0;
    num->sticky = 0;

    binary = e - 63;

    if (binary >= 0) {
        uint64_t rest = sig;

        int    step  = binary;
        size_t count = 0;
        size_t top;

        uint32_t lead;

        unsigned width = 1;
        size_t   i;

        do {
            work.limb[count++] = (uint32_t) (rest % FLOAT_DEC_BASE);
            rest /= FLOAT_DEC_BASE;
        } while (rest != 0);

        while (step > 0) {
            unsigned chunk = step > 29 ? 29U : (unsigned) step;

            step -= (int) chunk;
            count = decimal_mul_add(work.limb, count, 1U << chunk);
        }

        top  = count - 1;
        lead = work.limb[top];

        while (lead >= 10) {
            lead /= 10;

            width++;
        }

        num->exponent = (int) (9 * top + width) - 1;

        for (i = top + 1; i-- > 0;) {
            decimal_emit(out, &n, cap, work.limb[i], i == top ? width : 9);
        }

        num->length = n;
        num->sticky = n < (size_t) num->exponent + 1;

        return;
    }

    {
        unsigned bits = (unsigned) (-binary);

        uint64_t whole = 0;
        uint64_t rest  = sig;

        size_t words = (bits + 31) / 32;
        size_t zeros = 0;
        int    started;
        int    spent = 0;

        if (bits < 64) {
            whole = sig >> bits;
            rest  = sig & ((UINT64_C(1) << bits) - 1);
        }

        started = whole != 0;
        if (started) {
            uint64_t v = whole;

            unsigned width = 1;

            while (v >= 10) {
                v /= 10;

                width++;
            }

            num->exponent = (int) width - 1;

            decimal_emit(out, &n, cap, whole, width);
        }

        if (rest == 0) {
            num->length = n;

            return;
        }

        memset(work.word, 0, words * sizeof work.word[0]);
        fraction_load(work.word, words, rest, bits);

        while (n < cap) {
            unsigned digit = fraction_digit(work.word, words);

            spent = fraction_zero(work.word, words);

            if (!started) {
                if (digit == 0) {
                    if (spent)
                        break;

                    zeros++;

                    continue;
                }

                started       = 1;
                num->exponent = -(int) zeros - 1;
            }

            out[n++] = (char) ('0' + (int) digit);

            if (spent)
                break;
        }

        num->length = n;
        num->sticky = spent ? 0 : 1;
    }
}

static int float_tail_nonzero(const char* text, size_t length, size_t from, int sticky) {
    size_t i;

    for (i = from; i < length; i++) {
        if (text[i] != '0')
            return 1;
    }

    return sticky;
}

static int float_rounds_up(char digit, char last, int tail) {
    return digit > '5' || (digit == '5' && (tail || ((last - '0') & 1) != 0));
}

static size_t float_fixed_body(char* out, size_t limit, const struct float_number* num,
                               size_t precision, int alternate) {
    size_t    integer = num->exponent >= 0 ? (size_t) num->exponent + 1 : 1;
    size_t    zeros   = num->exponent < 0 ? (size_t) (-num->exponent - 1) : 0;
    long long round_at;
    size_t    n = 0;
    size_t    i;
    int       point    = precision != 0 || alternate;
    int       round_up = 0;

    if (precision + integer + 1 > limit)
        precision = limit > integer + 1 ? limit - integer - 1 : 0;

    /* significant index of the first dropped digit */
    round_at = num->exponent >= 0 ? (long long) num->exponent + 1 + (long long) precision
                                  : (long long) precision - (long long) zeros;

    if (round_at >= 0 && (size_t) round_at < num->length)
        round_up = float_rounds_up(
            out[round_at], round_at != 0 ? out[round_at - 1] : '0',
            float_tail_nonzero(out, num->length, (size_t) round_at + 1, num->sticky));

    if (num->exponent >= 0) {
        size_t available = num->length > integer ? num->length - integer : 0;
        size_t emit      = available < precision ? available : precision;

        memmove(out + integer + (point ? 1 : 0), out + integer, emit);

        if (point)
            out[integer] = '.';

        n = integer + (point ? 1 : 0) + emit;

        for (i = emit; i < precision; i++) {
            out[n++] = '0';
        }
    }
    else if (!point) {
        out[0] = '0';
        n      = 1;
    }
    else {
        size_t leading = zeros < precision ? zeros : precision;
        size_t want    = precision - leading;
        size_t emit    = want < num->length ? want : num->length;

        memmove(out + leading + 2, out, emit);

        out[0] = '0';
        out[1] = '.';

        for (i = 0; i < leading; i++) {
            out[2 + i] = '0';
        }

        n = leading + 2 + emit;

        for (i = emit; i < want; i++) {
            out[n++] = '0';
        }
    }

    if (round_up) {
        i = n;

        while (i != 0) {
            i--;

            if (out[i] == '.')
                continue;

            if (out[i] != '9') {
                out[i]++;
                break;
            }

            out[i] = '0';
        }

        if (i == 0 && out[0] == '0') {
            memmove(out + 1, out, n);

            out[0] = '1';

            n++;
        }
    }

    out[n] = '\0';

    return n;
}

static size_t float_exp_body(char* out, size_t limit, const struct float_number* num,
                             size_t precision, int alternate) {
    int    exponent = num->exponent;
    size_t n        = 0;
    size_t i;
    int    point    = precision != 0 || alternate;
    int    round_up = 0;

    if (precision + 1 + FLOAT_EXP_RESERVE > limit)
        precision = limit > FLOAT_EXP_RESERVE + 1 ? limit - FLOAT_EXP_RESERVE - 1 : 0;

    if (precision + 1 < num->length)
        round_up = float_rounds_up(
            out[precision + 1], out[precision],
            float_tail_nonzero(out, num->length, precision + 2, num->sticky));

    if (point) {
        size_t available = num->length > 1 ? num->length - 1 : 0;
        size_t emit      = available < precision ? available : precision;

        memmove(out + 2, out + 1, emit);

        out[1] = '.';
        n      = 2 + emit;

        for (i = emit; i < precision; i++) {
            out[n++] = '0';
        }
    }
    else {
        n = 1;
    }

    if (round_up) {
        int overflow = 1;

        i = n;

        while (i != 0) {
            i--;

            if (out[i] == '.')
                continue;

            if (out[i] != '9') {
                out[i]++;

                overflow = 0;

                break;
            }

            out[i] = '0';
        }

        if (overflow) {
            exponent++;

            out[0] = '1';
        }
    }

    out[n++] = 'e';
    out[n++] = exponent < 0 ? '-' : '+';

    if (exponent < 0)
        exponent = -exponent;

    if (exponent < 10)
        out[n++] = '0';

    {
        char   rev[8];
        size_t rn = 0;

        do {
            rev[rn++] = (char) ('0' + exponent % 10);
            exponent /= 10;
        } while (exponent != 0);

        while (rn != 0) {
            out[n++] = rev[--rn];
        }
    }

    out[n] = '\0';

    return n;
}

static size_t float_hex_emit(char* out, size_t limit, uint64_t sig, unsigned nibbles,
                             int exponent, size_t precision, int precision_set,
                             int alternate) {
    unsigned nibble[FLOAT_HEX_NIBBLES];
    unsigned lead;
    size_t   digits;
    size_t   n = 0;
    size_t   i;

    for (i = 0; i < nibbles; i++) {
        nibble[i] = (unsigned) ((sig >> (4 * (nibbles - 1 - i))) & 0xfU);
    }

    lead = (unsigned) (sig >> (4 * nibbles));

    if (precision_set) {
        if (precision > limit - FLOAT_HEX_EXP_RESERVE)
            precision = limit - FLOAT_HEX_EXP_RESERVE;

        digits = precision;
        if (digits < nibbles) {
            unsigned drop = (unsigned) (4 * (nibbles - digits));

            uint64_t kept = sig >> drop;
            uint64_t half = UINT64_C(1) << (drop - 1);
            uint64_t rest = sig & ((UINT64_C(1) << drop) - 1);

            if (rest > half || (rest == half && (kept & 1U) != 0))
                kept++;

            lead = (unsigned) (kept >> (4 * digits));

            for (i = 0; i < digits; i++) {
                nibble[i] = (unsigned) ((kept >> (4 * (digits - 1 - i))) & 0xfU);
            }
        }
    }
    else {
        digits = nibbles;
    }

    if (lead >= 16) {
        /* the carry made the significand 2^4: glibc folds it into the
           exponent instead of printing a fifth hex digit */
        lead = 1;
        exponent += 4;
    }

    float_append(out, &n, limit, '0');
    float_append(out, &n, limit, 'x');
    float_append(out, &n, limit, "0123456789abcdef"[lead]);

    if (precision_set) {
        if (digits != 0 || alternate)
            float_append(out, &n, limit, '.');

        for (i = 0; i < digits; i++) {
            float_append(out, &n, limit, "0123456789abcdef"[i < nibbles ? nibble[i] : 0]);
        }
    }
    else {
        size_t last = nibbles;

        while (last != 0 && nibble[last - 1] == 0) {
            last--;
        }

        if (last != 0 || alternate) {
            float_append(out, &n, limit, '.');

            for (i = 0; i < last; i++) {
                float_append(out, &n, limit, "0123456789abcdef"[nibble[i]]);
            }
        }
    }

    float_append(out, &n, limit, 'p');
    float_append(out, &n, limit, exponent < 0 ? '-' : '+');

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
            float_append(out, &n, limit, rev[--rn]);
        }
    }

    out[n] = '\0';

    return n;
}

static size_t float_hex_body(char* out, size_t limit, double value, size_t precision,
                             int precision_set, int alternate) {
    uint64_t bits;
    uint64_t fraction;

    unsigned exponent_bits;
    int      exponent;

    uint64_t sig;

    memcpy(&bits, &value, sizeof bits);

    fraction      = bits & UINT64_C(0xfffffffffffff);
    exponent_bits = (unsigned) ((bits >> 52) & UINT64_C(0x7ff));

    if (exponent_bits == 0)
        exponent = fraction == 0 ? 0 : -1022;
    else
        exponent = (int) exponent_bits - 1023;

    sig = ((uint64_t) (exponent_bits != 0 ? 1 : 0) << 52) | fraction;

    return float_hex_emit(out, limit, sig, 13, exponent, precision, precision_set,
                          alternate);
}

static size_t float_hex_long_body(char* out, size_t limit, long double value,
                                  size_t precision, int precision_set, int alternate) {
    uint64_t sig = 0;

    int exponent = 0;

    if (value != 0.0L) {
        int e;

        float_split(value, &sig, &e);

        exponent = e - 3;

        if (exponent < LDBL_MIN_EXP - 4) {
            unsigned drop = (unsigned) (LDBL_MIN_EXP - 4 - exponent);

            exponent = LDBL_MIN_EXP - 4;
            sig      = drop < 64 ? sig >> drop : 0;
        }
    }

    return float_hex_emit(out, limit, sig, FLOAT_HEX_NIBBLES, exponent, precision,
                          precision_set, alternate);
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

static int float_round_carries(const char* text, const struct float_number* num,
                               size_t keep) {
    size_t i;

    if (keep == 0 || keep >= num->length)
        return 0;

    if (!float_rounds_up(text[keep], text[keep - 1],
                         float_tail_nonzero(text, num->length, keep + 1, num->sticky)))
        return 0;

    for (i = 0; i < keep; i++) {
        if (text[i] != '9')
            return 0;
    }

    return 1;
}

static size_t float_general_body(char* out, size_t limit, const struct float_number* num,
                                 size_t precision, int alternate) {
    size_t digits   = precision == 0 ? 1 : precision;
    int    exponent = num->exponent + float_round_carries(out, num, digits);
    size_t n;

    if (exponent < -4 || exponent >= (int) digits) {
        n = float_exp_body(out, limit, num, digits - 1, alternate);
    }
    else {
        size_t fixed_precision =
            (int) digits > exponent + 1 ? digits - (size_t) (exponent + 1) : 0;

        n = float_fixed_body(out, limit, num, fixed_precision, alternate);
    }

    if (!alternate)
        n = trim_general_exponent(out, n);

    return n;
}

static size_t float_body(char* out, size_t limit, long double value, int wide, char spec,
                         size_t precision, int precision_set, int alternate) {
    struct float_number num;

    enum float_class classify = float_classify(value);

    if (classify != FLOAT_FINITE) {
        const char* text =
            classify == FLOAT_NAN
                ? (spec == 'F' || spec == 'E' || spec == 'G' ? "NAN" : "nan")
                : (spec == 'F' || spec == 'E' || spec == 'G' ? "INF" : "inf");

        memcpy(out, text, 4);

        return 3;
    }

    if (spec == 'a' || spec == 'A') {
        if (wide)
            return float_hex_long_body(out, limit, value, precision, precision_set,
                                       alternate);

        return float_hex_body(out, limit, (double) value, precision, precision_set,
                              alternate);
    }

    if (!precision_set)
        precision = 6;

    if (value == 0.0L) {
        out[0]       = '0';
        num.length   = 1;
        num.exponent = 0;
        num.sticky   = 0;
    }
    else {
        size_t cap = limit + FLOAT_BODY_SLACK;

        if (spec == 'e' || spec == 'E' || spec == 'g' || spec == 'G') {
            if (precision > limit - FLOAT_EXP_RESERVE)
                precision = limit > FLOAT_EXP_RESERVE ? limit - FLOAT_EXP_RESERVE : 0;

            if (cap > precision + FLOAT_BODY_SLACK)
                cap = precision + FLOAT_BODY_SLACK;
        }
        else if (precision > limit - 2) {
            precision = limit > 2 ? limit - 2 : 0;
        }

        float_expand(out, cap, value, &num);
    }

    if (spec == 'f' || spec == 'F')
        return float_fixed_body(out, limit, &num, precision, alternate);

    if (spec == 'e' || spec == 'E')
        return float_exp_body(out, limit, &num, precision, alternate);

    return float_general_body(out, limit, &num, precision, alternate);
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
            int w = va_arg(ap, int);

            p++;

            if (w < 0) {
                /* -(long long) w cannot overflow, not even for INT_MIN */
                left  = 1;
                width = (int) field_clamp((size_t) (-(long long) w));
            }
            else {
                width = (int) field_clamp((size_t) w);
            }
        }
        else {
            while (isdigit((unsigned char) *p)) {
                width = (int) field_clamp((size_t) width * 10 + (size_t) (*p - '0'));

                p++;
            }
        }

        if (*p == '.') { /* precision */
            p++;

            if (*p == '*') {
                int pv = va_arg(ap, int);

                p++;

                /* a negative precision, INT_MIN included, means "omitted";
                   no negation is ever performed */
                if (pv >= 0) {
                    prec     = field_clamp((size_t) pv);
                    prec_set = 1;
                }
            }
            else {
                prec     = 0;
                prec_set = 1;

                while (isdigit((unsigned char) *p)) {
                    prec = field_clamp(prec * 10 + (size_t) (*p - '0'));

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
            char        body_buf[FLOAT_BODY_SIZE];
            long double value;
            size_t      limit;
            size_t      body_len;
            size_t      prefix_len;
            size_t      body_pad;
            size_t      i;
            int         negative;
            int         upper;
            int         zero_pad;
            int         pad_after_prefix;

            if (len_mod == 8) {
                value = va_arg(ap, long double);
                limit = FLOAT_LDBL_BODY_LIMIT;
            }
            else {
                value = va_arg(ap, double);
                limit = FLOAT_BODY_LIMIT;
            }

            negative = float_negative(value);
            upper    = spec == 'A' || spec == 'E' || spec == 'F' || spec == 'G';

            if (negative)
                value = -value;

            body_len   = float_body(body_buf, limit, value, len_mod == 8, spec, prec,
                                    prec_set, alt);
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
