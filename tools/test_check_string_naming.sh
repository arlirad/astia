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
    local needle="$2"
    local output
    cases=$((cases + 1))
    if output="$(run_fixture 2>&1)"; then
        die "$label: checker accepted a forbidden name"
    fi
    case "$output" in
        *"$needle"*) ;;
        *)
            printf '%s\n' "$output" >&2
            die "$label: failure did not mention $needle"
            ;;
    esac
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
