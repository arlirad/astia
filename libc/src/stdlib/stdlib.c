#include <sys/stat.h>
#include <sys/wait.h>

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern char** environ;

/*
 * The initial environ vector belongs to the process image and putenv()
 * strings stay owned by the caller; only vectors built here and setenv()
 * copies may be released.  Tracking both keeps the replacement path from
 * leaking while never handing a caller-owned pointer to free().
 */
static char** environment_owned_vector;
static char** environment_owned_entries;
static size_t environment_owned_count;
static size_t environment_owned_capacity;

static int environment_name_matches(const char* entry, const char* name, size_t length) {
    return strncmp(entry, name, length) == 0 && entry[length] == '=';
}

static int environment_vector_contains(char** vector, char* entry) {
    char** item;

    for (item = vector; *item != NULL; ++item) {
        if (*item == entry)
            return 1;
    }

    return 0;
}

static int environment_owned_add(char* entry) {
    size_t capacity = environment_owned_capacity;

    char** entries;

    if (environment_owned_count == capacity) {
        capacity = capacity == 0 ? 8 : capacity * 2;
        entries =
            (char**) realloc(environment_owned_entries, capacity * sizeof(*entries));
        if (entries == NULL)
            return -1;

        environment_owned_entries  = entries;
        environment_owned_capacity = capacity;
    }

    environment_owned_entries[environment_owned_count++] = entry;

    return 0;
}

static void environment_owned_prune(char** vector) {
    size_t kept = 0;

    size_t i;

    for (i = 0; i < environment_owned_count; ++i) {
        char* entry = environment_owned_entries[i];

        if (environment_vector_contains(vector, entry))
            environment_owned_entries[kept++] = entry;
        else
            free(entry);
    }

    environment_owned_count = kept;
}

static void environment_replace_vector(char** next) {
    char** previous = environ;

    if (previous != NULL && previous == environment_owned_vector)
        free(previous);

    environ                  = next;
    environment_owned_vector = next;
}

char* mkdtemp(char* template) {
    static const char alphabet[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    const size_t length = template != NULL ? strlen(template) : 0;

    if (length < 6 || strcmp(template + length - 6, "XXXXXX") != 0) {
        errno = EINVAL;

        return NULL;
    }

    for (int attempt = 0; attempt < 64; ++attempt) {
        for (size_t i = 0; i < 6; ++i) {
            template[length - 6 + i] = alphabet[arc4random_uniform(sizeof alphabet - 1)];
        }

        if (mkdir(template, 0700) == 0)
            return template;

        if (errno != EEXIST)
            return NULL;
    }

    errno = EEXIST;

    return NULL;
}

int system(const char* command) {
    if (command == NULL)
        return 1;

    const pid_t pid = fork();
    if (pid < 0)
        return -1;

    if (pid == 0) {
        char* const argv[] = {(char*) "/bin/sh", (char*) "-c", (char*) command, NULL};

        execve("/bin/sh", argv, environ);
        _exit(127);
    }

    int status;

    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            return -1;
    }

    return status;
}

char* getenv(const char* name) {
    size_t length;

    char** item;

    if (name == NULL || *name == '\0' || strchr(name, '=') != NULL)
        return NULL;

    length = strlen(name);

    for (item = environ; item != NULL && *item != NULL; ++item) {
        if (environment_name_matches(*item, name, length))
            return *item + length + 1;
    }

    return NULL;
}

static int environment_update(const char* name, const char* value, int remove,
                              int overwrite, char* replacement) {
    size_t length = strlen(name);
    size_t count  = 0;
    size_t match  = (size_t) -1;

    char** item;
    char** next;

    size_t i;
    size_t matches               = 0;
    int    allocated_replacement = 0;

    for (item = environ; item != NULL && *item != NULL; ++item, ++count) {
        if (environment_name_matches(*item, name, length)) {
            if (match == (size_t) -1)
                match = count;

            ++matches;
        }
    }

    if (match != (size_t) -1 && !remove && !overwrite)
        return 0;

    if (!remove && (replacement == NULL)) {
        size_t value_length = strlen(value);

        replacement = (char*) malloc(length + value_length + 2);
        if (replacement == NULL) {
            errno = ENOMEM;

            return -1;
        }

        memcpy(replacement, name, length);

        replacement[length] = '=';

        memcpy(replacement + length + 1, value, value_length + 1);

        allocated_replacement = 1;
    }

    next = (char**) malloc((count - matches + (remove ? 0 : 1) + 1) * sizeof(*next));
    if (next == NULL) {
        if (allocated_replacement)
            free(replacement);

        errno = ENOMEM;

        return -1;
    }

    size_t out_count = 0;

    for (i = 0; i < count; ++i) {
        if (environment_name_matches(environ[i], name, length))
            continue;

        next[out_count++] = environ[i];
    }

    if (!remove)
        next[out_count++] = replacement;

    next[out_count] = NULL;

    if (allocated_replacement && environment_owned_add(replacement) != 0) {
        free(next);
        free(replacement);

        errno = ENOMEM;

        return -1;
    }

    environment_owned_prune(next);
    environment_replace_vector(next);

    return 0;
}

