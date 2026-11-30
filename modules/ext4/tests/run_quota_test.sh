#!/bin/sh
set -eu

base=${EXT4_QUOTA_DIR:-${TMPDIR:-/tmp}/astia-ext4-quota}
images=${TMPDIR:-/tmp}/astia-ext4-quota-images
tool=${1:?usage: run_quota_test.sh TOOL [WORKDIR]}
work=${2:-$base}
vfs=${EXT4_QUOTA_VFS_TOOL:-$(dirname "$tool")/astia_ext4_rw_vfs_test}
launcher=${EXT4_QUOTA_VFS_LAUNCHER:-}

if [ -z "$launcher" ] && command -v setarch >/dev/null 2>&1; then
    launcher='setarch -R'
fi

mkdir -p "$base" "$work" "$images"

chown_ok=1

if [ "${ASTIA_QUOTA_FAKEROOT:-0}" != "1" ]; then
    probe=$base/.chown-probe

    : >"$probe"

    if ! chown 0:0 "$probe" 2>/dev/null; then
        chown_ok=0

        if command -v fakeroot >/dev/null 2>&1; then
            ASTIA_QUOTA_FAKEROOT=1 exec fakeroot sh "$0" "$@"
        fi
    fi

    rm -f "$probe"
fi

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT

mkdir -p "$root/etc"
printf 'root quota fixture\n' >"$root/etc/root-a.txt"
printf 'second root file\n' >"$root/etc/root-b.txt"

if [ "$chown_ok" = 1 ]; then
    mkdir -p "$root/home/user"
    printf 'user quota fixture\n' >"$root/home/user/data.txt"
    chown 0:0 "$root" "$root/etc" "$root/etc/root-a.txt" "$root/etc/root-b.txt"
    chown 1001:1001 "$root/home" "$root/home/user" "$root/home/user/data.txt"
else
    echo "quota fixture: chown/fakeroot unavailable; uid-1001 file omitted" >&2
fi

make_image() {
    image=$1
    features=$2

    E2FSPROGS_FAKE_TIME=1700000000 mke2fs -q -F -t ext4 -b 1024 -I 256 \
        -O "$features" -d "$root" "$image" 32M

    # mke2fs versions differ in whether -d accounts quota usage.  Canonicalize
    # once so the fixture is a stable baseline for every e2fsprogs release.
    if e2fsck -fy "$image" >"$work/$(basename "$image").mke2fs-canon-fsck" 2>&1; then
        :
    else
        status=$?
        if [ "$status" -ge 4 ]; then
            echo "mke2fs quota canonicalization failed with status $status" >&2
            exit 1
        fi
    fi

    e2fsck -fn "$image" >"$work/$(basename "$image").mke2fs-fsck" 2>&1
}

has_quota_inode() {
    image=$1
    label=$2

    dumpe2fs -h "$image" 2>/dev/null | grep -q "^$label quota inode:"
}

dump_entries() {
    grep '^DUMP ' "$1" | LC_ALL=C sort
}

dump_count() {
    sed -n 's/^QUOTA_DUMP_OK //p' "$1"
}

compare_dumps() {
    left=$1
    right=$2

    dump_entries "$left" >"$left.entries"
    dump_entries "$right" >"$right.entries"
    cmp "$left.entries" "$right.entries"

    left_count=$(dump_count "$left")
    right_count=$(dump_count "$right")

    if [ -z "$left_count" ] || [ "$left_count" != "$right_count" ]; then
        echo "quota dump count mismatch: $left_count vs $right_count" >&2
        exit 1
    fi
}

quota_inode_size() {
    image=$1
    label=$2
    inode=$(dumpe2fs -h "$image" 2>/dev/null |
        sed -n "s/^$label quota inode: *//p")

    if [ -z "$inode" ]; then
        printf 'missing\n'
        return 0
    fi

    debugfs -R "stat <$inode>" "$image" 2>/dev/null |
        sed -n 's/.*Size: \([0-9][0-9]*\).*/\1/p' |
        head -n 1
}

check_clean_fsck() {
    image=$1
    log=$2

    e2fsck -fn "$image" >"$log" 2>&1
    grep -q 'Pass 5' "$log"

    if grep -q '\[QUOTA WARNING\]' "$log"; then
        echo "quota warning from e2fsck on $image" >&2
        cat "$log" >&2
        exit 1
    fi
}

dump_matches_reconciled() {
    image=$1
    type=$2
    tag=$3
    copy=$work/quota-fsck-$tag-$type.img

    "$tool" dump "$image" "$type" >"$work/quota-dump-$tag-$type.txt"
    cp "$image" "$copy"
    e2fsck -fy "$copy" >"$work/quota-fsck-$tag-$type-canon.log" 2>&1 || true
    "$tool" dump "$copy" "$type" >"$work/quota-dump-$tag-$type-canon.txt"
    compare_dumps "$work/quota-dump-$tag-$type.txt" \
        "$work/quota-dump-$tag-$type-canon.txt"
}

run_vfs() {
    image=$1
    output=$2
    mode=$3
    log=$4

    if [ -n "$launcher" ]; then
        $launcher "$vfs" "$image" "$output" "$mode" >"$log" 2>&1
    else
        "$vfs" "$image" "$output" "$mode" >"$log" 2>&1
    fi

    cat "$log"

    if ! grep -qx 'OK' "$log"; then
        echo "VFS quota tool did not report OK ($mode)" >&2
        exit 1
    fi
}

