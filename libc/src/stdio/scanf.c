#include "internal/stdio_pushback.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define SCAN_WIDE_MAX 8

enum { SCAN_TOKEN_CAP = 256 };

struct scan_input {
    int (*get)(void*);
    void*         data;
    size_t        count;
    int           input_eof;
    unsigned char pushback[SCAN_TOKEN_CAP];
    size_t        pushback_len;
};

struct string_input {
    const unsigned char* p;
};

static int string_get(void* data) {
    struct string_input* in = data;

    if (*in->p == '\0')
        return EOF;

    return *in->p++;
}

static int file_get(void* data) {
    return fgetc((FILE*) data);
}

static int scan_get(struct scan_input* in) {
    int c;

    if (in->pushback_len != 0) {
        in->input_eof = 0;

        in->count++;

        return in->pushback[--in->pushback_len];
    }

    c = in->get(in->data);
    if (c == EOF)
        in->input_eof = 1;
    else
        in->count++;

    return c;
}

static void scan_unget(struct scan_input* in, int c) {
    if (c == EOF || in->pushback_len == SCAN_TOKEN_CAP)
        return;

    in->pushback[in->pushback_len++] = (unsigned char) c;
    in->input_eof                    = 0;

    if (in->count != 0)
        in->count--;
}

static void scan_push_back(struct scan_input* in, const char* text) {
    size_t n = strlen(text);

    while (n != 0) {
        scan_unget(in, (unsigned char) text[--n]);
    }
}

static void scan_unget_bytes(struct scan_input* in, const char* bytes, size_t count) {
    while (count != 0) {
        scan_unget(in, (unsigned char) bytes[--count]);
    }
}

/*
 * Reads one multibyte character and converts it as mbrtowc(3) would.
 * Returns 1 when a wide character was stored, 0 at a clean end of input and
 * -1 when the sequence is malformed or incomplete; the bytes of the failed
 * attempt are pushed back so the caller's input position is unchanged.
 */
static int scan_wide_char(struct scan_input* in, wchar_t* out, mbstate_t* state) {
    char   bytes[SCAN_WIDE_MAX];
    size_t used = 0;

    while (used < sizeof bytes) {
        int c = scan_get(in);
        if (c == EOF) {
            if (used != 0) {
                scan_unget_bytes(in, bytes, used);

                errno = EILSEQ;

                return -1;
            }

            return 0;
        }

        size_t result;

        bytes[used++] = (char) c;
        result        = mbrtowc(out, &bytes[used - 1], 1, state);

        if (result == (size_t) -2)
            continue;

        if (result == (size_t) -1) {
            scan_unget_bytes(in, bytes, used);

            return -1;
        }

        return 1;
    }

    scan_unget_bytes(in, bytes, used);

    errno = EILSEQ;

    return -1;
}

static void skip_input_space(struct scan_input* in) {
    int c;

    do {
        c = scan_get(in);
    } while (c != EOF && isspace((unsigned char) c));

    scan_unget(in, c);
}

enum { SCANSET_BYTES = 256 / 8 };

struct scanset {
    unsigned char bits[SCANSET_BYTES];
    int           invert;
};

static void scanset_init(struct scanset* set) {
    memset(set->bits, 0, sizeof set->bits);

    set->invert = 0;
}

static void scanset_add(struct scanset* set, unsigned char c) {
    set->bits[c / 8] |= (unsigned char) (1u << (c % 8));
}

static int scanset_has(const struct scanset* set, int c) {
    unsigned char byte   = (unsigned char) c;
    int           member = (set->bits[byte / 8] >> (byte % 8)) & 1u;

    return set->invert ? !member : member;
}

static const char* parse_scanset(const char* format, struct scanset* set) {
    scanset_init(set);

    if (*format == '^') {
        set->invert = 1;

        format++;
    }

    if (*format == ']') { /* first ] is literal in a scanset */
        scanset_add(set, ']');

        format++;
    }

    while (*format != '\0' && *format != ']') {
        if (format[1] == '-' && format[2] != '\0' && format[2] != ']') {
            int c;

            for (c = (unsigned char) format[0]; c <= (unsigned char) format[2]; c++) {
                scanset_add(set, (unsigned char) c);
            }

            format += 3;
        }
        else {
            scanset_add(set, (unsigned char) *format);

            format++;
        }
    }

    return *format == ']' ? format + 1 : format;
}