int setenv(const char* name, const char* value, int overwrite) {
    if (name == NULL || *name == '\0' || strchr(name, '=') != NULL || value == NULL) {
        errno = EINVAL;

        return -1;
    }

    return environment_update(name, value, 0, overwrite != 0, NULL);
}

int unsetenv(const char* name) {
    if (name == NULL || *name == '\0' || strchr(name, '=') != NULL) {
        errno = EINVAL;

        return -1;
    }

    return environment_update(name, "", 1, 1, NULL);
}

int putenv(char* string) {
    char* equals;
    char* name;

    int result;

    if (string == NULL || (equals = strchr(string, '=')) == NULL || equals == string) {
        errno = EINVAL;

        return -1;
    }

    name = (char*) malloc((size_t) (equals - string) + 1);
    if (name == NULL) {
        errno = ENOMEM;

        return -1;
    }

    memcpy(name, string, (size_t) (equals - string));

    name[equals - string] = '\0';
    result                = environment_update(name, equals + 1, 0, 1, string);

    free(name);

    return result;
}

/*
 * Everything here is either pure (conversions, abs, bsearch) or has
 * state that is *defined* to be shared: see the rand/strtol notes below.
 * errno usage goes through the thread-local macro in <errno.h>.
 */

/*
 * Shared base-2..36 parser: whitespace, sign, prefix, digits, and a
 * saturating accumulator.  Once out of range it keeps *consuming* digits
 * (so endptr lands past the number) but stops accumulating.  No static
 * state — the whole result goes back through out-parameters, so two
 * threads can parse at once without knowing about each other.
 */
static void strto_impl(const char* nptr, char** endptr, int base, unsigned long* out,
                       int* negative, int* overflow) {
    const char* s = nptr;

    unsigned long acc = 0;
    int           any = 0;

    *negative = 0;
    *overflow = 0;

    while (isspace((unsigned char) *s)) {
        s++;
    }

    if (*s == '+' || *s == '-') {
        *negative = (*s == '-');

        s++;
    }

    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') &&
        isxdigit((unsigned char) s[2])) {
        s += 2;
        base = 16;
    }
    else if (base == 0) {
        base = (s[0] == '0') ? 8 : 10;
    }

    for (;; s++) {
        unsigned char c = (unsigned char) *s;
        int           digit;

        if (isdigit(c))
            digit = c - '0';
        else if (isalpha(c))
            digit = tolower(c) - 'a' + 10;
        else
            break;

        if (digit >= base)
            break;

        any = 1;

        if (!*overflow) {
            if (acc > (ULONG_MAX - (unsigned long) digit) / (unsigned long) base)
                *overflow = 1;
            else
                acc = acc * (unsigned long) base + (unsigned long) digit;
        }
    }

    *out = acc;

    if (endptr)
        *endptr = (char*) (any ? s : nptr);
}

long strtol(const char* nptr, char** endptr, int base) {
    unsigned long acc;
    int           negative, overflow;

    if (base != 0 && (base < 2 || base > 36)) { /* undefined; be predictable */
        if (endptr)
            *endptr = (char*) nptr;

        return 0;
    }

    strto_impl(nptr, endptr, base, &acc, &negative, &overflow);

    if (!overflow) {
        unsigned long limit = (unsigned long) LONG_MAX + (negative ? 1UL : 0UL);

        if (acc > limit) {
            overflow = 1;
        }
        else if (negative) {
            if (acc == (unsigned long) LONG_MAX + 1UL)
                return LONG_MIN; /* magnitude of LONG_MIN */

            return -(long) acc;
        }
        else {
            return (long) acc;
        }
    }

    errno = ERANGE; /* thread-local slot */

    return negative ? LONG_MIN : LONG_MAX;
}