run_type() {
    type=$1
    image=$2
    canon=$work/$type-canon.img
    rebuilt=$work/$type-rebuilt.img
    added=$work/$type-added.img

    "$tool" dump "$image" "$type" >"$work/$type-mke2fs.dump"

    cp "$image" "$canon"

    if e2fsck -fy "$canon" >"$work/$type-canon-fsck" 2>&1; then
        :
    else
        status=$?
        if [ "$status" -ge 4 ]; then
            echo "$type canonicalization failed with status $status" >&2
            exit 1
        fi
    fi

    "$tool" dump "$canon" "$type" >"$work/$type-canon.dump"
    compare_dumps "$work/$type-mke2fs.dump" "$work/$type-canon.dump"

    cp "$canon" "$rebuilt"
    "$tool" rebuild "$rebuilt" "$type"
    e2fsck -fn "$rebuilt" >"$work/$type-rebuilt-fsck" 2>&1
    grep -q 'Pass 5' "$work/$type-rebuilt-fsck"
    "$tool" dump "$rebuilt" "$type" >"$work/$type-rebuilt.dump"
    compare_dumps "$work/$type-canon.dump" "$work/$type-rebuilt.dump"

    cp "$canon" "$added"
    "$tool" rebuild "$added" "$type" --add 12345
    e2fsck -fn "$added" >"$work/$type-added-fsck" 2>&1
    "$tool" dump "$added" "$type" >"$work/$type-added.dump"
    grep -q "^DUMP $type 12345 0 0 0 0 0 0$" "$work/$type-added.dump"

    canon_count=$(dump_count "$work/$type-canon.dump")
    added_count=$(dump_count "$work/$type-added.dump")

    if [ "$added_count" != "$((canon_count + 1))" ]; then
        echo "$type --add count went from $canon_count to $added_count" >&2
        exit 1
    fi
}

make_image "$images/user-group.img" quota

if has_quota_inode "$images/user-group.img" User; then
    run_type user "$images/user-group.img"
else
    echo "quota fixture: no user quota inode; skipping user" >&2
fi

if has_quota_inode "$images/user-group.img" Group; then
    run_type group "$images/user-group.img"
else
    echo "quota fixture: no group quota inode; skipping group" >&2
fi

make_image "$images/project.img" quota,project

if has_quota_inode "$images/project.img" Project; then
    run_type project "$images/project.img"
else
    echo "quota fixture: no project quota inode; skipping project" >&2
fi

if [ ! -x "$vfs" ]; then
    echo "quota VFS fixture: $vfs is missing; skipping VFS phases" >&2
else
    cp "$work/project-canon.img" "$work/quota-vfs.img"

    for pair in User:user Group:group Project:project; do
        label=${pair%%:*}
        type=${pair##*:}

        if has_quota_inode "$work/quota-vfs.img" "$label"; then
            printf 'QUOTA_SIZE_BEFORE %s %s\n' "$type" \
                "$(quota_inode_size "$work/quota-vfs.img" "$label")"
            "$tool" dump "$work/quota-vfs.img" "$type" >"$work/quota-before-$type.txt"
        fi
    done

    run_vfs "$work/quota-vfs.img" "$work/quota-vfs-out.img" quota-write \
        "$work/quota-vfs-write.log"

    check_clean_fsck "$work/quota-vfs-out.img" "$work/quota-vfs-fsck.log"

    for pair in User:user Group:group Project:project; do
        label=${pair%%:*}
        type=${pair##*:}

        if ! has_quota_inode "$work/quota-vfs-out.img" "$label"; then
            continue
        fi

        after_size=$(quota_inode_size "$work/quota-vfs-out.img" "$label")
        printf 'QUOTA_SIZE_AFTER %s %s\n' "$type" "$after_size"

        "$tool" dump "$work/quota-vfs-out.img" "$type" \
            >"$work/quota-after-$type.txt"
        sed -n 's/^DUMP [^ ]* \([0-9][0-9]*\) .*/\1/p' \
            "$work/quota-before-$type.txt" | LC_ALL=C sort -u \
            >"$work/quota-before-$type.ids"
        sed -n 's/^DUMP [^ ]* \([0-9][0-9]*\) .*/\1/p' \
            "$work/quota-after-$type.txt" | LC_ALL=C sort -u \
            >"$work/quota-after-$type.ids"

        if [ -n "$(comm -13 "$work/quota-before-$type.ids" \
            "$work/quota-after-$type.ids")" ]; then
            before_size=$(quota_inode_size "$work/quota-vfs.img" "$label")

            if [ "$after_size" -le "$before_size" ]; then
                echo "quota inode size did not grow for new $type owners" >&2
                exit 1
            fi
        fi

        dump_matches_reconciled "$work/quota-vfs-out.img" "$type" vfs
    done

    cp "$work/project-canon.img" "$work/quota-crash.img"

    run_vfs "$work/quota-crash.img" "$work/quota-crash-out.img" crash \
        "$work/quota-crash.log"
    run_vfs "$work/quota-crash-out.img" "$work/quota-recovered.img" recover \
        "$work/quota-recover.log"

    check_clean_fsck "$work/quota-recovered.img" "$work/quota-recovered-fsck.log"

    for pair in User:user Group:group Project:project; do
        label=${pair%%:*}
        type=${pair##*:}

        if has_quota_inode "$work/quota-recovered.img" "$label"; then
            dump_matches_reconciled "$work/quota-recovered.img" "$type" recovered
        fi
    done
fi
