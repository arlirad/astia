#!/bin/sh
# Enforce the astia::strings rules from docs/7/strings.md.
#
# The only string types are astia::strings::string and astia::string_view. The
# string_*-prefixed free functions are retired, and freestanding kernel and
# module translation units must not reach for the C++ standard library.
#
# The forbidden alias, macro, and alternative-type names are parsed out of the
# "Forbidden" section of docs/7/strings.md, so the documentation is the single
# source of truth and the guard cannot drift from it. The namespace pairing
# rule is structural rather than a name list, so it is matched directly. Every
# C and C++ function declarator named string_* is discovered from the sources
# and headers, and the permitted names are parsed from the same section. Pass
# --print-derived to print the parsed lists instead of checking.
set -eu
cd "$(git rev-parse --show-toplevel)"

doc=docs/7/strings.md

status=0

fail() {
    status=1
    printf '%s\n' "$@"
}

die() {
    printf 'string naming check: %s\n' "$*" >&2
    exit 1
}

# Wrap lines joined, one bullet per line, for the Forbidden section only.
forbidden=$(awk '
    BEGIN { inside = 0 }
    /^## / { inside = ($0 == "## Forbidden"); next }
    !inside { next }
    /^- / { print ""; printf "%s", $0; next }
    /^[[:space:]]*$/ { next }
    { printf " %s", $0 }
    END { print "" }
' "$doc")

# "`using NAME = ...`" and "`using std::string;`" declarations.
aliases=$(printf '%s\n' "$forbidden" |
    grep -F '`using ' |
    grep -o '`using [^`]*`' |
    sed -e 's/^`using //' -e 's/`$//' -e 's/[[:space:]]*[=;].*$//' |
    grep -v 'namespace' || :)

# "`#define NAME ...`" macro aliases.
macros=$(printf '%s\n' "$forbidden" |
    grep -F '`#define ' |
    grep -o '`#define [^`]*`' |
    sed -e 's/^`#define //' -e 's/`$//' -e 's/[[:space:]].*$//' || :)

# Alternative owning string types listed by the "second owning string type"
# bullet.
second_types=$(printf '%s\n' "$forbidden" |
    grep -F 'second owning string type' |
    grep -o '`[A-Za-z_][A-Za-z0-9_]*`' |
    tr -d '`' || :)

# Function names permitted by the "functions named `string_*`" bullet, such as
# `string_equal(const char*, const char*)`.
functions=$(printf '%s\n' "$forbidden" |
    grep -F 'functions named' |
    grep -o '`string_[A-Za-z0-9_]*(' |
    tr -d '`(' || :)

[ -n "${aliases}" ] || die "no forbidden aliases parsed from ${doc}"
[ -n "${macros}" ] || die "no forbidden macros parsed from ${doc}"
[ -n "${second_types}" ] || die "no alternative string types parsed from ${doc}"
[ -n "${functions}" ] || die "no permitted string_ functions parsed from ${doc}"

alternation() {
    awk 'NR > 1 { printf "|" } { printf "%s", $0 }'
}

alias_pattern="using[[:space:]]+($(printf '%s\n' "${aliases}" | alternation))[[:space:]]*[=;]"
macro_pattern="#[[:space:]]*define[[:space:]]+($(printf '%s\n' "${macros}" | alternation))\\b"
second_type_names=$(printf '%s\n' "${second_types}" | alternation)
second_type_pattern="(^|[^[:alnum:]_])(using|class|struct)[[:space:]]+(${second_type_names})\\b|typedef[^;]*[^[:alnum:]_](${second_type_names})[[:space:]]*;"

astia_namespace_pattern='(^|[^[:alnum:]_])using[[:space:]]+namespace[[:space:]]+astia[[:space:]]*;'
std_namespace_pattern='(^|[^[:alnum:]_])using[[:space:]]+namespace[[:space:]]+std[[:space:]]*;'

if [ "${1:-}" = "--print-derived" ]; then
    printf '%s\n' "${aliases}" | sed 's/^/alias: /'
    printf '%s\n' "${macros}" | sed 's/^/macro: /'
    printf '%s\n' "${second_types}" | sed 's/^/second-type: /'
    printf '%s\n' "${functions}" | sed 's/^/function: /'
    exit 0
fi

# Discover every C and C++ function declarator named string_* in the sources
# and headers. Comments, string and character literals, preprocessing
# directives, and identifiers that are not followed by a parameter list are
# skipped, so types, variables, enumerators, and macros are not candidates. A
# declarator is recognised by the type-like token before the name.
function_name_files=$(git grep -l -F 'string_' -- kernel modules libc 2>/dev/null |
    grep -E '\.(c|h|cc|cpp|cxx|hpp|hxx|hh|inl|ipp)$' || :)
if [ -n "${function_name_files}" ]; then
    matches=$(printf '%s\n' "${function_name_files}" |
        xargs awk -v allow="${functions}" '
            BEGIN {
                n = split(allow, names, "\n")
                for (i = 1; i <= n; i++)
                    allowed[names[i]] = 1
                n = split("return else case throw new delete sizeof alignof if while for switch do goto co_return co_await co_yield and or not xor requires operator", bad, " ")
                for (i = 1; i <= n; i++)
                    badword[bad[i]] = 1
            }

            FNR == 1 {
                in_comment = 0
                in_directive = 0
                prev1 = ""
                prev2 = ""
                prev1_line = 0
            }

            function note(tok, ln) {
                prev2 = prev1
                prev1 = tok
                prev1_line = ln
            }

            function candidate() {
                if (prev1 !~ /^string_[A-Za-z0-9_]+$/)
                    return
                if (prev1 in allowed)
                    return
                if (prev2 == "" || (prev2 in badword))
                    return
                if (prev2 ~ /^[A-Za-z_][A-Za-z0-9_]*$/ || prev2 == "*" ||
                    prev2 == "&" || prev2 == ">")
                    printf "%s:%d: %s\n", FILENAME, prev1_line, prev1
            }

            {
                line = FNR
                text = $0

                if (!in_comment && text ~ /^[[:space:]]*#/) {
                    if (text ~ /\\[[:space:]]*$/)
                        in_directive = 1
                    next
                }

                if (in_directive) {
                    if (text !~ /\\[[:space:]]*$/)
                        in_directive = 0
                    next
                }

                n = length(text)
                i = 1
                pchar = ""
                while (i <= n) {
                    c = substr(text, i, 1)
                    two = substr(text, i, 2)

                    if (in_comment) {
                        if (two == "*/") {
                            in_comment = 0
                            i += 2
                        } else {
                            i++
                        }
                        continue
                    }

                    if (two == "/*") {
                        in_comment = 1
                        i += 2
                        continue
                    }

                    if (two == "//")
                        break

                    if (c == "\"") {
                        i++
                        while (i <= n) {
                            d = substr(text, i, 1)
                            if (d == "\\") {
                                i += 2
                                continue
                            }
                            i++
                            if (d == "\"")
                                break
                        }
                        note("\"", line)
                        pchar = "\""
                        continue
                    }

                    if (c == "\047" && !(pchar ~ /[A-Za-z0-9_]/)) {
                        i++
                        while (i <= n) {
                            d = substr(text, i, 1)
                            if (d == "\\") {
                                i += 2
                                continue
                            }
                            i++
                            if (d == "\047")
                                break
                        }
                        note("\047", line)
                        pchar = "\047"
                        continue
                    }

                    if (c ~ /[A-Za-z0-9_]/) {
                        j = i
                        while (j <= n && substr(text, j, 1) ~ /[A-Za-z0-9_]/)
                            j++
                        note(substr(text, i, j - i), line)
                        pchar = substr(text, j - 1, 1)
                        i = j
                        continue
                    }

                    if (c ~ /[[:space:]]/) {
                        i++
                        continue
                    }

                    if (two == "->" || two == "::" || two == "&&" ||
                        two == "||" || two == "<<" || two == ">>") {
                        note(two, line)
                        pchar = substr(two, 2, 1)
                        i += 2
                        continue
                    }

                    if (c == "(")
                        candidate()

                    note(c, line)
                    pchar = c
                    i++
                }
            }
        ')
    if [ -n "${matches}" ]; then
        fail "string_-prefixed functions are retired except ${functions} (docs/7/strings.md):" \
            "${matches}"
    fi
fi

if matches=$(git grep -nE '#[[:space:]]*include[[:space:]]*<(string|string_view)>|std::string' -- \
        kernel/include kernel/src modules ':!modules/tests'); then
    fail "kernel and module sources must not include <string>/<string_view> or use std::string:" \
        "$matches"
fi

if matches=$(git grep -nE 'astia::string\b' -- kernel modules libc); then
    fail "the owning string type lives in astia::strings; astia::string is retired:" \
        "$matches"
fi

astia_namespace_files=$(git grep -lE "${astia_namespace_pattern}" -- kernel modules libc || :)
std_namespace_files=$(git grep -lE "${std_namespace_pattern}" -- kernel modules libc || :)
namespace_pairs=$(printf '%s\n%s\n' "${astia_namespace_files}" "${std_namespace_files}" |
    sed '/^$/d' | sort | uniq -d)
if [ -n "${namespace_pairs}" ]; then
    fail "namespace pairing rule violated (docs/7/strings.md): a file must not contain both 'using namespace astia;' and 'using namespace std;':" \
        "${namespace_pairs}"
fi

if matches=$(git grep -nE "${alias_pattern}" -- kernel modules libc); then
    fail "forbidden string aliases (docs/7/strings.md):" "$matches"
fi

if matches=$(git grep -nE "${macro_pattern}" -- kernel modules libc); then
    fail "forbidden string macro aliases (docs/7/strings.md):" "$matches"
fi

if matches=$(git grep -nE "${second_type_pattern}" -- kernel modules libc); then
    fail "second owning string types are forbidden (docs/7/strings.md):" "$matches"
fi

if [ "${status}" -ne 0 ]; then
    exit 1
fi

printf 'string naming and inclusion check: passed\n'