unsigned long strtoul(const char* nptr, char** endptr, int base) {
    unsigned long acc;
    int           negative, overflow;

    if (base != 0 && (base < 2 || base > 36)) {
        if (endptr)
            *endptr = (char*) nptr;

        return 0;
    }

    strto_impl(nptr, endptr, base, &acc, &negative, &overflow);

    if (overflow) {
        errno = ERANGE;

        return ULONG_MAX;
    }

    return negative ? 0UL - acc : acc;
}

static void strtoull_impl(const char* nptr, char** endptr, int base,
                          unsigned long long* out, int* negative, int* overflow) {
    const char* s = nptr;

    unsigned long long acc = 0;
    int                any = 0;

    *negative = 0;
    *overflow = 0;

    while (isspace((unsigned char) *s)) {
        s++;
    }

    if (*s == '+' || *s == '-') {
        *negative = (*s == '-');

        s++;
    }

    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') &&
        isxdigit((unsigned char) s[2])) {
        s += 2;
        base = 16;
    }
    else if (base == 0) {
        base = (s[0] == '0') ? 8 : 10;
    }

    for (;; s++) {
        unsigned char c = (unsigned char) *s;
        int           digit;

        if (isdigit(c))
            digit = c - '0';
        else if (isalpha(c))
            digit = tolower(c) - 'a' + 10;
        else
            break;

        if (digit >= base)
            break;

        any = 1;

        if (!*overflow) {
            if (acc >
                (ULLONG_MAX - (unsigned long long) digit) / (unsigned long long) base)
                *overflow = 1;
            else
                acc = acc * (unsigned long long) base + (unsigned long long) digit;
        }
    }

    *out = acc;

    if (endptr)
        *endptr = (char*) (any ? s : nptr);
}

long long strtoll(const char* nptr, char** endptr, int base) {
    unsigned long long acc;
    int                negative, overflow;

    if (base != 0 && (base < 2 || base > 36)) {
        if (endptr)
            *endptr = (char*) nptr;

        return 0;
    }

    strtoull_impl(nptr, endptr, base, &acc, &negative, &overflow);

    if (!overflow) {
        unsigned long long limit =
            (unsigned long long) LLONG_MAX + (negative ? 1ULL : 0ULL);

        if (acc <= limit) {
            if (negative) {
                if (acc == (unsigned long long) LLONG_MAX + 1ULL)
                    return LLONG_MIN;

                return -(long long) acc;
            }

            return (long long) acc;
        }
    }

    errno = ERANGE;

    return negative ? LLONG_MIN : LLONG_MAX;
}

unsigned long long strtoull(const char* nptr, char** endptr, int base) {
    unsigned long long acc;
    int                negative, overflow;

    if (base != 0 && (base < 2 || base > 36)) {
        if (endptr)
            *endptr = (char*) nptr;

        return 0;
    }

    strtoull_impl(nptr, endptr, base, &acc, &negative, &overflow);

    if (overflow) {
        errno = ERANGE;

        return ULLONG_MAX;
    }

    return negative ? 0ULL - acc : acc;
}

intmax_t imaxabs(intmax_t value) {
    return value < 0 ? -value : value;
}

imaxdiv_t imaxdiv(intmax_t numerator, intmax_t denominator) {
    imaxdiv_t result = {numerator / denominator, numerator % denominator};

    return result;
}

intmax_t strtoimax(const char* string, char** end, int base) {
    return (intmax_t) strtoll(string, end, base);
}

uintmax_t strtoumax(const char* string, char** end, int base) {
    return (uintmax_t) strtoull(string, end, base);
}

static int ascii_equal_ci(const char* a, const char* b, size_t n) {
    size_t i;

    for (i = 0; i < n; i++) {
        if (tolower((unsigned char) a[i]) != tolower((unsigned char) b[i]))
            return 0;
    }

    return 1;
}

static long double scale_decimal(long double value, int exponent) {
    long double  factor   = 10.0L;
    int          negative = exponent < 0;
    unsigned int n        = (unsigned int) (negative ? -exponent : exponent);

    while (n != 0) {
        if (n & 1U)
            value = negative ? value / factor : value * factor;

        factor *= factor;
        n >>= 1;
    }

    return value;
}

