#!/bin/sh
set -eu

tool=${1:?tool path required}
work=${2:-${EXT4_INDEXED_DIR:-${TMPDIR:-/tmp}/astia-ext4-indexed}}

rm -rf "${work}"
mkdir -p "${work}"

main_root=$(mktemp -d)
deep_root=$(mktemp -d)
trap 'rm -rf "$main_root" "$deep_root"' EXIT

fail() {
    echo "$*" >&2
    exit 1
}

make_names() {
    count=$1
    file=$2

    awk -v count="$count" 'BEGIN {
        for (i = 0; i < count; i++) {
            n = 100 + (i % 101)
            s = sprintf("file-%03d-", i)

            while (length(s) < n)
                s = s "abcdefghijklmnopqrstuvwxyz"

            print substr(s, 1, n)
        }
    }' >"${file}"
}

populate() {
    rootdir=$1
    names=$2

    mkdir -p "$rootdir/big"

    while IFS= read -r name; do
        : >"$rootdir/big/$name"
    done <"${names}"

    printf 'indexed fixture known payload\n' >"$rootdir/big/known.txt"
}

make_names 120 "${work}/names.txt"
make_names 700 "${work}/deep-names.txt"

populate "$main_root" "${work}/names.txt"
populate "$deep_root" "${work}/deep-names.txt"

main_image=${work}/indexed.img
main_output=${work}/indexed-out.img
deep_image=${work}/deep.img
deep_output=${work}/deep-out.img

E2FSPROGS_FAKE_TIME=1700000000 mke2fs -q -F -t ext4 -b 1024 \
    -d "$main_root" "$main_image" 16M
e2fsck -fn "$main_image"

E2FSPROGS_FAKE_TIME=1700000000 mke2fs -q -F -t ext4 -b 1024 \
    -d "$deep_root" "$deep_image" 16M
e2fsck -fn "$deep_image"

index_fixture() {
    image=$1
    log=$2
    status=0

    e2fsck -fD -y "$image" >"$log" 2>&1 || status=$?
    cat "$log"

    if [ "$status" -gt 1 ]; then
        fail "e2fsck -fD exited ${status} while indexing ${image}"
    fi
}

index_fixture "$main_image" "${work}/index.log"
index_fixture "$deep_image" "${work}/deep-index.log"

read_flags() {
    debugfs -R "stat $2" "$1" 2>/dev/null |
        sed -n 's/.*Flags: *\(0x[0-9a-fA-F]*\).*/\1/p' | head -n 1
}

dump_htree() {
    debugfs -R "htree $2" "$1" >"$3" 2>&1 || {
        echo "debugfs htree $2 failed on $1" >&2
        cat "$3" >&2
        exit 1
    }

    cat "$3"

    if ! grep -q 'Root node dump' "$3" ||
        grep -q 'Not a hash-indexed directory' "$3"; then
        fail "$1:$2 is not a hash-indexed directory"
    fi
}

htree_field() {
    field=$1
    file=$2

    sed -n "s/.*${field} *: *\([0-9][0-9]*\).*/\1/p" "$file" | head -n 1
}

check_fixture() {
    image=$1
    path=$2
    log=$3
    minimum_depth=$4
    minimum_count=$5
    flags=$(read_flags "$image" "$path")

    if [ -z "$flags" ]; then
        fail "could not read $path Flags from ${image}"
    fi

    if [ $((flags & 0x81000)) -ne $((0x81000)) ]; then
        fail "${image}:$path is not HTree-indexed (Flags: $flags)"
    fi

    dump_htree "$image" "$path" "$log"

    count=$(htree_field 'Number of entries (count)' "$log")
    depth=$(htree_field 'Indirect levels' "$log")

    if [ -z "$count" ] || [ "$count" -lt "$minimum_count" ]; then
        fail "${image}:$path has an implausible index count ${count}"
    fi

    if [ -z "$depth" ] || [ "$depth" -lt "$minimum_depth" ]; then
        fail "${image}:$path has an implausible index depth ${depth}"
    fi
}

check_fixture "$main_image" /big "${work}/main-htree.log" 0 2
check_fixture "$deep_image" /big "${work}/deep-htree.log" 1 1

