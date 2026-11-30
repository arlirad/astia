#!/usr/bin/env bash
# Prove that tools/check_string_naming.sh enforces every name docs/7/strings.md
# forbids, and that it parses those names out of the document rather than
# carrying a second list.
set -Eeuo pipefail

die() {
    printf 'string naming check test: error: %s\n' "$*" >&2
    exit 1
}

repo_root="$(git rev-parse --show-toplevel)" ||
    die 'not inside a Git repository'
checker="$repo_root/tools/check_string_naming.sh"
doc="$repo_root/docs/7/strings.md"

test_root="$(mktemp -d)"
trap 'rm -rf "$test_root"' EXIT

fixture="$test_root/repo"
mkdir -p "$fixture/docs/7" "$fixture/tools" "$fixture/kernel/include/astia"
cp "$doc" "$fixture/docs/7/strings.md"
cp "$checker" "$fixture/tools/check_string_naming.sh"
chmod +x "$fixture/tools/check_string_naming.sh"

cat >"$fixture/kernel/include/astia/strings.hpp" <<'EOF'
namespace astia {

struct string_view {
    const char* data;
    usz size;
};

namespace strings {

class string {
public:
    const char* c_str() const;
};

}

}
EOF

git -C "$fixture" init --quiet --initial-branch=main
git -C "$fixture" config user.email test@example.invalid
git -C "$fixture" config user.name 'String Naming Test'
git -C "$fixture" add .
git -C "$fixture" commit --quiet -m fixture

probe="$fixture/kernel/include/astia/probe.hpp"
probe_second="$fixture/kernel/include/astia/probe_second.hpp"
cases=0

run_fixture() {
    ( cd "$fixture" && tools/check_string_naming.sh )
}

set_probe() {
    printf '%s\n' "$1" >"$probe"
    git -C "$fixture" add -A
}

set_probe_second() {
    printf '%s\n' "$1" >"$probe_second"
    git -C "$fixture" add -A
}

clear_probe() {
    rm -f "$probe"
    git -C "$fixture" add -A
}

clear_probe_second() {
    rm -f "$probe_second"
    git -C "$fixture" add -A
}

write_fixture_file() {
    local path="$1"
    local content="$2"
    mkdir -p "$(dirname "$path")"
    printf '%s\n' "$content" >"$path"
    git -C "$fixture" add -A
}

remove_fixture_file() {
    rm -f "$1"
    git -C "$fixture" add -A
}

expect_pass() {
    local label="$1"
    local output
    cases=$((cases + 1))
    if ! output="$(run_fixture 2>&1)"; then
        printf '%s\n' "$output" >&2
        die "$label: checker rejected a compliant tree"
    fi
}

expect_fail() {
    local label="$1"
    shift
    local output needle
    local -a needles=("$@")
    cases=$((cases + 1))
    if output="$(run_fixture 2>&1)"; then
        die "$label: checker accepted a forbidden name"
    fi
    for needle in "${needles[@]}"; do
        case "$output" in
            *"$needle"*) ;;
            *)
                printf '%s\n' "$output" >&2
                die "$label: failure did not mention $needle"
                ;;
        esac
    done
}

sorted_lines() {
    sort
}

expect_pass 'compliant fixture'

derived="$( cd "$fixture" && tools/check_string_naming.sh --print-derived )"

derived_list() {
    printf '%s\n' "$derived" | sed -n "s/^$1: //p" | sorted_lines
}

assert_list() {
    local label="$1"
    local actual="$2"
    local expected="$3"
    local sorted_actual sorted_expected
    sorted_actual="$(printf '%s\n' "$actual" | tr ' ' '\n' | sed '/^$/d' | sort)"
    sorted_expected="$(printf '%s\n' "$expected" | tr ' ' '\n' | sed '/^$/d' | sort)"
    if [[ "$sorted_actual" != "$sorted_expected" ]]; then
        printf 'actual:\n%s\nexpected:\n%s\n' \
            "$sorted_actual" "$sorted_expected" >&2
        die "$label: derived list does not match docs/7/strings.md"
    fi
}

assert_list 'aliases' "$(derived_list alias)" \
    'String astia_string str string_ std::string'
assert_list 'macros' "$(derived_list macro)" \
    'string string_'
assert_list 'alternative types' "$(derived_list second-type)" \
    'basic_string small_string string_buffer text'
assert_list 'permitted functions' "$(derived_list function)" \
    'string_equal'

for alias in String str astia_string string_; do
    set_probe "using ${alias} = astia::strings::string;"
    expect_fail "alias ${alias}" "${alias}"
    clear_probe
done

set_probe 'using std::string;'
expect_fail 'alias std::string' 'std::string'
clear_probe

for macro in string string_; do
    set_probe "#define ${macro} astia::strings::string"
    expect_fail "macro ${macro}" "${macro}"
    clear_probe
done