static int conversion_width(const char** format) {
    int width = 0;

    while (isdigit((unsigned char) **format)) {
        if (width < 100000)
            width = width * 10 + (**format - '0');

        (*format)++;
    }

    return width;
}

struct scan_token {
    char   local[SCAN_TOKEN_CAP];
    char*  text;
    size_t len;
    size_t cap;
};

static void scan_token_init(struct scan_token* token) {
    token->text    = token->local;
    token->len     = 0;
    token->cap     = sizeof token->local;
    token->text[0] = '\0';
}

static void scan_token_free(struct scan_token* token) {
    if (token->text != token->local)
        free(token->text);
}

static int scan_token_grow(struct scan_token* token) {
    size_t cap = token->cap * 2;

    if (cap > token->cap) {
        char* text;

        if (token->text == token->local) {
            text = malloc(cap);
            if (text != NULL)
                memcpy(text, token->local, token->len + 1);
        }
        else {
            text = realloc(token->text, cap);
        }

        if (text != NULL) {
            token->text = text;
            token->cap  = cap;

            return 1;
        }
    }

    errno = ENOMEM;

    return 0;
}

static int scan_token_append(struct scan_token* token, char c) {
    if (token->len + 1 == token->cap && !scan_token_grow(token))
        return 0;

    token->text[token->len++] = c;
    token->text[token->len]   = '\0';

    return 1;
}

static int scan_token(struct scan_input* in, struct scan_token* token, int width,
                      int (*accept)(int), int skip_space) {
    int c;

    if (skip_space)
        skip_input_space(in);

    while (width == 0 || (int) token->len < width) {
        c = scan_get(in);

        if (c == EOF || !accept(c)) {
            scan_unget(in, c);
            break;
        }

        if (!scan_token_append(token, (char) c)) {
            scan_unget(in, c);

            return -1;
        }
    }

    return token->len != 0;
}

static int integer_char(int c) {
    return isalnum((unsigned char) c) || c == '+' || c == '-';
}

static int float_char(int c) {
    return isalnum((unsigned char) c) || c == '+' || c == '-' || c == '.';
}

static int parse_integer(const char* token, char spec, long long* signed_value,
                         unsigned long long* unsigned_value, const char** value_end) {
    int base = spec == 'i' ? 0 : spec == 'o' ? 8 : (spec == 'x' || spec == 'X') ? 16 : 10;

    char* end;

    if (spec == 'd' || spec == 'i')
        *signed_value = strtoll(token, &end, base);
    else
        *unsigned_value = strtoull(token, &end, base);

    *value_end = end;

    return end != token;
}

static void scan_return_pushback(struct scan_input* in) {
    size_t i;

    for (i = 0; i < in->pushback_len; i++) {
        if (__astia_file_pushback((FILE*) in->data, in->pushback[i]) == EOF)
            break;
    }

    in->pushback_len = 0;
}