launcher=${EXT4_INDEXED_VFS_LAUNCHER:-}
if [ -z "$launcher" ] && command -v setarch >/dev/null 2>&1; then
    launcher='setarch -R'
fi

run_tool() {
    image=$1
    output=$2
    log=$3

    if [ -n "$launcher" ]; then
        $launcher "$tool" "$image" "$output" indexed >"$log" 2>&1
    else
        "$tool" "$image" "$output" indexed >"$log" 2>&1
    fi

    cat "$log"

    if ! grep -qx 'OK' "$log"; then
        fail "ext4 indexed-directory VFS tool did not report OK for ${image}"
    fi
}

run_tool "$main_image" "$main_output" "${work}/main-tool.log"
run_tool "$deep_image" "$deep_output" "${work}/deep-tool.log"

expected_names() {
    names=$1
    file=$2

    {
        printf '.\n..\n'
        cat "$names"
        printf 'added.txt\nadded2.txt\nknown.txt\n'

        i=0
        while [ "$i" -lt 200 ]; do
            printf 'new-%03d.txt\n' "$i"
            i=$((i + 1))
        done
    } | LC_ALL=C sort >"$file"
}

verify_output() {
    image=$1
    names=$2
    label=$3
    minimum_depth=$4
    minimum_count=$5
    status=0

    e2fsck -fn "$image" >"${work}/${label}-fsck.log" 2>&1 || status=$?
    cat "${work}/${label}-fsck.log"

    echo "e2fsck -fn ${image} exited ${status}"

    if [ "$status" -ne 0 ]; then
        fail "e2fsck -fn rejected ${label}"
    fi

    if ! grep -q 'Pass 5: Checking group summary information' \
        "${work}/${label}-fsck.log"; then
        fail "e2fsck did not complete directory checking (no pass 5) for ${label}"
    fi

    check_fixture "$image" /other/big "${work}/${label}-htree.log" \
        "$minimum_depth" "$minimum_count"

    if ! debugfs -R 'stat /other/big' "$image" 2>/dev/null | grep -q '^Inode:'; then
        fail "renamed directory /other/big is missing from ${label}"
    fi

    if debugfs -R 'stat /big' "$image" 2>/dev/null | grep -q '^Inode:'; then
        fail "old path /big still exists in ${label}"
    fi

    debugfs -R 'ls -l /other/big' "$image" 2>/dev/null |
        awk '$1 != 0 && NF { print $NF }' | LC_ALL=C sort >"${work}/${label}-actual-names.txt"

    expected_names "$names" "${work}/${label}-expected-names.txt"

    if ! cmp -s "${work}/${label}-actual-names.txt" \
        "${work}/${label}-expected-names.txt"; then
        echo "--- actual names ---"
        cat "${work}/${label}-actual-names.txt"
        echo "--- expected names ---"
        cat "${work}/${label}-expected-names.txt"
        fail "${label} directory listing does not match the expected entries"
    fi

    added=$(debugfs -R 'cat /other/big/added.txt' "$image" 2>/dev/null || true)

    if [ "$added" != 'added to indexed directory' ]; then
        fail "${label} /other/big/added.txt content mismatch"
    fi

    second=$(debugfs -R 'cat /other/big/added2.txt' "$image" 2>/dev/null || true)

    if [ "$second" != 'second indexed insertion' ]; then
        fail "${label} /other/big/added2.txt content mismatch"
    fi

    known=$(debugfs -R 'cat /other/big/known.txt' "$image" 2>/dev/null || true)

    if [ "$known" != 'indexed fixture known payload' ]; then
        fail "${label} /other/big/known.txt content mismatch"
    fi

    i=0
    while [ "$i" -lt 200 ]; do
        path=$(printf '/other/big/new-%03d.txt' "$i")
        expected=$(printf 'indexed payload %03d' "$i")
        actual=$(debugfs -R "cat $path" "$image" 2>/dev/null || true)

        if [ "$actual" != "$expected" ]; then
            fail "${label} ${path} content mismatch"
        fi

        i=$((i + 1))
    done
}

verify_output "$main_output" "${work}/names.txt" main 0 22
verify_output "$deep_output" "${work}/deep-names.txt" deep 1 2

printf 'ext4 indexed directory insertion test passed\n'