for alternative in basic_string small_string text string_buffer; do
    set_probe "namespace astia { class ${alternative} {}; }"
    expect_fail "alternative type ${alternative} as a class" "${alternative}"
    clear_probe
    set_probe "typedef int ${alternative};"
    expect_fail "alternative type ${alternative} as a typedef" "${alternative}"
    clear_probe
done

set_probe 'using namespace astia;
using namespace std;'
expect_fail 'namespace pairing rule in one file' 'namespace pairing rule'
clear_probe

set_probe 'namespace astia {
using namespace std;
}
namespace detail {
using namespace astia;
}'
expect_fail 'namespace pairing rule across scopes' 'namespace pairing rule'
clear_probe

set_probe 'using namespace astia;'
expect_pass 'using namespace astia alone'
clear_probe

set_probe 'using namespace std;'
expect_pass 'using namespace std alone'
clear_probe

set_probe 'using namespace astia;'
set_probe_second 'using namespace std;'
expect_pass 'namespace directives in separate files'
clear_probe_second
clear_probe

# Function discovery: every string_* function declarator is a candidate, in
# headers and sources, C and C++, static or not, across line breaks, and with
# attributes.
rule='string_-prefixed functions are retired'

set_probe 'void string_append();'
expect_fail 'undocumented function declaration in a header' "$rule" 'string_append'
clear_probe

write_fixture_file "$fixture/kernel/src/probe.cpp" \
'namespace probe {

bool string_copy(const char* input) {
    return input != nullptr;
}

}'
expect_fail 'undocumented function definition in a source' "$rule" 'string_copy'
remove_fixture_file "$fixture/kernel/src/probe.cpp"

write_fixture_file "$fixture/kernel/src/probe.cpp" \
'static int string_cmp(const char* lhs, const char* rhs) {
    return lhs == rhs;
}'
expect_fail 'undocumented static function' "$rule" 'string_cmp'
remove_fixture_file "$fixture/kernel/src/probe.cpp"

write_fixture_file "$fixture/libc/src/probe.c" \
'int string_hash(const char* input);'
expect_fail 'undocumented function in a C source' "$rule" 'string_hash'
remove_fixture_file "$fixture/libc/src/probe.c"

write_fixture_file "$fixture/modules/probe/probe.cpp" \
'void string_module_helper();'
expect_fail 'undocumented function in a module' "$rule" 'string_module_helper'
remove_fixture_file "$fixture/modules/probe/probe.cpp"

set_probe '[[nodiscard]] char* string_dup(const char* input);'
expect_fail 'undocumented function with an attribute' "$rule" 'string_dup'
clear_probe

set_probe 'bool
string_trim(const char* input);'
expect_fail 'undocumented function split across lines' "$rule" 'string_trim'
clear_probe

# False-positive controls: only function declarators are candidates.
set_probe 'void probe() {
    int string_count = 0;
    const char* local_string_name = nullptr;
    (void)string_count;
    (void)local_string_name;
}'
expect_pass 'local variables containing string_'
clear_probe

set_probe '#define string_buf_size 16
#define string_helper(x) ((x) + string_buf_size)'
expect_pass 'macros containing string_'
clear_probe

set_probe '// void string_append();
/* bool string_copy(const char*); */'
expect_pass 'comments containing string_'
clear_probe

set_probe 'const char* text = "void string_hash(const char*);";'
expect_pass 'string literals containing string_'
clear_probe

set_probe 'bool string_equal(const char* lhs, const char* rhs);'
expect_pass 'the documented string_equal function'
clear_probe

set_probe 'bool my_string_foo(int value);
bool astia_string_bar(int value);
bool xstring_baz(int value);'
expect_pass 'functions with another prefix'
clear_probe

set_probe 'string_view view{nullptr, 0};
auto cast = string_view(nullptr, 0);
astia::strings::string value;'
expect_pass 'string_view type usage'
clear_probe

set_probe 'using wrong_namespace = astia::string;'
expect_fail 'owning type in the wrong namespace' 'astia::strings'
clear_probe

expect_pass 'compliant fixture after probes'

set_probe 'using mystring = astia::strings::string;'
expect_pass 'undocumented alias before doc mutation'

sed -i 's/`using str = ...`/`using str = ...`, `using mystring = ...`/' \
    "$fixture/docs/7/strings.md"
grep -q 'using mystring' "$fixture/docs/7/strings.md" ||
    die 'doc mutation fixture did not apply'
git -C "$fixture" add -A
expect_fail 'alias added to docs/7/strings.md' 'mystring'

sed -i 's/^## Forbidden$/## Renamed/' "$fixture/docs/7/strings.md"
grep -q '^## Renamed$' "$fixture/docs/7/strings.md" ||
    die 'missing-section fixture did not apply'
git -C "$fixture" add -A
expect_fail 'missing Forbidden section' 'no forbidden aliases parsed'

( cd "$repo_root" && tools/check_string_naming.sh ) >/dev/null ||
    die 'checker rejects the current tree'

printf 'string naming check tests: passed (%s cases)\n' "$cases"