static int hex_digit_value(int c) {
    if (c >= '0' && c <= '9')
        return c - '0';

    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;

    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;

    return -1;
}

static long double scale_binary(long double value, int exponent) {
    long double  factor   = 2.0L;
    int          negative = exponent < 0;
    unsigned int n        = (unsigned int) (negative ? -exponent : exponent);

    while (n != 0) {
        if (n & 1U)
            value = negative ? value / factor : value * factor;

        factor *= factor;
        n >>= 1;
    }

    return value;
}

enum floating_kind {
    FLOATING_FINITE,
    FLOATING_INFINITE,
    FLOATING_NAN,
};

struct floating_parts {
    uint64_t mantissa;
    int      exponent;
    int      binary;
    int      negative;
    int      nonzero;
    int      kind;
};

static void floating_add_digit(uint64_t* mantissa, int* dropped, int* nonzero,
                               unsigned int digit, unsigned int base) {
    if (digit != 0)
        *nonzero = 1;

    if (*mantissa > (UINT64_MAX - digit) / base) {
        (*dropped)++;

        return;
    }

    *mantissa = *mantissa * base + digit;
}

static void parse_floating(const char* nptr, char** endptr,
                           struct floating_parts* parts) {
    const char* s = nptr;

    uint64_t mantissa = 0;

    int negative          = 0;
    int exponent          = 0;
    int exponent_negative = 0;
    int any               = 0;
    int nonzero           = 0;
    int dropped           = 0;
    int frac_digits       = 0;

    memset(parts, 0, sizeof *parts);

    while (isspace((unsigned char) *s)) {
        s++;
    }

    if (*s == '+' || *s == '-') {
        negative = (*s == '-');

        s++;
    }

    if (ascii_equal_ci(s, "infinity", 8)) {
        parts->kind     = FLOATING_INFINITE;
        parts->negative = negative;

        if (endptr)
            *endptr = (char*) (s + 8);

        return;
    }

    if (ascii_equal_ci(s, "inf", 3)) {
        parts->kind     = FLOATING_INFINITE;
        parts->negative = negative;

        if (endptr)
            *endptr = (char*) (s + 3);

        return;
    }

    if (ascii_equal_ci(s, "nan", 3)) {
        parts->kind = FLOATING_NAN;

        if (endptr)
            *endptr = (char*) (s + 3);

        return;
    }

    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        const char* hex_start = s;

        int binary_exponent = 0;
        int binary_negative = 0;
        int digit;

        s += 2;

        while ((digit = hex_digit_value((unsigned char) *s)) >= 0) {
            floating_add_digit(&mantissa, &dropped, &nonzero, (unsigned int) digit, 16);

            s++;

            any = 1;
        }

        if (*s == '.') {
            s++;

            while ((digit = hex_digit_value((unsigned char) *s)) >= 0) {
                floating_add_digit(&mantissa, &dropped, &nonzero, (unsigned int) digit,
                                   16);

                frac_digits++;
                s++;

                any = 1;
            }
        }

        if (any) {
            if (*s == 'p' || *s == 'P') {
                const char* exponent_start = s;

                int have_exponent = 0;

                s++;

                if (*s == '+' || *s == '-') {
                    binary_negative = (*s == '-');

                    s++;
                }

                while (isdigit((unsigned char) *s)) {
                    if (binary_exponent < 10000)
                        binary_exponent = binary_exponent * 10 + (*s - '0');

                    s++;

                    have_exponent = 1;
                }

                if (!have_exponent) {
                    s               = exponent_start;
                    binary_negative = 0;
                }
            }

            parts->mantissa = mantissa;
            parts->exponent = 4 * (dropped - frac_digits) +
                              (binary_negative ? -binary_exponent : binary_exponent);
            parts->binary   = 1;
            parts->negative = negative;
            parts->nonzero  = nonzero;
            parts->kind     = FLOATING_FINITE;

            if (endptr)
                *endptr = (char*) s;

            return;
        }

        s = hex_start;
    }

    while (isdigit((unsigned char) *s)) {
        floating_add_digit(&mantissa, &dropped, &nonzero, (unsigned int) (*s - '0'), 10);

        s++;

        any = 1;
    }

    if (*s == '.') {
        s++;

        while (isdigit((unsigned char) *s)) {
            floating_add_digit(&mantissa, &dropped, &nonzero, (unsigned int) (*s - '0'),
                               10);

            frac_digits++;
            s++;

            any = 1;
        }
    }

    if (!any) {
        if (endptr)
            *endptr = (char*) nptr;

        return;
    }

    exponent = dropped - frac_digits;

    if (*s == 'e' || *s == 'E') {
        const char* ep = s++;

        int e        = 0;
        int have_exp = 0;

        if (*s == '+' || *s == '-') {
            exponent_negative = (*s == '-');

            s++;
        }

        while (isdigit((unsigned char) *s)) {
            if (e < 10000)
                e = e * 10 + (*s - '0');

            s++;

            have_exp = 1;
        }

        if (!have_exp) {
            s                 = ep;
            exponent_negative = 0;
        }
        else {
            exponent += exponent_negative ? -e : e;
        }
    }

    parts->mantissa = mantissa;
    parts->exponent = exponent;
    parts->binary   = 0;
    parts->negative = negative;
    parts->nonzero  = nonzero;
    parts->kind     = FLOATING_FINITE;

    if (endptr)
        *endptr = (char*) s;
}