static int scan_engine(struct scan_input* in, const char* format, va_list ap) {
    int assigned = 0;
    int matched  = 1;

    const char* p = format;

    while (*p != '\0' && matched) {
        if (isspace((unsigned char) *p)) {
            while (isspace((unsigned char) *p)) {
                p++;
            }

            skip_input_space(in);
            continue;
        }

        if (*p != '%') {
            int c = scan_get(in);

            if (c != (unsigned char) *p) {
                scan_unget(in, c);

                matched = 0;
            }

            p++;
            continue;
        }

        p++;

        if (*p == '%') {
            int c = scan_get(in);
            if (c != '%') {
                scan_unget(in, c);

                matched = 0;
            }

            p++;
            continue;
        }

        {
            int  suppress = 0;
            int  width;
            char length = 0;
            char spec;

            struct scan_token token;

            int ok = 0;

            scan_token_init(&token);

            if (*p == '*') {
                suppress = 1;

                p++;
            }

            width = conversion_width(&p);

            if (*p == 'h' || *p == 'l' || *p == 'L' || *p == 'z' || *p == 'j' ||
                *p == 't') {
                length = *p++;

                if ((length == 'h' && *p == 'h') || (length == 'l' && *p == 'l')) {
                    p++;

                    length = length == 'h' ? 'H' : 'L';
                }
            }

            spec = *p++;

            if (spec == 'd' || spec == 'i' || spec == 'o' || spec == 'u' || spec == 'x' ||
                spec == 'X' || spec == 'p') {
                if (spec == 'p') {
                    char* end;

                    unsigned long long value;

                    ok = scan_token(in, &token, width, integer_char, 1) > 0;
                    if (ok) {
                        value = strtoull(token.text, &end, 16);

                        if (end == token.text) {
                            scan_push_back(in, token.text);

                            ok = 0;
                        }
                        else {
                            scan_push_back(in, end);
                        }
                    }

                    if (ok && !suppress)
                        *va_arg(ap, void**) = (void*) (uintptr_t) value;
                }
                else {
                    long long          signed_value   = 0;
                    unsigned long long unsigned_value = 0;

                    ok = scan_token(in, &token, width, integer_char, 1) > 0;
                    if (ok) {
                        const char* end;

                        ok = parse_integer(token.text, spec, &signed_value,
                                           &unsigned_value, &end);

                        scan_push_back(in, ok ? end : token.text);
                    }

                    if (ok && !suppress) {
                        if (spec == 'd' || spec == 'i') {
                            if (length == 'L')
                                *va_arg(ap, long long*) = signed_value;
                            else if (length == 'l')
                                *va_arg(ap, long*) = (long) signed_value;
                            else if (length == 'H')
                                *va_arg(ap, signed char*) = (signed char) signed_value;
                            else if (length == 'h')
                                *va_arg(ap, short*) = (short) signed_value;
                            else if (length == 'z')
                                *va_arg(ap, long*) = (long) signed_value;
                            else if (length == 'j')
                                *va_arg(ap, intmax_t*) = (intmax_t) signed_value;
                            else if (length == 't')
                                *va_arg(ap, ptrdiff_t*) = (ptrdiff_t) signed_value;
                            else
                                *va_arg(ap, int*) = (int) signed_value;
                        }
                        else {
                            if (length == 'L')
                                *va_arg(ap, unsigned long long*) = unsigned_value;
                            else if (length == 'l')
                                *va_arg(ap, unsigned long*) =
                                    (unsigned long) unsigned_value;
                            else if (length == 'H')
                                *va_arg(ap, unsigned char*) =
                                    (unsigned char) unsigned_value;
                            else if (length == 'h')
                                *va_arg(ap, unsigned short*) =
                                    (unsigned short) unsigned_value;
                            else if (length == 'z')
                                *va_arg(ap, size_t*) = (size_t) unsigned_value;
                            else if (length == 'j')
                                *va_arg(ap, uintmax_t*) = (uintmax_t) unsigned_value;
                            else if (length == 't')
                                *va_arg(ap, size_t*) = (size_t) unsigned_value;
                            else
                                *va_arg(ap, unsigned int*) =
                                    (unsigned int) unsigned_value;
                        }
                    }
                }
            }
            else if (spec == 'f' || spec == 'e' || spec == 'E' || spec == 'g' ||
                     spec == 'G' || spec == 'a' || spec == 'A') {
                char* end;

                int converted;

                ok = scan_token(in, &token, width, float_char, 1) > 0;

                if (length == 'L') {
                    long double value = strtold(token.text, &end);

                    converted = ok && end != token.text;

                    if (converted && !suppress)
                        *va_arg(ap, long double*) = value;
                }
                else if (length == 'l') {
                    double value = strtod(token.text, &end);

                    converted = ok && end != token.text;

                    if (converted && !suppress)
                        *va_arg(ap, double*) = value;
                }
                else {
                    float value = strtof(token.text, &end);

                    converted = ok && end != token.text;

                    if (converted && !suppress)
                        *va_arg(ap, float*) = value;
                }

                if (converted)
                    scan_push_back(in, end);
                else if (ok)
                    scan_push_back(in, token.text);

                ok = converted;
            }
            else if (spec == 'c') {
                int n = width == 0 ? 1 : width;
                int i;

                ok = 1;

                if (length == 'l') {
                    wint_t*   dest = suppress ? NULL : va_arg(ap, wint_t*);
                    mbstate_t state;

                    memset(&state, 0, sizeof state);

                    for (i = 0; i < n; i++) {
                        wchar_t wc;
                        int     result = scan_wide_char(in, &wc, &state);

                        if (result <= 0) {
                            ok = 0;

                            break;
                        }

                        if (!suppress)
                            dest[i] = (wint_t) wc;
                    }
                }
                else {
                    char* dest = suppress ? NULL : va_arg(ap, char*);

                    for (i = 0; i < n; i++) {
                        int c = scan_get(in);
                        if (c == EOF) {
                            ok = 0;

                            break;
                        }

                        if (!suppress)
                            dest[i] = (char) c;
                    }
                }
            }
            else if (spec == 's' || spec == '[') {
                struct scanset set;

                size_t n = 0;
                int    c;

                if (spec == '[') {
                    p = parse_scanset(p, &set);
                }
                else {
                    scanset_init(&set);

                    set.invert = 1;
                }

                if (spec == 's')
                    skip_input_space(in);

                if (length == 'l') {
                    wchar_t*  dest = suppress ? NULL : va_arg(ap, wchar_t*);
                    mbstate_t state;

                    memset(&state, 0, sizeof state);

                    while (width == 0 || (int) n < width) {
                        wchar_t wc;
                        int     result;

                        c = scan_get(in);

                        if (c == EOF)
                            break;

                        if (spec == 's' ? isspace((unsigned char) c)
                                        : !scanset_has(&set, c)) {
                            scan_unget(in, c);

                            break;
                        }

                        scan_unget(in, c);

                        result = scan_wide_char(in, &wc, &state);
                        if (result <= 0)
                            break;

                        if (!suppress)
                            dest[n] = wc;

                        n++;
                    }

                    ok = n != 0;

                    if (ok && !suppress)
                        dest[n] = L'\0';
                }
                else {
                    char* dest = suppress ? NULL : va_arg(ap, char*);

                    while (width == 0 || (int) n < width) {
                        c = scan_get(in);

                        if (c == EOF || (spec == 's' ? isspace((unsigned char) c)
                                                     : !scanset_has(&set, c))) {
                            scan_unget(in, c);

                            break;
                        }

                        if (!suppress)
                            dest[n] = (char) c;

                        n++;
                    }

                    ok = n != 0;

                    if (ok && !suppress)
                        dest[n] = '\0';
                }
            }
            else if (spec == 'n') {
                /*
                 * %n stores the number of characters consumed by this call so
                 * far.  Streams here are byte-oriented (there is no fwide), so
                 * the count is in bytes; %lc and %ls count the bytes they
                 * decoded, not the resulting wide characters.  Assignment
                 * suppression with %n is undefined, so treat it as a matching
                 * failure.
                 */
                if (suppress) {
                    ok = 0;
                }
                else {
                    if (length == 'H')
                        *va_arg(ap, signed char*) = (signed char) in->count;
                    else if (length == 'h')
                        *va_arg(ap, short*) = (short) in->count;
                    else if (length == 'l')
                        *va_arg(ap, long*) = (long) in->count;
                    else if (length == 'L')
                        *va_arg(ap, long long*) = (long long) in->count;
                    else if (length == 'z')
                        *va_arg(ap, size_t*) = in->count;
                    else if (length == 'j')
                        *va_arg(ap, intmax_t*) = (intmax_t) in->count;
                    else if (length == 't')
                        *va_arg(ap, ptrdiff_t*) = (ptrdiff_t) in->count;
                    else
                        *va_arg(ap, int*) = (int) in->count;

                    ok = 1;
                }
            }
            else {
                matched = 0;

                continue;
            }

            if (!ok)
                matched = 0;
            else if (!suppress && spec != 'n')
                assigned++;

            scan_token_free(&token);
        }
    }

    return assigned == 0 && in->input_eof ? EOF : assigned;
}

int vsscanf(const char* input, const char* format, va_list ap) {
    struct string_input data = {(const unsigned char*) input};
    struct scan_input   in   = {0};

    in.get  = string_get;
    in.data = &data;

    return scan_engine(&in, format, ap);
}

int sscanf(const char* input, const char* format, ...) {
    va_list ap;

    int rc;

    va_start(ap, format);

    rc = vsscanf(input, format, ap);

    va_end(ap);

    return rc;
}

int vfscanf(FILE* stream, const char* format, va_list ap) {
    struct scan_input in = {0};

    int rc;

    if (stream == NULL)
        return EOF;

    in.get  = file_get;
    in.data = stream;

    rc = scan_engine(&in, format, ap);

    scan_return_pushback(&in);

    return rc;
}

int fscanf(FILE* stream, const char* format, ...) {
    va_list ap;

    int rc;

    va_start(ap, format);

    rc = vfscanf(stream, format, ap);

    va_end(ap);

    return rc;
}

int vscanf(const char* format, va_list ap) {
    return vfscanf(stdin, format, ap);
}

int scanf(const char* format, ...) {
    va_list ap;

    int rc;

    va_start(ap, format);

    rc = vscanf(format, ap);

    va_end(ap);

    return rc;
}