static long double floating_special(int kind) {
    uint64_t bits = kind == FLOATING_INFINITE ? UINT64_C(0x7ff0000000000000)
                                              : UINT64_C(0x7ff8000000000000);

    double value;

    memcpy(&value, &bits, sizeof value);

    return (long double) value;
}

static long double floating_magnitude(const struct floating_parts* parts) {
    long double value;

    if (parts->kind != FLOATING_FINITE)
        return floating_special(parts->kind);

    value = (long double) parts->mantissa;

    if (parts->binary)
        return scale_binary(value, parts->exponent);

    return scale_decimal(value, parts->exponent);
}

static int floating_underflowed(long double rounded, long double magnitude, int nonzero) {
    return rounded == 0.0L && (magnitude != 0.0L || nonzero);
}

double strtod(const char* nptr, char** endptr) {
    struct floating_parts parts;

    long double magnitude;
    double      result;

    parse_floating(nptr, endptr, &parts);

    magnitude = floating_magnitude(&parts);

    if (parts.kind != FLOATING_FINITE)
        return parts.negative ? -magnitude : magnitude;

    if (magnitude > (long double) DBL_MAX) {
        errno  = ERANGE;
        result = HUGE_VAL;
    }
    else {
        result = (double) magnitude;

        if (floating_underflowed((long double) result, magnitude, parts.nonzero))
            errno = ERANGE;
    }

    return parts.negative ? -result : result;
}

float strtof(const char* nptr, char** endptr) {
    struct floating_parts parts;

    long double magnitude;
    float       result;

    parse_floating(nptr, endptr, &parts);

    magnitude = floating_magnitude(&parts);

    if (parts.kind != FLOATING_FINITE)
        return parts.negative ? -(float) magnitude : (float) magnitude;

    result = (float) magnitude;

    if (magnitude > (long double) FLT_MAX) {
        if (result > FLT_MAX)
            errno = ERANGE;
    }
    else if (floating_underflowed((long double) result, magnitude, parts.nonzero)) {
        errno = ERANGE;
    }

    return parts.negative ? -result : result;
}

long double strtold(const char* nptr, char** endptr) {
    struct floating_parts parts;

    long double magnitude;

    parse_floating(nptr, endptr, &parts);

    magnitude = floating_magnitude(&parts);

    if (parts.kind != FLOATING_FINITE)
        return parts.negative ? -magnitude : magnitude;

    if (magnitude > (long double) LDBL_MAX)
        errno = ERANGE;
    else if (floating_underflowed(magnitude, magnitude, parts.nonzero))
        errno = ERANGE;

    return parts.negative ? -magnitude : magnitude;
}

double atof(const char* nptr) {
    return strtod(nptr, NULL);
}

int atoi(const char* nptr) {
    return (int) strtol(nptr, NULL, 10);
}

long atol(const char* nptr) {
    return strtol(nptr, NULL, 10);
}

int abs(int j) {
    return j < 0 ? -j : j;
}

long labs(long j) {
    return j < 0 ? -j : j;
}

/* ------------------------------------------------------------------ sorting */

static void swap_bytes(char* a, char* b, size_t w) {
    while (w--) {
        char t = *a;

        *a++ = *b;
        *b++ = t;
    }
}

static void insertion_sort(char* base, size_t n, size_t w,
                           int (*cmp)(const void*, const void*)) {
    size_t i, j;

    for (i = 1; i < n; i++) {
        for (j = i; j > 0 && cmp(base + j * w, base + (j - 1) * w) < 0; j--) {
            swap_bytes(base + j * w, base + (j - 1) * w, w);
        }
    }
}

/*
 * Quicksort with median-of-three pivot and an insertion-sort cutoff.
 * Recurse into the smaller partition, loop on the larger one, so stack
 * depth stays logarithmic even on adversarial input.  Stateless apart
 * from its own stack: concurrent qsorts on *disjoint* arrays are safe;
 * one array shared across threads is the caller's problem (as everywhere).
 */
static void quicksort(char* base, size_t n, size_t w,
                      int (*cmp)(const void*, const void*)) {
    while (n > 8) {
        char* lo  = base;
        char* hi  = base + (n - 1) * w;
        char* mid = base + (n / 2) * w;

        size_t store = 0;
        size_t j;

        /* order lo <= mid <= hi, then park the median (mid) at hi */
        if (cmp(lo, mid) > 0)
            swap_bytes(lo, mid, w);

        if (cmp(lo, hi) > 0)
            swap_bytes(lo, hi, w);

        if (cmp(mid, hi) > 0)
            swap_bytes(mid, hi, w);

        swap_bytes(mid, hi, w);

        /* Lomuto partition around the pivot at hi */
        for (j = 0; j < n - 1; j++) {
            if (cmp(base + j * w, hi) < 0) {
                swap_bytes(base + store * w, base + j * w, w);
                store++;
            }
        }

        swap_bytes(base + store * w, hi, w);

        if (store < n - 1 - store) {
            quicksort(base, store, w, cmp);

            base += (store + 1) * w;
            n -= store + 1;
        }
        else {
            quicksort(base + (store + 1) * w, n - store - 1, w, cmp);

            n = store;
        }
    }

    insertion_sort(base, n, w, cmp);
}

void qsort(void* base, size_t nmemb, size_t size,
           int (*compar)(const void*, const void*)) {
    if (nmemb > 1 && size > 0)
        quicksort((char*) base, nmemb, size, compar);
}

void* bsearch(const void* key, const void* base, size_t nmemb, size_t size,
              int (*compar)(const void*, const void*)) {
    size_t lo = 0;
    size_t hi = nmemb;

    if (size == 0)
        return NULL;

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;

        const char* elem = (const char*) base + mid * size;

        int c = compar(key, elem);
        if (c > 0)
            lo = mid + 1;
        else if (c < 0)
            hi = mid;
        else
            return (void*) elem; /* explicit cast from const char* */
    }

    return NULL;
}

/* -------------------------------------------------------------------- random */

/*
 * The sequence is *specified* to be shared state (one seed, one stream),
 * so this stays a plain global — making it per-thread would silently
 * change "srand once, rand everywhere" semantics.  Concurrent calls race;
 * a locked rand() or a rand_r-style reentrant entry point comes with the
 * thread runtime, same as everyone else's answer to this.
 */
static unsigned long rand_state = 1;

int rand(void) {
    rand_state = rand_state * 1103515245UL + 12345UL;

    return (int) ((rand_state / 65536UL) % (RAND_MAX + 1UL));
}

void srand(unsigned seed) {
    rand_state = seed;
}

/* ------------------------------------------------------------------- program */

void abort(void) {
    sigset_t         unblock;
    struct sigaction action = {0};

    if (sigemptyset(&unblock) == 0 && sigaddset(&unblock, SIGABRT) == 0)
        (void) sigprocmask(SIG_UNBLOCK, &unblock, NULL);

    (void) raise(SIGABRT);

    action.sa_handler = SIG_DFL;

    (void) sigemptyset(&action.sa_mask);
    (void) sigaction(SIGABRT, &action, NULL);

    (void) raise(SIGABRT);

    _Exit(127);
}

/* The freestanding CRT does not retain argv[0]; ports only use this for
 * diagnostics, so a stable name is better than an uninitialised pointer. */
const char* getprogname(void) {
    return "astia";
}
